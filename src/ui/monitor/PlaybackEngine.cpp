// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/monitor/PlaybackEngine.h"

#include "colombina/models/Project.h"
#include "ui/timeline/TlLog.h"

#include <QTimer>
#include <QPushButton>
#include <algorithm>
#include <cmath>

// Retorna o fps do projeto (fallback 0 se sem projeto).
static double projFps(const Project* p) {
    return p ? p->fps : 0.0;
}

// Diagnóstico do playback: ligue com PIERROT_PLAY_DEBUG=1.
static bool playDbg() {
    static const bool on = qEnvironmentVariableIsSet("PIERROT_PLAY_DEBUG");
    return on;
}

// Mantém o timer periódico antigo (2x o fps) para comparar A/B no mesmo
// binário: PIERROT_TICK_PERIODIC=1. Sem a variável, o timer é single-shot e
// cada tick é agendado no limiar do próximo quadro (scheduleNextTick).
static bool periodicTick() {
    static const bool on = qEnvironmentVariableIsSet("PIERROT_TICK_PERIODIC");
    return on;
}

PlaybackEngine::PlaybackEngine() = default;
PlaybackEngine::~PlaybackEngine() = default;

void PlaybackEngine::setProject(Project* p) {
    // Troca/reset de projeto: o transporte antigo não vale mais. Para também
    // quando p não é nulo — MainWindow reusa o mesmo endereço (&m_project),
    // então "p mudou" não é um teste confiável; o que importa é haver algo
    // rodando (antes só parava com p == nullptr e o play seguia em cima do
    // projeto trocado).
    if (m_playing || (m_timer && m_timer->isActive()))
        stopPlaybackInternal();
    m_project = p;
    if (!p) m_playhead = 0.0;
}

void PlaybackEngine::setFrameInterval() {
    const double fps = projFps(m_project);
    if (!m_timer) return;
    // Timer SINGLE-SHOT: cada tick agenda o próximo no limiar do quadro
    // seguinte (scheduleNextTick). Antes o timer era periódico a 2x o fps
    // (~17 ms a 30 fps) e a apresentação ficava quantizada nessa grade: quando
    // a fase do timer cruzava um limiar, dois quadros apareciam a ~17 ms um
    // do outro (metade do período) — um micro-engasgo a cada ~1 s mesmo com
    // dropped=0. O intervalo abaixo é só o valor nominal/fallback do primeiro
    // disparo; o regime permanente usa o período real do projeto.
    // PIERROT_TICK_PERIODIC=1 volta ao timer periódico para A/B.
    m_timer->setSingleShot(!periodicTick());
    m_timer->setTimerType(Qt::PreciseTimer);
    static const int kTickDiv = [] {
        bool ok = false;
        const int d = qEnvironmentVariableIntValue("PIERROT_TICK_DIV", &ok);
        return (ok && d >= 1 && d <= 8) ? d : 2;
    }();
    m_timer->setInterval(fps > 0.0 ? qBound(2, (int)std::lround(1000.0 / fps / kTickDiv), 40) : 33);
}

// Rearma o timer para o instante do PRÓXIMO boundary de quadro. O atraso é
// calculado a partir da posição do último tick + o tempo já decorrido desde
// que ela foi amostrada (o próprio tick pode ter custado alguns ms), então a
// cadência não deriva: o intervalo fica 33/34 ms alternados a 30 fps em vez de
// deslizar até perder um frame. Um tick atrasado por bloqueio da UI também não
// desloca os seguintes — o próximo é sempre medido a partir do boundary.
void PlaybackEngine::scheduleNextTick() {
    if (periodicTick()) { // modo A/B: timer periódico antigo, só dispara
        if (m_timer) m_timer->start();
        return;
    }
    if (!m_timer || !m_playing || !m_project) return;
    const double fps = projFps(m_project);
    const double rate = std::fabs(m_playRate);
    if (fps <= 0.0 || rate < 1e-6) return;
    const double age = double(PreviewProfiler::nowNs() - m_lastTickClockNs) / 1e9;
    const double tNow = m_lastTickT + age * m_playRate;
    // O engine considera o quadro N "vencido" quando llround(t*fps) == N, ou
    // seja, em (N - 0,5)/fps. Agenda para logo depois desse limiar, mantendo a
    // mesma latência do polling antigo — mas sem a grade fixa que comprimia
    // dois quadros para ~metade do período.
    // Ré: o frame anterior (N-1) vira "vencido" em (N-1,5)/fps, não em
    // (N-0,5)/fps — a fórmula antiga rearmava o timer no instante errado
    // (já passado), causando disparo imediato/busy-loop em reprodução reversa.
    const double nextT = (m_currentFrameIndex + (m_playRate >= 0.0 ? 0.5 : -1.5)) / fps;
    double delaySec = (m_playRate >= 0.0 ? (nextT - tNow) : (tNow - nextT)) / rate;
    if (delaySec < 0.0) delaySec = 0.0; // limiar já passou (bloqueio): tenta já
    // Sem folga fixa: somar +1 ms a cada quadro enviesaria a cadência para
    // cima e exigiria um tick de "recuperação" a cada ~2 s (novo engasgo). Se
    // o timer acordar um fio antes do limiar, o tick retorna cedo e reagenda
    // com 1 ms — o desvio fica abaixo de 1 ms.
    const int ms = qBound(1, int(std::lround(delaySec * 1000.0)), 250);
    m_timer->start(ms);
}

void PlaybackEngine::seek(double t) {
    // O pedido de seek nasceu quase no zero com a agulha longe? Quem emitiu
    // o playheadChanged mandou valor errado — registra para o dump automático.
    if (t < 0.25 && m_playhead > 10.0)
        TlLog::note(QStringLiteral("seek(≈0) pedido com playhead em %1 (playing=%2)")
                        .arg(m_playhead, 0, 'f', 2).arg(m_playing ? 1 : 0));
    // Snap ao frame do projeto (playhead sempre em frame cheio).
    const double fps = projFps(m_project);
    const double snapped = (fps > 0.0) ? std::round(t * fps) / fps : std::max(0.0, t);
    if (m_playing) {
        // Scrub durante a reprodução: reancora os dois relógios na nova
        // posição e reposiciona os decoders de áudio (antes o tick ignorava
        // o salto e o playhead voltava na próxima passada). O reposicionamento
        // do mixer é assíncrono: com arquivos grandes ele leva tempo demais
        // para a UI (e congelava o sink, derrubando o relógio de áudio).
        m_playStart = snapped;
        m_clock.restart();
        m_audioLastRaw = -1.0; // próxima leitura só serve para detectar progresso
        m_awaitingAudio = false; // scrub: solta o gate do dispositivo
        m_awaitAudioDeadlineMs = -1;
        anchorAudioClock(snapped);
        onMixAudio(snapped, true);
        TlLog::note(QStringLiteral("seek playing -> %1").arg(snapped, 0, 'f', 2));
    } else if (std::fabs(snapped - m_playhead) > 0.25) {
        TlLog::note(QStringLiteral("seek pausado %1 -> %2")
                        .arg(m_playhead, 0, 'f', 2).arg(snapped, 0, 'f', 2));
    }
    applySeekInternal(snapped);
    // Scrub durante a reprodução: reancora o agendamento no boundary do novo
    // playhead, para o próximo tick não cair no meio de um quadro.
    if (m_playing && !periodicTick()) {
        m_lastTickT = m_playhead;
        m_lastTickClockNs = PreviewProfiler::nowNs();
        scheduleNextTick();
    }
}

void PlaybackEngine::applySeekInternal(double t) {
    const double fps = projFps(m_project);
    const double prev = m_playhead;
    m_playhead = (fps > 0.0) ? std::round(t * fps) / fps : std::max(0.0, t);
    if (std::fabs(m_playhead - prev) > 0.25)
        TlLog::note(QStringLiteral("applySeek %1 -> %2 (playing=%3)")
                        .arg(prev, 0, 'f', 3).arg(m_playhead, 0, 'f', 3)
                        .arg(m_playing ? 1 : 0));
    m_currentFrameIndex = std::llround(m_playhead * fps);
    {
        // onSeek decodifica/adota o quadro do playhead — é o trabalho
        // dominante do tick, então é medido aqui.
        PreviewProfiler::Scope s(&m_prof.seekNs);
        onSeek(m_playhead);
    }
    onPlayheadMoved(m_playhead);
}

void PlaybackEngine::anchorAudioClock(double t) {
    const double raw = audioClockSec();
    if (raw < 0.0) { m_audioClockOn = false; return; }
    m_audioAnchor = t - raw;
    m_audioClockOn = true;
    m_lastAnchorClockMs = m_clock.elapsed();
}

void PlaybackEngine::togglePlay() {
    if (m_playing) {
        stopPlaybackInternal();
        return;
    }
    if (!m_project || m_project->duration() <= 0) return;
    if (m_playhead >= m_project->duration() - 1e-6) m_playhead = 0.0;
    if (m_loopEnabled && m_loopOut > m_loopIn) {
        if (m_playhead < m_loopIn || m_playhead >= m_loopOut)
            m_playhead = m_loopIn;
    }
    const double fps = projFps(m_project);
    m_currentFrameIndex = std::llround(m_playhead * fps);
    m_playStart = m_playhead;
    m_clock.start();
    m_playRate = 1.0;
    m_audioClockOn = false; // sink novo: reancora no primeiro tick
    m_awaitingAudio = true;
    m_awaitAudioDeadlineMs = m_clock.elapsed() + 2000;
    m_playing = true;
    setFrameInterval();
    m_lastTickT = m_playhead;
    m_lastTickClockNs = PreviewProfiler::nowNs();
    scheduleNextTick();
    // Mostra o primeiro frame imediatamente.
    onSeek(m_playhead);
    if (m_playBtn) m_playBtn->setText(QStringLiteral("Pausar"));
    // startAudio é barato agora (sink reutilizado, sem waitReadyBeforeSink):
    // pode iniciar já, no mesmo tick do play.
    onStartAudio(m_playhead);
    onStateChanged(true);
}

void PlaybackEngine::shuttle(int dir) {
    if (dir == 0) { // K: pausa (zera a taxa — o próximo Espaço toca 1x normal)
        stopPlaybackInternal();
        return;
    }
    // J/L repetidos aceleram (1x→2x→4x); a direção oposta reinicia em 1x.
    if (m_playing) {
        if (dir > 0)
            m_playRate = (m_playRate > 0.0) ? std::min(4.0, m_playRate * 2.0) : 1.0;
        else
            m_playRate = (m_playRate < 0.0) ? std::max(-4.0, m_playRate * 2.0) : -1.0;
    } else {
        m_playRate = (dir > 0) ? 1.0 : -1.0;
    }
    // Áudio só em 1x dianteiro: ré/acelerado deixa o sink mudo (o relógio de
    // áudio não representa velocidade ≠1 e rolaria dessincronizado).
    if (m_playRate == 1.0)
        onStartAudio(m_playhead);
    else
        onStopAudio();
    if (m_playing) {
        // Mudou a velocidade/direção em pleno play: reancora o agendamento na
        // posição atual para o próximo tick usar a nova taxa imediatamente.
        if (!periodicTick()) {
            m_currentFrameIndex = std::llround(m_playhead * projFps(m_project));
            m_lastTickT = m_playhead;
            m_lastTickClockNs = PreviewProfiler::nowNs();
            scheduleNextTick();
        }
        return;
    }
    if (!m_project || m_project->duration() <= 0) return;
    const double fps = projFps(m_project);
    m_currentFrameIndex = std::llround(m_playhead * fps);
    m_playStart = m_playhead;
    m_clock.start();
    m_audioClockOn = false;
    m_awaitingAudio = (m_playRate == 1.0);
    m_awaitAudioDeadlineMs = m_awaitingAudio ? (m_clock.elapsed() + 2000) : -1;
    m_playing = true;
    setFrameInterval();
    m_lastTickT = m_playhead;
    m_lastTickClockNs = PreviewProfiler::nowNs();
    scheduleNextTick();
    if (m_playBtn) m_playBtn->setText(QStringLiteral("Pausar"));
    onStateChanged(true);
}

void PlaybackEngine::playFrom(double t) {
    // Enter (estilo Vegas): busca para a posição e começa a reproduzir dali,
    // mesmo se já estivesse tocando.
    if (!m_project || m_project->duration() <= 0) return;
    seek(std::clamp(t, 0.0, m_project->duration()));
    const double fps = projFps(m_project);
    m_currentFrameIndex = std::llround(m_playhead * fps);
    m_playStart = m_playhead;
    m_clock.start();
    m_playRate = 1.0;
    m_audioClockOn = false; // sink novo: reancora no primeiro tick
    m_awaitingAudio = true;
    m_awaitAudioDeadlineMs = m_clock.elapsed() + 2000;
    m_playing = true;
    setFrameInterval();
    m_lastTickT = m_playhead;
    m_lastTickClockNs = PreviewProfiler::nowNs();
    scheduleNextTick();
    if (m_playBtn) m_playBtn->setText(QStringLiteral("Pausar"));
    onStartAudio(m_playhead);
    onStateChanged(true);
}

void PlaybackEngine::setLoopRange(double in, double out) {
    m_loopIn = in;
    m_loopOut = out;
}

void PlaybackEngine::setLoopEnabled(bool enabled) {
    m_loopEnabled = enabled;
}

void PlaybackEngine::stopPlaybackInternal() {
    m_playing = false;
    m_playRate = 1.0;
    m_awaitingAudio = false;
    m_awaitAudioDeadlineMs = -1;
    if (m_timer) m_timer->stop();
    if (m_playBtn) m_playBtn->setText(QStringLiteral("Reproduzir"));
    m_currentFrameIndex = -1;
    m_audioClockOn = false;
    m_audioLastRaw = -1.0;
    onStopAudio();
    onStopPlaybackUI();
    onStateChanged(false);
}

// Envolve tickImpl() para registrar um sample por tick (inclusive os ticks que
// retornam cedo por ainda não ter cruzado o boundary do frame — são esses que
// revelam o tick "barato" ao lado do tick caro).
void PlaybackEngine::tick() {
    if (!PreviewProfiler::active()) {
        tickImpl();
        if (!periodicTick()) scheduleNextTick();
        return;
    }
    const qint64 t0 = PreviewProfiler::nowNs();
    tickImpl();
    m_prof.tickNs = PreviewProfiler::nowNs() - t0;
    m_prof.seq = ++m_profSeq;
    PreviewProfiler::instance().add(m_prof);
    m_prof = PreviewProfiler::Frame();
    if (!periodicTick()) scheduleNextTick();
}

void PlaybackEngine::profileStep() {
    if (!PreviewProfiler::active()) return;
    m_prof.seq = ++m_profSeq;
    PreviewProfiler::instance().add(m_prof);
    m_prof = PreviewProfiler::Frame();
}

void PlaybackEngine::tickImpl() {
    if (!m_project) { stopPlaybackInternal(); return; }
    const double fps = projFps(m_project);
    const double dur = m_project->duration();

    // ── Fase 1: relógio (wall + slew de áudio) ────────────────────────
    const qint64 clockStart = PreviewProfiler::active() ? PreviewProfiler::nowNs() : 0;

    // Tempo esperado pelo relógio de parede…
    const double elapsed = m_clock.elapsed() / 1000.0;
    const double dtTick = (m_lastTickSec < 0.0) ? 0.008 : (elapsed - m_lastTickSec);
    m_lastTickSec = elapsed;
    double t = m_playStart + elapsed * m_playRate;

    // …corrigido pelo relógio do áudio (o que se ouve de verdade). Em
    // reproduções longas o relógio de parede desvia do consumo real do sink;
    // seguir o áudio evita o acúmulo de dessincronia. A correção é suave
    // (slew) para não tremer a imagem; desvio grande (underrun longo) faz a
    // imagem saltar de volta para o áudio — MAS só quando o relógio do áudio
    // está realmente avançando. Durante um seek/scrub com arquivo pesado o
    // sink entra em underrun e processedUSecs() congela: corrigir para um
    // relógio parado fazia a agulha saltar DE VOLTA (muitas vezes para perto
    // do início). Se o áudio não avançou desde o tick anterior, confia no
    // relógio de parede até ele voltar a correr.
    const double raw = (m_playRate == 1.0) ? audioClockSec() : -1.0;

    // Espera de dispositivo: no início do play o sink pode demorar a começar
    // a consumir (device "suspend", PulseAudio a acordar). Durante isso, o
    // vídeo continua decodificando e mostrando frames (sem correção de áudio)
    // para não deixar a tela preta.
    if (m_awaitingAudio) {
        const bool live = raw > 0.0
            && (m_audioLastRaw < 0.0 || raw > m_audioLastRaw + 1e-6);
        if (!live) {
            if (m_awaitAudioDeadlineMs >= 0
                && m_clock.elapsed() < m_awaitAudioDeadlineMs) {
                // Áudio ainda acordando: segue com relógio de parede, sem
                // correção de áudio — o vídeo decodifica normalmente.
                t = m_playStart + elapsed * m_playRate;
            } else {
                m_awaitAudioDeadlineMs = -1; // timeout: segue no relógio de parede
            }
        }
        if (live || m_awaitAudioDeadlineMs < 0) {
            m_awaitingAudio = false;
            m_clock.restart();
            m_audioClockOn = false;
            t = m_playStart;
        }
    }

    if (raw >= 0.0) {
        const bool audioAdvanced = m_audioLastRaw < 0.0 || raw > m_audioLastRaw + 1e-6;
        m_audioLastRaw = raw;
        if (!m_audioClockOn) anchorAudioClock(t);
        if (m_audioClockOn && audioAdvanced) {
            const double diff = (raw + m_audioAnchor) - t;
            // Período de graça: nos primeiros 400ms após uma ancoragem (seek,
            // loop, play) o desvio ainda é resíduo da troca de posição — os
            // decoders estão sendo reposicionados. Corrigir nesse intervalo
            // teleportava a agulha para a posição velha do áudio.
            const bool graceOver = m_lastAnchorClockMs < 0
                                   || m_clock.elapsed() - m_lastAnchorClockMs > 400;
            if (std::fabs(diff) > 0.30 && graceOver) {
                if (diff < -2.0) {
                    // Áudio MUITO atrás do vídeo embora avançando: os decoders
                    // ficaram numa posição errada (seek impreciso em arquivos
                    // longos, índice esparso). O vídeo é a referência — reancora
                    // o relógio na posição atual em vez de arrastar a agulha
                    // para trás (era o "volta pro começo").
                    TlLog::note(QStringLiteral("tick: reancora (áudio atrás %1s)")
                                    .arg(-diff, 0, 'f', 1));
                    m_audioAnchor = t - raw;
                } else {
                    // Drift moderado ou áudio à frente: vídeo alcança o áudio.
                    TlLog::note(QStringLiteral("tick: pula pra frente %1 -> %2")
                                    .arg(t, 0, 'f', 2).arg(raw + m_audioAnchor, 0, 'f', 2));
                    m_playStart = raw + m_audioAnchor;
                    m_clock.restart();
                    t = m_playStart;
                    m_lastAnchorClockMs = 0;
                }
            } else {
                // Drift moderado ou áudio à frente: vídeo alcança o áudio. O
                // slew é rate-limited pela fração do tick, não por tick: antes,
                // com o timer rápido (8ms), o clamp fixo de ±2.5ms virava até
                // ~312ms/s de correção e o playhead "tremia" em torno do
                // boundary do frame (ora +0, ora +1, ora +2 por tick →
                // frame-skip contado como dropped → engasgo contínuo, pior a
                // cada segundo). Limite: ~6 frames/s de slew, suave e
                // independente da frequência do timer.
                const double maxSlew = qBound(0.0005, dtTick * 0.2, 0.004);
                t += qBound(-maxSlew, diff * 0.12, maxSlew);
            }
        }
    }

    // Determina o índice de frame com base no clock de alta precisão
    const qint64 targetFrame = std::llround(t * fps);

    // Âncora do agendamento: posição amostrada e instante monotônico em que ela
    // vale. scheduleNextTick() projeta a partir daqui para achar o próximo
    // boundary de quadro sem contar o custo deste tick duas vezes.
    m_lastTickT = t;
    m_lastTickClockNs = PreviewProfiler::nowNs();

    // Atraso sobre o agendamento. O timer é rearmado para o boundary do quadro,
    // então o intervalo agendado é ~1 período de quadro (não mais 2x o fps):
    // conta só o excedente sobre esse intervalo. Medido sempre (não só com o
    // profiler ligado) porque é a métrica que explica perda de quadro.
    {
        const qint64 now = PreviewProfiler::nowNs();
        const qint64 scheduled = m_timer ? qint64(m_timer->interval()) * 1000000 : 0;
        const qint64 over = (m_lastTickStartNs > 0 && scheduled > 0)
                                ? std::max<qint64>(0, (now - m_lastTickStartNs) - scheduled)
                                : 0;
        m_stallNs = over;
        m_lastTickStartNs = now;

        // A causa de perder quadro nesta maquina NAO e o decode (que tem ~50x de
        // folga contra o orcamento por quadro): e um travamento raro e pontual
        // do event loop, observado de 0,4 a 0,9 s e ~1 run em 8, com tick e
        // decode rapidos no mesmo instante. Como e raro demais para caçar em
        // execucoes de teste, registra com contexto na hora: hora, tamanho do
        // salto de quadro e intervalo do timer. Se aparecer num teste pesado,
        // o log diz quando e o quão.
        if (over >= kStallReportNs) {
            qWarning().noquote()
                << QStringLiteral("[play] BLOQUEIO %1ms em t=%2s | quadro %3->%4 (pulou %5) | timer=%6ms")
                       .arg(double(over) / 1e6, 0, 'f', 0)
                       .arg(t, 0, 'f', 3)
                       .arg(qlonglong(m_currentFrameIndex))
                       .arg(qlonglong(targetFrame))
                       .arg(qlonglong(targetFrame - m_currentFrameIndex))
                       .arg(qlonglong(scheduled / 1000000));
        }
    }

    if (PreviewProfiler::active()) {
        m_prof.fps = fps;
        m_prof.playhead = t;
        m_prof.clockNs = PreviewProfiler::nowNs() - clockStart;
        // Espelha o dropped do engine (linha abaixo): o indice avanca 1 por
        // tick em reproducao normal, entao "pular N quadros" e N-1, nao N.
        // Antes contava todo avanco sequencial como skip e o total batia com o
        // numero de quadros do video inteiro.
        m_prof.skipped = std::max(0, std::abs(int(targetFrame - m_currentFrameIndex)) - 1);
        m_prof.wallMs = QDateTime::currentMSecsSinceEpoch();
        m_prof.stallNs = double(m_stallNs);
    }

    // Se o timer acordou ligeiramente antes de 1 frame inteiro passar, não
    // repete nem duplica o frame. No shuttle o frame anda para trás (ré):
    // avança só quando o alvo cruzou o frame atual na direção da taxa.
    if (m_playRate >= 0.0) {
        if (targetFrame <= m_currentFrameIndex) return;
        // Frame-skip: quantos frames o playhead pulou desde o último tick.
        // Se >1, o decode não acompanhou — conta como dropped.
        const qint64 skip = targetFrame - m_currentFrameIndex - 1;
        if (skip > 0) { m_droppedFrames += skip; m_droppedMonotonic += skip; }
    } else {
        if (targetFrame >= m_currentFrameIndex) return;
        const qint64 skip = m_currentFrameIndex - targetFrame - 1;
        if (skip > 0) { m_droppedFrames += skip; m_droppedMonotonic += skip; }
    }

    if (PreviewProfiler::active()) {
        // delta por tick na série, acumulado no mesmo Frame: por construção a
        // soma de `dropped` na série é igual ao `droppedTotal` do relatório.
        m_prof.dropped = int(m_droppedMonotonic - m_droppedProfSnapshot);
        m_prof.droppedTotal = m_droppedMonotonic;
        m_droppedProfSnapshot = m_droppedMonotonic;
    }

    // Log de diagnóstico: mostra a cada frame cruzado o estado do relógio.
    // Consegue revelar se o slew está tremendo, se o áudio desvia em rajadas
    // (→ re-seeks) ou se o skip cresce progressivamente com o tempo (=Decode
    // não aguenta → vídeo engasga com áudio perfeito).
    if (playDbg()) {
        const double audioDiff = (raw >= 0 && m_audioClockOn)
                                 ? (raw + m_audioAnchor) - t : 0.0;
        const double ms = qBound(0.0005, dtTick * 0.2, 0.004);
        const double slew = (raw >= 0 && m_audioClockOn)
                            ? qBound(-ms, audioDiff * 0.12, ms) : 0.0;
        qDebug().noquote() << QStringLiteral("[play] tick t=%1 dt=%2s audioDiff=%3s slew=%4s skip=%5 drop=%6")
                  .arg(t, 0, 'f', 3)
                  .arg(dtTick, 0, 'f', 4)
                  .arg(audioDiff, 0, 'f', 4)
                  .arg(slew, 0, 'f', 5)
                  .arg(targetFrame - m_currentFrameIndex)
                  .arg(m_droppedFrames);
    }

    m_currentFrameIndex = targetFrame;
    if (PreviewProfiler::active()) m_prof.frameIdx = targetFrame;
    if (fps <= 0.0) t = m_playStart + elapsed * m_playRate;

    if (m_loopEnabled && m_loopOut > m_loopIn) {
        if (t >= m_loopOut - 1e-9) {
            m_playStart = m_loopIn;
            m_currentFrameIndex = std::llround(m_loopIn * fps);
            m_clock.restart();
            anchorAudioClock(m_loopIn); // o sink continua rodando: compensa no anchor
            applySeekInternal(m_loopIn);
            if (m_playRate == 1.0) onMixAudio(m_loopIn, true);
            return;
        }
        if (t <= m_loopIn + 1e-9) {
            // Ré/negativo alcançou o início do loop: volta ao fim.
            m_playStart = m_loopOut;
            m_currentFrameIndex = std::llround(m_loopOut * fps);
            m_clock.restart();
            anchorAudioClock(m_loopOut);
            applySeekInternal(m_loopOut);
            return;
        }
    }
    if (t >= dur) {
        applySeekInternal(dur);
        stopPlaybackInternal();
        return;
    }
    if (t <= 0.0) {
        applySeekInternal(0.0);
        stopPlaybackInternal();
        return;
    }

    applySeekInternal(t); // onSeek (decodifica o quadro) roda dentro daqui
    {
        PreviewProfiler::Scope s(&m_prof.prefetchNs);
        onPrefetch();
    }
    // Mixer acompanha o playhead: volumes/fades e troca de clipes acontecem
    // aqui, sem reiniciar o sink a cada transição. No shuttle (≠1x) o sink
    // fica mudo (stopAudio) e não deve ser reposicionado por frame.
    if (m_playRate == 1.0) {
        PreviewProfiler::Scope s(&m_prof.mixNs);
        onMixAudio(t, false);
    }
}

// Clipe de vídeo (com mídia) no topo em `t`. Clipes de texto independentes são
// ignorados aqui (não têm quadro para decodificar); o texto é desenhado por
// cima do vídeo no paintEvent.
// Clipe de vídeo (com mídia) no topo em `t`. Clipes de texto independentes são
// ignorados aqui (não têm quadro para decodificar); o texto é desenhado por
// cima do vídeo no paintEvent do Preview.
//
// Empilhamento: a faixa de índice 0 é a de TOPO (como V1 no Premiere), e o
// paintEvent compõe de baixo para cima percorrendo size()-1 → 0. Por isso o
// PRIMEIRO match vence: ele é o clipe visualmente mais alto. Já houve aqui um
// `return` no último match, achando que índice maior era o topo — é o
// contrário. Para trocar a ordem de composição, o lugar é o paintEvent.
const Clip* PlaybackEngine::clipAt(double t) const {
    if (!m_project) return nullptr;
    for (int tr = 0; tr < (int)m_project->videoTracks.size(); ++tr) {
        const Track& track = m_project->videoTracks[tr];
        if (!track.visible) continue;   // faixa oculta (olho) não é decodificada
        // Track de Mesa gera quadro mesmo sem mídia própria (a composição é a
        // fonte de vídeo).
        const bool mesaTrack = m_project->findMesaForTrack(track.id) != nullptr;
        const Clip* best = nullptr;
        for (const Clip& c : track.clips) {
            if (t >= c.pos && t < c.pos + c.dur && !c.isText) {
                const MediaItem* m = m_project->findMedia(c.mediaIdAt(t - c.pos));
                const bool hasVideo = mesaTrack || (m && m->hasVideo);
                if (hasVideo && (!best || c.pos > best->pos)) best = &c;
            }
        }
        if (best) return best;
    }
    return nullptr;
}

qint64 PlaybackEngine::consumeDroppedFrames() {
    const qint64 n = m_droppedFrames;
    m_droppedFrames = 0;
    return n;
}
