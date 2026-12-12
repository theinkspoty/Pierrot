// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "AudioConformCache.h"

#include "laartman/Decoder.h"
#include "colombina/ffmpeg/AudioConformIntervals.h"

#include <QDebug>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

namespace {
qint64 nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

// Um pedido é "fresco" se um leitor o renovou recentemente (o mixer pede a
// cada tick/chunk). Só esses competem pela prioridade por `dueSec`; janelas
// que sobraram de um trecho já reproduzido são atendidas por último, quando
// não há nada atual para decodificar.
constexpr qint64 kFreshRequestMs = 1000;
} // namespace

AudioConformCache& AudioConformCache::instance() {
    static AudioConformCache inst;
    return inst;
}

// Converte segundos → frame (S16/48k/estéreo).
static qint64 secToFrame(double sec) {
    return (qint64)std::llround(sec * AudioConformCache::kSampleRate);
}
static double frameToSec(qint64 f) {
    return (double)f / AudioConformCache::kSampleRate;
}

// Chave composta (path|stream) para o registro.
static QString chunkKey(const QString& path, int stream) {
    return QStringLiteral("%1|%2").arg(path).arg(stream);
}

AudioConformCache::AudioConformCache() {
    m_worker = std::thread([this]() { workerLoop(); });
}

AudioConformCache::~AudioConformCache() {
    {
        std::lock_guard<std::mutex> lk(m_workMtx);
        m_stop = true;
    }
    m_workCv.notify_all();
    if (m_worker.joinable()) m_worker.join();
    QMutexLocker l(&m_regMtx);
    for (Chunk* c : m_byKey) c->release(); // desfaz a ref permanente do registro
    m_byKey.clear();
}

AudioConformCache::Ref AudioConformCache::get(const QString& filePath, int stream) {
    const QString key = chunkKey(filePath, stream);
    QMutexLocker l(&m_regMtx);
    Chunk*& slot = m_byKey[key];
    if (!slot) {
        slot = new Chunk;
        slot->filePath = filePath;
        slot->stream = stream;
        slot->lastUseMs = nowMs();
    } else {
        QMutexLocker lc(&slot->mtx);
        slot->lastUseMs = nowMs();
    }
    return Ref(slot);
}

void AudioConformCache::request(const Ref& cache, double startSec, double lenSec,
                                double dueSec) {
    Chunk* c = cache.get();
    if (!c || lenSec <= 0.0 || startSec < 0.0) return;
    {
        QMutexLocker l(&c->mtx);
        mergeWanted(c, startSec, startSec + lenSec);
        // Vários leitores pedem no mesmo tick (ativo + warm do mesmo arquivo):
        // fica com o menor due, que é o primeiro instante em que o trecho é
        // necessário. Pedidos separados no tempo substituem a urgência — o
        // chunk não é mais candidato "fresco" pelo pedido anterior.
        const qint64 now = nowMs();
        if (now - c->lastRequestMs <= 50)
            c->requestDueSec = std::min(c->requestDueSec, dueSec);
        else
            c->requestDueSec = dueSec;
        c->lastRequestMs = now;
    }
    // Acorda o worker (ou re-scan, se ele já estiver mid-fill).
    m_workCv.notify_all();
}

// Menor frame de [wStart,wEnd) ainda não decodificado; -1 se totalmente
// coberto. Chamar com c->mtx tomado.
static qint64 uncoveredStart(const AudioConformCache::Chunk& c, double wStart,
                             double wEnd) {
    using namespace AudioConformIntervals;
    return firstUncoveredFrame(c.filled, secToFrame(wStart), secToFrame(wEnd));
}

// Insere [a,b) nas janelas pedidas, coalescendo com janelas sobrepostas ou
// contíguas (≤ um quadro de folga). Chamar com c->mtx tomado.
void AudioConformCache::mergeWanted(Chunk* c, double a, double b) {
    using namespace AudioConformIntervals;
    c->wanted.append({a, b});
    c->wanted = coalesceWindows(std::move(c->wanted), 1.0 / kSampleRate);
}

// Próximo trabalho deste chunk: o menor frame ainda não decodificado dentre
// as janelas pedidas (janelas totalmente cobertas são descartadas; as demais
// permanecem até serem preenchidas). Retorna -1 se nada a fazer.
qint64 AudioConformCache::nextFillWork(Chunk* c, double startSec,
                                       double& outStartSec, double& outHorizonSec) {
    Q_UNUSED(startSec);
    QMutexLocker l(&c->mtx);
    QVector<QPair<double, double>> pending;
    qint64 result = -1;
    double bestStart = 0.0, bestHorizon = 0.0;
    for (const auto& w : c->wanted) {
        const qint64 unw = uncoveredStart(*c, w.first, w.second);
        if (unw < 0) continue; // janela totalmente coberta → libera
        if (result < 0 || unw < result) {
            result = unw;
            bestStart = frameToSec(unw);
            bestHorizon = qMax(0.75, w.second - w.first);
        }
        pending.append(w); // mantém enquanto não estiver totalmente coberto
    }
    c->wanted = std::move(pending);
    if (result >= 0) {
        outStartSec = bestStart;
        outHorizonSec = qBound(1.0, bestHorizon * 2.0, 8.0);
    }
    return result;
}

// Grava `frames` frames (S16 estéreo) em [startFrame, startFrame+frames),
// expandindo o buffer e o registro de intervalos cobertos. Chamar com
// sem mutex (aqui só o worker escreve; readers acessam sob c->mtx).
void AudioConformCache::fillRegion(Chunk* c, qint64 startFrame,
                                   const int16_t* data, qint64 frames) {
    if (frames <= 0) return;
    QMutexLocker l(&c->mtx);
    const qint64 oldLen = c->pcm.size();
    const qint64 needFrames = startFrame + frames;
    if (needFrames * kChannels > oldLen) {
        c->pcm.resize((int)(needFrames * kChannels));
        qint64 newStart = oldLen; // zera o que cresceu (amostras de lacuna)
        std::memset(c->pcm.data() + newStart, 0,
                    (size_t)(c->pcm.size() - newStart) * sizeof(int16_t));
        const qint64 delta =
            (qint64)(c->pcm.size() - oldLen) * (qint64)sizeof(int16_t);
        m_totalBytes.fetch_add(delta, std::memory_order_relaxed);
    }
    std::memcpy(c->pcm.data() + startFrame * kChannels, data,
                (size_t)frames * kChannels * sizeof(int16_t));
    c->filled.append({startFrame, startFrame + frames});
    c->filled =
        AudioConformIntervals::mergeIntervals(std::move(c->filled));
    l.unlock();
    evictIfOverBudget();
}

// Lê até maxFrames frames a partir de startFrame; devolve quantos estavam
// disponíveis continuamente (lacuna não preenchida interrompe). Regiões não
// prontas saem em silêncio no `out`. Thread-safe (ler de várias fontes).
int AudioConformCache::readFrames(const Ref& cache, qint64 startFrame,
                                  int maxFrames, int16_t* out) {
    if (maxFrames <= 0) return 0;
    std::memset(out, 0, (size_t)maxFrames * kChannels * sizeof(int16_t));
    Chunk* c = cache.get();
    if (!c) return 0;
    QMutexLocker l(&c->mtx);
    c->lastUseMs = nowMs();
    const qint64 end = startFrame + maxFrames;
    qint64 cur = startFrame;
    while (cur < end) {
        const qint64 start = cur;
        // Procura o intervalo coberto que contém `cur`.
        for (const auto& f : c->filled) {
            if (f.second <= start || f.first > start) continue;
            const qint64 take = qMin(end, f.second) - cur;
            if (take > 0) {
                std::memcpy(out + (cur - startFrame) * kChannels,
                            c->pcm.constData() + cur * kChannels,
                            (size_t)take * kChannels * sizeof(int16_t));
                cur += take;
            }
            break;
        }
        if (cur == start) break; // lacuna não preenchida
    }
    return (int)(cur - startFrame);
}

// Bloqueia (com pequenos sleeps) até [startFrame, startFrame+frames) estar no
// buffer, ou o timeout. O worker normalmente cobre isso em ms.
bool AudioConformCache::waitReady(const Ref& cache, qint64 startFrame, int frames,
                                  int timeoutMs) {
    if (frames <= 0) return true;
    Chunk* c = cache.get();
    if (!c) return false;
    const auto deadline = std::chrono::steady_clock::now()
                          + std::chrono::milliseconds(timeoutMs);
    for (;;) {
        {
            QMutexLocker l(&c->mtx);
            c->lastUseMs = nowMs();
            const qint64 end = startFrame + frames;
            for (const auto& f : c->filled) {
                // Intervalos estão mergeados; cobertura contígua do head =
                // um intervalo que engloba [startFrame, end).
                if (f.first <= startFrame && f.second >= end) return true;
            }
            if (startFrame < 0) return true;
        }
        // Ainda não coberto: espera as próximas iterações do worker.
        if (std::chrono::steady_clock::now() >= deadline) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

// Work do worker: uma sessão de decodificação contínua sobre o chunk escolhido.
// Decode → fillRegion → re-scaneia: se o próximo descoberto é exatamente onde
// parou, continua SEM re-seek (fluxo contínuo); senão re-faz seek. Termina
// quando a janela alvo é preenchida ou ao fim do arquivo. Empobrece a cota
// por sessão para múltiplos caches serem atendidos em rodízio.
void AudioConformCache::doFill(Chunk* c, double startSec, double horizonSec,
                               Decoder& dec, qint64& decPos) {
    if (!dec.isOpen()) return;

    // Sessão limitada para fontes disputarem o worker em rodízio. O decoder é
    // PERSISTENTE (vive entre sessões do mesmo chunk): continuar o fronterio é
    // decode contínuo SEM re-open/re-seek — essencial para não criar lacunas
    // (o "flick") em reprodução longa de um único arquivo.
    // 3.5s cobre o horizonte pedido pelo mixer (3s ativo / 6s warm em duas
    // sessões) sem deixar o worker "faminto" entre pedidos — causa de
    // micro-silêncio no corte quando a sessão antiga (2.0s) não alcançava.
    const qint64 goal = qMin(secToFrame(horizonSec), secToFrame(3.5));
    qint64 sessionWritten = 0;

    std::vector<int16_t> buf(4096 * kChannels); // ~85ms por acesso

    while (sessionWritten < goal) {
        double wantStart = 0.0, wantHorizon = 0.0;
        const qint64 target = nextFillWork(c, startSec, wantStart, wantHorizon);
        if (target < 0) return; // todas as janelas cobertas

        if (decPos < 0 || target != decPos) {
            // Pouso do decoder deve coincidir com a posição do diapositivo →
            // o intervalo preenchido começa EXATAMENTE na amostra pedida, e um
            // corte vira duas leituras contíguas do mesmo buffer sem costura.
            dec.seekAudio(frameToSec(target));
            decPos = target;
        }

        qint64 wantEnd = target + secToFrame(wantHorizon);
        int zeros = 0;
        bool eof = false;
        while (decPos < wantEnd && sessionWritten < goal) {
            const int got = dec.readPcm(buf.data(),
                                            (int)(buf.size() * sizeof(int16_t)));
            if (got <= 0) {
                // EOF explícito: para já — o restante vira silêncio abaixo.
                // Sem o sinal, contava 8 zeros seguidos (cego); com audioFinished()
                // paramos assim que o decoder drena codec+resampler de verdade.
                if (dec.audioFinished()) { eof = true; break; }
                if (++zeros >= 8) break; // proteção contra decode travado
                continue;
            }
            zeros = 0;
            const qint64 frames = got / (2 * kChannels);
            if (frames <= 0) continue;
            fillRegion(c, decPos, buf.data(), frames);
            decPos += frames;
            sessionWritten += frames;
        }
        // Fim de arquivo antes do fim da janela: o restante é silêncio. Marca a
        // cauda como coberta para o worker NÃO re-buscar o mesmo ponto sem fim
        // (busy-loop de re-seek + "decodeAudio -> 0 bytes" para sempre).
        if ((eof || zeros >= 8) && decPos < wantEnd) {
            static const std::vector<int16_t> zbuf(4096 * kChannels, 0);
            while (decPos < wantEnd) {
                const qint64 f = qMin<qint64>(zbuf.size() / (2 * kChannels),
                                              wantEnd - decPos);
                if (f <= 0) break;
                fillRegion(c, decPos, zbuf.data(), f);
                decPos += f;
            }
        }
    }
}

void AudioConformCache::workerLoop() {
    // Decoder PERSISTENTE do worker: continua vivo entre sessões do MESMO
    // chunk (decode contínuo sem re-open/re-seek). Só troca de arquivo quando
    // outro chunk passa a ser mais urgente. Evita o "flick" de lacunas.
    Decoder dec;
    Ref decRef; // segura o chunk dono do decoder contra evicção LRU
    qint64 decPos = -1;

    for (;;) {
        Chunk* chosen = nullptr;
        int pendingFresh = 0;
        int pendingAll = 0;
        {
            QMutexLocker l(&m_regMtx);
            struct Cand {
                Chunk* c;
                qint64 firstUncovered;
                double due;
                qint64 served;
                bool fresh;
            };
            QVector<Cand> cands;
            cands.reserve(m_byKey.size());
            const qint64 now = nowMs();
            for (Chunk* c : m_byKey) {
                qint64 cand = -1;
                double due = 0.0;
                qint64 served = 0;
                bool fresh = false;
                {
                    QMutexLocker lc(&c->mtx);
                    for (const auto& w : c->wanted) {
                        const qint64 uw = uncoveredStart(*c, w.first, w.second);
                        if (uw >= 0) { cand = uw; break; }
                    }
                    if (cand >= 0) {
                        fresh = (now - c->lastRequestMs) <= kFreshRequestMs;
                        due = c->requestDueSec;
                        served = c->lastServedMs;
                    }
                }
                if (cand < 0) continue;
                ++pendingAll;
                if (fresh) ++pendingFresh;
                cands.append({c, cand, due, served, fresh});
            }

            // Prioridade: pedidos frescos primeiro; entre eles, o que toca
            // mais cedo na timeline (`dueSec`) e, em empate, o servido há mais
            // tempo (rodízio entre fontes ativas simultâneas). Janelas velhas
            // só entram quando não há pedido fresco — antes o menor frame de
            // MÍDIA vencia e um trecho antigo/flood de SFX curtos segurava o
            // worker enquanto o áudio atual ficava sem PCM.
            const bool anyFresh = pendingFresh > 0;
            double bestDue = 0.0;
            qint64 bestServed = 0;
            qint64 bestCand = -1;
            for (const Cand& k : cands) {
                if (anyFresh && !k.fresh) continue;
                bool better = false;
                if (!chosen) {
                    better = true;
                } else if (anyFresh) {
                    if (k.due != bestDue) better = k.due < bestDue;
                    else if (k.served != bestServed) better = k.served < bestServed;
                    else better = k.firstUncovered < bestCand;
                } else {
                    better = k.firstUncovered < bestCand;
                }
                if (better) {
                    chosen = k.c;
                    bestDue = k.due;
                    bestServed = k.served;
                    bestCand = k.firstUncovered;
                }
            }
            if (chosen) {
                chosen->addRef(); // segura o chunk durante a sessão
                QMutexLocker lc(&chosen->mtx);
                chosen->lastServedMs = now;
            }
        }
        if (!chosen) {
            std::unique_lock<std::mutex> lk(m_workMtx);
            m_workCv.wait_for(lk, std::chrono::milliseconds(120),
                              [this]() { return m_stop; });
            if (m_stop) return;
            continue;
        }

        // Troca de arquivo no decoder quando o mais urgente mudou.
        if (decRef.get() != chosen) {
            dec.close();
            decRef = Ref(chosen);
            DecodeOptions audioOpt;
            audioOpt.audioStream = chosen->stream;
            if (!dec.open(chosen->filePath, audioOpt)) {
                // Arquivo inabriível (ex.: inexistente nos testes): descarta
                // o pedido para NÃO re-tentar em busy-loop — sem isto o
                // worker nunca alcançava o wait que checa m_stop e o dtor
                // pendurava no join (tst_audiomixer não saía). O mixer
                // re-pedirá no próximo updateSources se o arquivo voltar.
                {
                    QMutexLocker lc(&chosen->mtx);
                    chosen->wanted.clear();
                }
                chosen->release();
                decRef = Ref(); // não mantém pinado um chunk inaberto
                continue;
            }
            decPos = -1;
        }

        // Vários chunks disputando → sessão curta para o rodízio; sozinho →
        // sessão cheia (com decoder persistente, sem custo de re-open). Só
        // contam os pedidos FRESCOS: um backlog antigo não pode encolher a
        // sessão do áudio que está tocando agora.
        const int pending = pendingFresh > 0 ? pendingFresh : pendingAll;
        const double capSec = (pending > 1) ? 0.75 : 2.0;
        double s0 = 0.0, h0 = 0.0;
        if (nextFillWork(chosen, 0.0, s0, h0) < 0) {
            chosen->release();
            continue;
        }
        doFill(chosen, s0, qMin(h0, capSec), dec, decPos);
        chosen->release();
    }
}

// Se a soma em memória estourou a cota, coleta os chunks sem leitor externo
// (refs == 1: só o registro) começando pelos menos usados recentemente.
void AudioConformCache::evictIfOverBudget() {
    if (m_totalBytes.load(std::memory_order_relaxed) <= kBudgetBytes) return;
    QVector<QPair<Chunk*, qint64>> candidates; // (chunk, lastUseMs)
    {
        QMutexLocker l(&m_regMtx);
        for (Chunk* c : m_byKey) {
            QMutexLocker lc(&c->mtx);
            if (c->refs.load(std::memory_order_acquire) == 1)
                candidates.append({c, c->lastUseMs});
        }
    }
    if (candidates.isEmpty()) return;
    std::sort(candidates.begin(), candidates.end(),
              [](const QPair<Chunk*, qint64>& a, const QPair<Chunk*, qint64>& b) {
                  return a.second < b.second;
              });
    {
        QMutexLocker l(&m_regMtx);
        QVector<Chunk*> doomed;
        for (auto& cand : candidates) {
            if (m_totalBytes.load(std::memory_order_relaxed) <= kBudgetBytes) break;
            Chunk* c = cand.first;
            {
                QMutexLocker lc(&c->mtx);
                if (c->refs.load(std::memory_order_acquire) != 1) continue;
                const qint64 sz = (qint64)c->pcm.size() * (qint64)sizeof(int16_t);
                m_totalBytes.fetch_sub(sz, std::memory_order_relaxed);
            }
            const QString key = chunkKey(c->filePath, c->stream);
            if (m_byKey.contains(key)) m_byKey.remove(key);
            doomed.append(c);
        }
        for (Chunk* c : doomed) c->release(); // queda de 1 → 0 → delete
    }
}