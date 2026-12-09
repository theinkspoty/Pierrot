// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/monitor/PreviewWidget.h"
#include <cstdint>

#include "ui/dialogs/SettingsDialog.h"
#include "ui/timeline/TlLog.h"
#include "colombina/CrashReporter.h"
#include "colombina/ffmpeg/ProxyManager.h"
#include "colombina/ffmpeg/AudioConformCache.h"
#include "colombina/audio/EqBiquad.h"
#include "colombina/ofx/OfxRenderer.h"
#include "colombina/ofx/OfxPluginManager.h"
#include "colombina/frei0r/Frei0rPluginManager.h"
#include "colombina/fx/ColorGrade.h"
#include "ui/monitor/ScopeWidget.h"
#include "colombina/export/LainkaFx.h"
#include "ui/core/Theme.h"
#include "ui/monitor/MonitorUtils.h"
#include "colombina/generators.h"
#include "colombina/render/TextRender.h"
// DSP dos efeitos de áudio (AudioFx/GraphicEq/ParametricEqDsp) e os helpers
// de diagnóstico/config do preview (playDbg/audioDbg/composeDbg/
// previewAudioFormat/desengasgaIntervalMs) — vidrados em
// headers próprios, compartilhados com FrameWorker/FramePipeline/AudioMixer.
#include "ui/audio/AudioFxDsp.h"
#include "ui/audio/AudioMixer.h"
#include "ui/monitor/PreviewDebug.h"
#include "colombina/ffmpeg/SourcePool.h"
#include "colombina/ffmpeg/FramePipeline.h"
#include "laartman/core/DecoderMetrics.h"
#include "ui/monitor/FrameWorker.h"
#include "ui/monitor/MonitorScrubBar.h"

#include <QPainter>
#include <QPixmap>
#include <QPolygon>
#include <QTimer>
#include <QtConcurrent/QtConcurrent>
#include <QThread>
#include <QElapsedTimer>
#include <QPushButton>
#include <QToolButton>
#include <QMenu>
#include <QAction>
#include <QLabel>
#include <QComboBox>
#include <QSignalBlocker>
#include <QPointer>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QShortcut>
#include <QIODevice>
#include <QAudioFormat>
#include <QPainterPath>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QSettings>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QAudioSink>
#include <QMediaDevices>
#else
#include <QAudioOutput>
#include <QAudioDeviceInfo>
#endif
#include <algorithm>
#include <atomic>
#include <QDebug>
#include <cmath>
#include <climits>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>
#include <utility>
#include <QHash>
#include <QMutex>


#include "ui/monitor/PreviewPriv.h"
using namespace LainkaFx;

void PreviewWidget::onFrameReady(const QString& clipId, const QString& path, double t, int maxW,
                                 const QImage& img, bool processed) {
    handleFrameReady(clipId, path, t, maxW, img, processed, /*fromLayer=*/false);
}

void PreviewWidget::handleFrameReady(const QString& clipId, const QString& path, double t, int maxW,
                                     const QImage& img, bool processed, bool fromLayer, int coil) {
    // Latência do decode SÓ do worker do topo: o m_perfWorkerStartNs é o
    // dispatch do último quadro do topo — se um resultado de CAMADA chegasse
    // segundos depois, a subtração gerava latência falsa de 1 s (poluía o
    // p99 do profiler; o H3 separou os workers, separe a métrica também).
    const qint64 workerLatNs =
        (!fromLayer && PreviewProfiler::active() && m_perfT.isValid() && m_perfWorkerStartNs > 0)
            ? m_perfT.nsecsElapsed() - m_perfWorkerStartNs
            : 0;
    if (PreviewProfiler::active() && !fromLayer) {
        profFrame().workerNs = workerLatNs; // latência do decode: dispatch -> quadro pronto
        profFrame().cacheHits = FrameCache::hits();
        profFrame().cacheMisses = FrameCache::misses();
        profFrame().decSeekNs = qint64(DecoderMetrics::instance().lastSeekNs());
        profFrame().decDiscard = DecoderMetrics::instance().lastDiscard();
        profFrame().decWorkNs = qint64(DecoderMetrics::instance().lastWorkNs());
    }
    // Latência do worker de CAMADAS (H3): antes era invisível (workerNs e o
    // aviso LENTO eram gated em !fromLayer) — o vídeo de baixo "ficando mais
    // lento" com topo animado não aparecia em métrica nenhuma. Agora mede e
    // avisa igual ao topo. Com sistema magnético (N bobinas) a latência é POR
    // bobina: m_perfLayerStartNs[coil] é o dispatch da bobina que entregou.
    if (PreviewProfiler::active() && fromLayer && coil >= 0
        && coil < m_perfLayerStartNs.size()) {
        // Entrega contada MESMO sem amostra de latência (start zerado = dispatch
        // não registrado): a bobina foi ocupada e liberada, e a régua do A/B
        // (dispatches vs deliveries por bobina) precisa desse evento.
        const double latNs = m_perfLayerStartNs[coil] > 0
            ? double(PreviewProfiler::nowNs() - m_perfLayerStartNs[coil]) : -1.0;
        PreviewProfiler::instance().addCoilDelivery(coil, latNs);
        // Máscara de entregas do tique (série verbose `cmask`): com N bobinas
        // entregando no mesmo tique, `lay` guarda só a última — a máscara
        // mostra o paralelismo real (bits = bobinas que entregaram aqui).
        profFrame().coilMask |= quint16(1u << coil);
        if (latNs >= 0.0) {
            profFrame().layerNs = latNs;
            if (latNs > 500000000.0)
                qWarning().noquote() << QStringLiteral(
                    "[worker] decode LENTO (camada) %1 ms → %2 (t=%3, %4px)")
                    .arg(latNs / 1e6, 0, 'f', 0)
                    .arg(path).arg(t, 0, 'f', 3).arg(maxW);
        }
    }
    // Latência "apertar play -> 1º quadro na tela" (só diagnostica; com o
    // warmPlayhead no playhead parado deve cair de centenas de ms para dezenas).
    if (m_playStartNs > 0 && !img.isNull()) {
        const double dtMs = (PreviewProfiler::nowNs() - m_playStartNs) / 1e6;
        if (playDbg())
            qDebug().noquote()
                << QStringLiteral("[play] 1º quadro %1ms após o play").arg(dtMs, 0, 'f', 0);
        m_playStartNs = 0; // mede só o primeiro quadro de cada play
    }
    {
        QMutexLocker l(&m_frameMutex);
        if (fromLayer) {
            // Resultado de uma bobina de camadas (H3/sistema magnético): só o
            // estado da bobina QUE ENTREGOU zera; as demais bobinas e o worker
            // principal seguem com seus decodes.
            if (coil >= 0 && coil < m_layerBusy.size()) {
                m_layerBusy[coil] = false;
                m_hasLayerInflight[coil] = false;
            }
        } else {
            m_workerBusy = false;
            m_hasInflightReq = false;
            m_perfWorkerStartNs = 0;
            if (workerLatNs > 0) m_perf.workerMs = workerLatNs / 1000000;
        }
        kickFrameWorker(); // continua com o próximo pedido, se houver
    }

    // ── Adaptive quality: monitora latência do decode ──────────────
    if (m_playing && m_perf.workerMs > 0 && m_project && m_project->fps > 0.0) {
        const double frameMs = 1000.0 / m_project->fps;
        // Média móvel exponencial (suaviza spikes).
        m_adaptiveDecodeMsAvg = m_adaptiveDecodeMsAvg * 0.8 + m_perf.workerMs * 0.2;
        if (m_adaptiveDecodeMsAvg > frameMs * 1.2) {
            ++m_adaptiveSlowCount;
        } else {
            m_adaptiveSlowCount = std::max(0, m_adaptiveSlowCount - 1);
        }
        // 5 ticks consecutivos lentos → baixa resolução.
        if (m_adaptiveSlowCount >= 5 && !m_adaptiveActive) {
            m_adaptiveBaseQuality = m_previewQuality;
            const int levels[] = {3840, 1080, 720, 480, 360};
            for (int i = 0; i < 5; ++i) {
                if (m_previewQuality >= levels[i] && levels[i] < m_previewQuality) {
                    setPreviewQuality(levels[i]);
                    m_adaptiveActive = true;
                    break;
                }
            }
        }
        // Recupera quando a latência normaliza por 30 ticks.
        if (m_adaptiveActive && m_adaptiveDecodeMsAvg < frameMs * 0.7) {
            m_adaptiveSlowCount -= 2;
            if (m_adaptiveSlowCount <= 0) {
                setPreviewQuality(m_adaptiveBaseQuality);
                m_adaptiveActive = false;
                m_adaptiveSlowCount = 0;
            }
        }
        // Acumula dropped frames para o overlay.
        m_perf.droppedTotal += consumeDroppedFrames(); // só o overlay do live
    }

    if (img.isNull() || !m_project) return;

    const Clip* clip = nullptr;
    for (const Track& tr : m_project->videoTracks)
        for (const Clip& c : tr.clips)
            if (c.id == clipId) { clip = &c; break; }
    if (!clip) return;
    // Multicam: a mídia ativa é a do ângulo no playhead (mediaIdAt), não a base
    // (mediaId). Validar pela base descartava todo frame correto do ângulo ativo
    // e travava o monitor no conteúdo do clipe anterior ("mostra outro clipe").
    const MediaItem* m = m_project->findMedia(clip->mediaIdAt(m_playhead - clip->pos));
    if (!m) return;
    if (resolvePreviewVideo(m->filePath) != path) return;
    if (PreviewProfiler::active())
        profFrame().proxy = (path != m->filePath); // o quadro exibido veio de proxy?

    // Resultado de um clipe que JÁ NÃO está ativo no playhead (o corte/scrub
    // mudou enquanto o worker decodificava): o quadro é válido para o alvo
    // ANTIGO, não para o estado atual do monitor. O decode não se perde — o
    // FrameCache (L4) guarda o quadro por (path, t, maxWidth) — então
    // descartar aqui só evita lixo no cache de camadas e pinturas com
    // conteúdo de posição vencida. (ideia da branch fix/preview-stale-frame,
    // implementada sem destruir o arquivo 🙂)
    if (m_playhead < clip->pos - 1e-6 || m_playhead >= clip->pos + clip->dur + 1e-6)
        return;

    // Ignora quadros decodificados para outra posição (scrub/seek rápido muito
    // distante). Durante a REPRODUÇÃO exige proximidade de poucos quadros: antes
    // aceitava qualquer frame a até 1,5 s, o que fazia a tela exibir um trecho
    // errado do clipe (parecia "outro clipe") enquanto o áudio ia no lugar certo.
    // EXCEÇÃO (virada de corte): o PRIMEIRO frame de um clipe NOVO chega
    // atrasado por definição (decode/open no momento da virada) e rejeitá-lo
    // desperdiçava o decode + pedia de novo = preto prolongado e frames
    // perdidos no corte. Aceitamos com uma tolerância própria, maior, porém
    // LIMITADA (kFirstFrameTolS): exibir o começo do clipe certo um pouco
    // atrasado é melhor que preto, mas nunca seguramos um trecho muito distante
    // (o antigo 1,5 s mostrava conteúdo visivelmente fora de sincronia).
    const bool isNewClip = (m_shownClipId != clipId);
    constexpr double kFirstFrameTolS = 0.5;
    const double wantT = clipSrcTime(*clip, m_playhead - clip->pos);
    const double tol = isNewClip
        ? std::max(kFirstFrameTolS, 3.0 / std::max(1.0, projFps(m_project)))
        : (m_playing ? (3.0 / std::max(1.0, projFps(m_project))) : 1.5);
    if (std::fabs(wantT - t) > tol) return;

    // Quantum a que o playhead (já cruzou o frame) está à frente do quadro que
    // acabou de decodificar. >1 frame em reprodução = o vídeo está atrasado e
    // vai ENGASGAR (re-exibir) mesmo com o áudio perfeito.
    if (playDbg() && m_playing && std::fabs(t - wantT) <= tol) {
        const double aheadFrames = (wantT - t) * projFps(m_project);
        if (std::fabs(aheadFrames) > 0.5)
            qDebug().noquote() << QStringLiteral("[play] frame atraso %1f (dec %2s playhead %3s) lat %4ms q %5 %6")
                      .arg(aheadFrames, 4, 'f', 1)
                      .arg(t, 0, 'f', 3)
                      .arg(wantT, 0, 'f', 3)
                      .arg(static_cast<double>(m_perf.workerMs), 0, 'f', 0)
                      .arg(maxW)
                      .arg(path);
    }

    // Outlier de decode (P4): acima de 500 ms um frame é EVENTO, não ruído —
    // avisa sempre (não só com debug) e com o CAMINHO da mídia, para caçar a
    // fonte culpada (o outlier de 1,4 s da sessão de estresse era invisível:
    // a métrica dizia "max" mas não quem).
    if (workerLatNs > 500000000LL)
        qWarning().noquote() << QStringLiteral("[worker] decode LENTO %1 ms → %2 (t=%3, %4px, lat=%5ms)")
                                 .arg(double(workerLatNs) / 1e6, 0, 'f', 0)
                                 .arg(path)
                                 .arg(t, 0, 'f', 3)
                                 .arg(maxW)
                                 .arg(static_cast<double>(m_perf.workerMs), 0, 'f', 0);

    // Quadro do clipe do TOPO: caminho atual do preview (com prefetch/pan-crop).
    const Clip* top = clipAt(m_playhead);
    if (composeDbg())
        qDebug() << "[compose] frameReady clipId=" << clipId
                 << "path=" << path << "t=" << t
                 << "top=" << (top ? top->id : QString())
                 << "isTop=" << (top && top->id == clipId);
    if (top && top->id == clipId) {
        {
            QMutexLocker l(&m_frameMutex);
            m_shownPath = path;
            m_shownClipId = clipId; // posse: o fast-path só desenha o frame do dono
            m_shownT = t;
            m_shownW = maxW;
            m_shownFx = processed;   // m_frameFull já chegou cortado/efeituado
        }
        m_frameFull = img;
        m_lastSrcT = t;
        m_lastDecodeW = maxW;
        m_lastFile = path;

        // Ladder de degradação simples: se o decode está lento, reduz a
        // resolução de decodificação; quando estabiliza, sobe de volta.
        if (workerLatNs > 150000000LL) {
            if (m_degradationLevel < 2) ++m_degradationLevel;
            m_goodFrames = 0;
        } else if (workerLatNs < 50000000LL) {
            if (++m_goodFrames > 12 && m_degradationLevel > 0) {
                --m_degradationLevel;
                m_goodFrames = 0;
            }
        } else {
            m_goodFrames = 0;
        }

        // Pré-aquecimento (warmup) do clipe seguinte: se o clipe atual está
        // perto do fim, abre (em background) o decoder do próximo clipe da
        // mesma faixa, para o corte não pagar open() a frio.
        if (m_project && top->dur > 1e-6) {
            const double remaining = (top->pos + top->dur) - m_playhead;
            if (remaining > 0.0 && remaining < 2.0
                && m_warmedNextClipId != top->id) {
                const Clip* nextClip = nullptr;
                for (int tr = 0; tr < (int)m_project->videoTracks.size(); ++tr) {
                    const Track& track = m_project->videoTracks[tr];
                    bool inTrack = false;
                    for (const Clip& c : track.clips)
                        if (c.id == top->id) { inTrack = true; break; }
                    if (!inTrack) continue;
                    for (const Clip& c : track.clips) {
                        if (c.isText) continue;
                        if (c.pos > top->pos + 1e-6
                            && (!nextClip || c.pos < nextClip->pos))
                            nextClip = &c;
                    }
                    break;
                }
                if (nextClip) {
                    const MediaItem* nmi = m_project->findMedia(
                        nextClip->mediaIdAt(0.0));
                    if (nmi && nmi->hasVideo && !nmi->isSolid
                        && !nmi->filePath.isEmpty()) {
                        m_warmedNextClipId = top->id;
                        const QString npath = resolvePreviewVideo(nmi->filePath);
                        QtConcurrent::run([npath]() {
                            SourcePool::instance().acquire(npath);
                        });
                    }
                }
            }
        }
        if (processed) {
            // Camada rápida: crop + efeitos básicos/máscaras foram aplicados na
            // thread de vídeo — aplicar applyCrop() aqui duplicaria o pipeline.
            m_frame = img;
        } else {
            applyCrop();
        }
        update();
        return;
    }

    // Quadro de uma camada INFERIOR: guarda no cache de camadas (cortado + LAINKA).
    QImage cropped;
    if (processed) {
        // Já veio cortado + com efeitos básicos/máscaras da thread do worker.
        cropped = img;
    } else {
        const double rel = m_playhead - clip->pos;
        int cL, cR, cT, cB;
        clipCrop(*clip, rel, cL, cR, cT, cB);
        cropped = applyCropTo(img, cL, cR, cT, cB);
        // Aplica LAINKA também em camadas inferiores.
        if (clip->lainkaEnabled) {
            double srcT = clipSrcTime(*clip, m_playhead - clip->pos);
            const double pfps = projFps(m_project);
            const int effSkip = (clip->lainkaTargetFps > 0 && pfps > 1.0)
                ? std::max(1, (int)std::lround(pfps / clip->lainkaTargetFps))
                : clip->lainkaSkip;
            if (effSkip > 1)
                srcT = lainkaQuantizeTime(srcT, effSkip, pfps);
            cropped = lainkaApplyFx(cropped, clip->id, srcT,
                                    clip->lainkaSkip, clip->lainkaJitterPos,
                                    clip->lainkaJitterRot, clip->lainkaJitterScale,
                                    clip->lainkaFlicker, clip->lainkaFlickerSpeed,
                                    clip->lainkaWarpAmount, clip->lainkaWarpSpeed,
                                    clip->lainkaWarpGrid, clip->lainkaOnionSkin,
                                    clip->lainkaDustAmount, clip->lainkaScratchAmount,
                                    clip->lainkaMotionBlur, clip->lainkaOpacity,
                                    clip->lainkaTargetFps, clip->lainkaAntialias,
                                    QImage());
        }
        // Aplica efeitos básicos também em camadas inferiores.
        applyBasicEffectsOn(cropped, *clip, m_playhead - clip->pos);
        // MotiOn/OFX/frei0r das camadas inferiores (paridade com a exportação —
        // antes só o topo recebia; com LAINKA o worker não pôde aplicar).
        applyTemporalFxOn(cropped, *clip, m_playhead, m_playhead - clip->pos,
                          m_ofxManager, m_frei0rManager);
    }
    {
        QMutexLocker l(&m_frameMutex);
        m_layerCache[clipId] = {cropped, path, t, maxW};
    }
    update();
}

void PreviewWidget::onPrefetchReady(const QString& path, double t, int maxW, const QImage& img) {
    const qint64 latNs =
        (PreviewProfiler::active() && m_perfT.isValid() && m_perfPrefetchStartNs > 0)
            ? m_perfT.nsecsElapsed() - m_perfPrefetchStartNs : 0;
    if (PreviewProfiler::active()) profFrame().prefetchLatNs = latNs;
    QMutexLocker l(&m_frameMutex);
    if (latNs > 0) m_perf.prefetchLatMs = latNs / 1000000;
    m_perfPrefetchStartNs = 0;
    // Quadro do clipe de trás (transição ativa). Resposta do pedido em voo:
    // limpa o flag mesmo se for descartada (largura/tempo divergente), para o
    // próximo tick poder re-mirar o alvo.
    if (m_underRequested && m_underPath == path) {
        m_underPending = false;
        if (std::fabs(m_underT - t) < 1e-4 && m_underW == maxW)
            m_underFrame = img.isNull() ? QImage() : applyCropTo(img, m_underCropL,
                                                                  m_underCropR,
                                                                  m_underCropT,
                                                                  m_underCropB);
    }
    // Dedup por alvo (path+t), sem exigir largura igual: a resposta vem na
    // largura PEDIDA, que pode ter mudado (ladder) enquanto estava em voo —
    // descartá-la deixava requested=true para sempre e o corte sem prefetch.
    if (m_prefetch.requested && m_prefetch.path == path
        && std::fabs(m_prefetch.t - t) < 1e-4) {
        m_prefetch.img = img;
        m_prefetch.valid = !img.isNull();
        m_prefetch.invoked = false; // pronto (ou falhou): permite novo ciclo
        if (img.isNull()) m_prefetch.requested = false; // falhou: encerra o ciclo
    }
    // O prefetch liberou o caminho — retoma os decodeOne's que estavam esperando.
    m_workerBusy = false;
    kickFrameWorker();
}

void PreviewWidget::onBgPrefetchDone(const QString& path, double t, int maxW,
                                     const QImage& frame0, const QImage& frame1) {
    Q_UNUSED(frame1);
    Q_UNUSED(maxW); // resposta aceita em qualquer largura (ladder pode mudar no voo)
    const qint64 latNs =
        (PreviewProfiler::active() && m_perfT.isValid() && m_perfPrefetchStartNs > 0)
            ? m_perfT.nsecsElapsed() - m_perfPrefetchStartNs : 0;
    if (PreviewProfiler::active()) profFrame().prefetchLatNs = latNs;
    {
        QMutexLocker l(&m_frameMutex);
        if (latNs > 0) m_perf.prefetchLatMs = latNs / 1000000;
        m_perfPrefetchStartNs = 0;
        // Dedup por alvo (path+t), sem exigir largura: exigir maxW igual
        // descartava a resposta quando a ladder mudou decW no meio do voo —
        // requested ficava true, invoked false, e o corte chegava sem frame.
        if (m_prefetch.requested && m_prefetch.path == path
            && std::fabs(m_prefetch.t - t) < 1e-4) {
            m_prefetch.img = frame0;
            m_prefetch.valid = !frame0.isNull();
            m_prefetch.invoked = false;
            if (frame0.isNull()) m_prefetch.requested = false;
        }
    }
    // O decoder NÃO vem junto: o prefetch só aqueceu o pool (a entrada segue
    // quente). No corte, o FrameWorker pega o mesmo decoder já quente na
    // posição do próximo clipe — sem troca de posse, sem fila.
}

void PreviewWidget::onBgPrefetchFailed(const QString& path) {
    QMutexLocker l(&m_frameMutex);
    if (m_prefetch.requested && m_prefetch.path == path) {
        m_prefetch.valid = false;
        m_prefetch.requested = false;
    }
}

// Próximo clipe que começa depois do fim de `c` (varredura igual à do
// updatePrefetch: próximo início de clipe na timeline, preferindo faixa de cima).
static const Clip* clipAfter(const Project* p, const Clip* c) {
    if (!p || !c) return nullptr;
    const double start = c->pos + c->dur;
    const Clip* found = nullptr;
    double nextPos = 1e9;
    for (int tr = (int)p->videoTracks.size() - 1; tr >= 0; --tr) {
        for (const Clip& cc : p->videoTracks[tr].clips) {
            if (cc.pos >= start - 1e-4 && cc.pos < nextPos) {
                nextPos = cc.pos;
                found = &cc;
            }
        }
    }
    return found;
}

void PreviewWidget::updatePrefetch() {
    if (!m_project || !m_frameWorker || !m_playing) return;
    // Durante uma transição o canal de prefetch decodifica o clipe de trás.
    if (m_transAlpha >= 0.0) return;
    const Clip* clip = clipAt(m_playhead);
    if (!clip) {
        QMutexLocker l(&m_frameMutex);
        m_prefetch.valid = false;
        m_prefetch.requested = false;
        return;
    }
    // ── Próxima virada de TOPO (não só "fim do clipe atual") ─────────────
    // O topo muda quando o clipe atual termina OU quando um clipe de faixa
    // acima começa no meio dele (ex.: emote sobre o vídeo). Candidatos: todos
    // os inícios de clipe à frente + o fim do atual; o primeiro em que
    // clipAt() devolve outro id é a virada real. Sem isto o prefetch mirava
    // errado e os cortes por sobreposição ficavam sem pedido (requested=0).
    const double fps = std::max(1.0, projFps(m_project));
    // Primeiro boundary k/fps ≥ x. NÃO usar ceil(x*fps - eps): quando x*fps
    // cai1 ULP ACIMA do inteiro (ex: pos=37.93333333333334 → pos*fps=1138.0
    // mas pos > 1138/30), o epsilon empurrava para1138 e o boundary real é
    // 1139 — o corte acontecia1 frame depois e o alvo era re-mirado pro
    // clipe seguinte (medido: corte t=37.967 com dt=4.6s). round + checagem
    // de volta é robusto dos dois lados do erro de multiplicação.
    auto firstGrid = [fps](double x) {
        const double k = std::round(x * fps);
        return (k / fps < x) ? (k + 1.0) / fps : k / fps;
    };
    double nextT = -1.0;
    const Clip* nextClip = nullptr;
    {
        QVector<double> cand;
        cand.reserve(32);
        for (const Track& tr : m_project->videoTracks) {
            for (const Clip& c : tr.clips)
                cand.append(c.pos); // SEM margem sobre o playhead: a margem
        }                          // excluía o próximo clipe no grid
        cand.append(clip->pos + clip->dur); // fim do topo atual
        std::sort(cand.begin(), cand.end());
        for (double t : cand) {
            const double tb = firstGrid(t); // boundary que o playhead visitará
            if (tb < m_playhead) continue;
            const Clip* at = clipAt(tb);
            // A checagem de id é a guarda real: se tb é o início do topo
            // atual, clipAt devolve o mesmo clipe e o candidato é ignorado.
            if (at && at->id != clip->id) { nextT = tb; nextClip = at; break; }
        }
    }
    if (!nextClip) return;

    // Cadeia de clipes curtos: se o próximo é IMAGEM (corte barato) e dura
    // <1s, o frame0 nasce tarde demais (só durante o clipe curto) para o
    // corte DEPOIS dele — o pedido chegava em voo (medido: t=8.367,
    // remain=0.333s, GOP do vídeo >300ms). Mira já no clipe seguinte, que
    // tem o tempo inteiro do clipe curto + o seu para se preparar.
    if (nextClip->dur < 1.0) {
        const MediaItem* nm = m_project->findMedia(nextClip->mediaId);
        if (nm && nm->duration <= 0.0) { // imagem/still: corte é ~instantâneo
            if (const Clip* after = clipAfter(m_project, nextClip)) {
                nextClip = after;
                nextT = firstGrid(after->pos);
            }
        }
    }

    const double remain = nextT - m_playhead;
    // Janela dinâmica: precisa cobrir o open() FRIO do próximo arquivo
    // (~1.3-1.5s medido, até ~2s em disco lento/rede) com folga, senão o warm
    // chega depois do corte e o worker paga o open na thread do decode (foi o
    // stall de 1,3s da sessão de referência). Antes era ≤5s; agora até 12s para
    // clipes longos, mínimo 3s para clipes curtos (o corte está próximo de
    // qualquer forma).
    const double window = qMin(12.0, qMax(3.0, clip->dur * 0.9));
    if (remain > window || remain <= 0.0) return;

    const MediaItem* nextMedia = m_project->findMedia(nextClip->mediaId);
    if (!nextMedia || !nextMedia->hasVideo) return;

    // ── srcT previsto: MESMO cálculo do consumo em updateFrame ───────────
    // O corte acontece no primeiro boundary de quadro ≥ nextClip->pos; o
    // consumo compara o prefetch contra clipSrcTime() nesse rel + a mesma
    // quantização LAINKA. Pedir `nextClip->in` puro rejeitava o frame pronto
    // (tolerância de 0.5 frame) toda vez que a posição não era alinhada ao
    // grid ou o clipe tinha LAINKA com skip>1.
    const double firstPh = firstGrid(nextClip->pos);
    double srcT = clipSrcTime(*nextClip, std::max(0.0, firstPh - nextClip->pos));
    if (nextClip->lainkaEnabled) {
        const int effSkip = (nextClip->lainkaTargetFps > 0 && fps > 1.0)
            ? std::max(1, (int)std::lround(fps / nextClip->lainkaTargetFps))
            : nextClip->lainkaSkip;
        if (effSkip > 1) srcT = lainkaQuantizeTime(srcT, effSkip, fps);
    }
    // Prefetch no mesmo tamanho do quadro com qualidade (nunca abaixo da tela).
    const int widgetW = m_videoRect.width() > 0 ? m_videoRect.width() : 960;
    const int baseW = qMax(m_previewQuality, widgetW);
    int degradedCap = baseW;
    if (m_degradationLevel >= 1) degradedCap = qMax(160, baseW / 2);
    if (m_degradationLevel >= 2) degradedCap = qMax(160, baseW / 3);
    const int decW = qMax(160, qMin(baseW, degradedCap));
    const QString vpath = resolvePreviewVideo(nextMedia->filePath);

    // ── Frame0 do próximo clipe (crítico: o corte mais próximo) ──────────
    // Decide ANTES do warm-ahead e despacha logo, para que decode(N1) seja o
    // primeiro da fila da thread bg (nunca atrasado pelo warm do 2º clipe).
    bool needFrame0 = false;
    {
        QMutexLocker l(&m_frameMutex);
        if (m_perfT.isValid()) m_perfPrefetchStartNs = m_perfT.nsecsElapsed();
        // Dedup por alvo (path+t). A largura NÃO invalida: a ladder de
        // degradação muda decW no meio do voo e o antigo `maxW == decW`
        // descartava frame pronto/em voo → re-pedido em loop → corte sem
        // prefetch. O consumo aceita qualquer largura (uma frame em resolução
        // trocada é invisível; o requestFrame seguinte já pede no decW atual).
        if (m_prefetch.requested && m_prefetch.path == vpath
            && std::fabs(m_prefetch.t - srcT) < 1e-4) {
            needFrame0 = false; // já solicitado ou já pronto
        } else {
            m_prefetch.path = vpath;
            m_prefetch.t = srcT;
            m_prefetch.maxW = decW;
            m_prefetch.img = QImage();
            m_prefetch.valid = false;
            m_prefetch.requested = true;
            m_prefetch.invoked = true; // despachado agora (re-despachado se o corte chegar sem terminar)
            m_prefetch.clipEnd = clip->pos + clip->dur;
            needFrame0 = true;
        }
    }
    if (needFrame0 && m_pipeline) {
        if (playDbg())
            qDebug().noquote()
                << QStringLiteral("[pf] pedido nextT=%1 next=%2 t=%3 remain=%4")
                       .arg(nextT, 0, 'f', 3)
                       .arg(nextMedia->name)
                       .arg(srcT, 0, 'f', 4)
                       .arg(remain, 0, 'f', 3);
        // V1: o passo do prefetch interno também em DOMÍNIO DE FONTE (a
        // chamada em PreviewReady escala o dt pelo speed do clipe).
        m_pipeline->prefetchFrame(vpath, srcT, decW,
                                  (clip ? std::fabs(clipSpeedAt(*clip, m_playhead - clip->pos))
                                       : 1.0)
                                      / projFps(m_project));
    }

    // ── Camada inferior no boundary do corte ──────────────────────────
    // O topo tem prefetch + handoff; a camada NÃO — pagava seek+GOP ~500ms
    // depois de CADA corte (medido: lay p95=63ms, max=517ms; 0 frames de
    // camada chegando no tick do corte). Prepara o slot quente do caminho
    // da camada no mesmo boundary pelo canal de warm (thread própria, serial
    // com o frame0), com papel WarmLayer: o worker de camadas adota no corte
    // (takeWarm) e o topo não pode roubar esse slot (e vice-versa).
    QVector<FramePipeline::WarmTarget> wants;
    for (const Track& tr : m_project->videoTracks) {
        if (!tr.visible) continue;
        // Espelho de requestLowerLayers em nextT: melhor clipe por faixa
        // (maior pos), excluindo o topo (nextClip) — o resto é camada.
        const Clip* lc = nullptr;
        for (const Clip& cl : tr.clips) {
            if (cl.isText) continue;
            if (nextT >= cl.pos && nextT < cl.pos + cl.dur)
                if (!lc || cl.pos > lc->pos) lc = &cl;
        }
        if (!lc || lc->id == nextClip->id) continue;
        const MediaItem* lm = m_project->findMedia(lc->mediaIdAt(nextT - lc->pos));
        if (!lm || !lm->hasVideo || lm->isSolid || lm->isMesh) continue;
        const QString lpath = resolvePreviewVideo(lm->filePath);
        if (lpath.isEmpty() || lpath == vpath) continue; // topo já cobre este caminho
        // srcT da camada no boundary: MESMO cálculo do requestLowerLayers
        // (clipSrcTime sem quantização LAINKA — a cache da camada compara com
        // tolerância de 3 frames; o warm só precisa posicionar p/ o GOP).
        const double layerSrcT = clipSrcTime(*lc, nextT - lc->pos);
        // Guard POR ALVO (path+t): em arquivo único todos os cortes têm o
        // mesmo path — um hasWarm(path) skipava todos os cortes após o1º.
        // O slot é preenchido na ENTRADA do warm (borrowWarm), então o guard
        // cobre também o warm em voo — warmInFlight é dispensável aqui.
        if (m_decPool->hasWarm(lpath, layerSrcT, SourcePool::WarmLayer)) continue;
        bool dupL = false;
        for (const auto& w : wants)
            if (w.path == lpath) { dupL = true; break; }
        if (dupL) continue;
        if (playDbg())
            qDebug().noquote()
                << QStringLiteral("[warm-push] camada t=%1 nextT=%2 %3")
                       .arg(layerSrcT, 0, 'f', 3)
                       .arg(nextT, 0, 'f', 3)
                       .arg(lpath.section(QLatin1Char('/'), -1));
        wants.push_back({lpath, layerSrcT, decW, SourcePool::WarmLayer});
    }
    // ── Warm-ahead (L4): 2º/3º clipe à frente, só abre+posiciona ─────
    // A UI resolve QUAIS clipes/paths (é política de modelo, L6); o
    // FramePipeline cuida da fila, da serialização e do estado in-flight.
    const Clip* ahead = nextClip;
    for (int i = 0; i < 2 && ahead; ++i) {
        ahead = clipAfter(m_project, ahead);
        if (!ahead) break;
        const MediaItem* am = m_project->findMedia(ahead->mediaId);
        if (!am || !am->hasVideo) continue;
        const QString apath = resolvePreviewVideo(am->filePath);
        if (apath.isEmpty() || apath == vpath) continue; // mesmo arquivo já coberto
        if (m_decPool->contains(apath) || m_pipeline->warmInFlight(apath)) continue;
        bool dup = false;
        for (const auto& w : wants)
            if (w.path == apath) { dup = true; break; }
        if (!dup) {
            if (playDbg())
                qDebug().noquote()
                    << QStringLiteral("[warm-push] ahead t=%1 %2")
                           .arg(ahead->in, 0, 'f', 3)
                           .arg(apath.section(QLatin1Char('/'), -1));
            wants.push_back({apath, ahead->in, decW});
        }
    }
    if (m_pipeline) m_pipeline->setWarmQueue(wants);
}

// Um alvo da fila de warm terminou. A fila e o despacho do próximo vivem no
// FramePipeline; aqui só se reagenda o idle-warm se a agulha estiver parada.
void PreviewWidget::onBgWarmDone(const QString& path) {
    Q_UNUSED(path); // a fila e o próximo despacho agora vivem no FramePipeline
}

// Agenda (debounce) o aquecimento do clipe sob a agulha. Só fora da reprodução:
// durante o play o prefetch e o warm-ahead já mantêm o pool quente. O timer de
// play ativo é a fonte da verdade do transporte (m_playing pode estar defasado).
void PreviewWidget::scheduleIdleWarm() {
    if (!m_idleWarmTimer) return;
    if (m_timer && m_timer->isActive()) return;
    m_idleWarmTimer->start();
}

// Aquece o clipe sob a agulha parada: abre+posiciona o decoder (vídeo) e
// começa a conformar a janela de áudio. Assim o próximo play não paga o open()
// frio (~500-800ms) nem o "começa mudo" do conform. Best-effort: se o decoder
// já está no pool (o FrameWorker decodificou o quadro da agulha), nada a fazer.
void PreviewWidget::warmPlayhead() {
    if (!m_project) return;
    if (m_timer && m_timer->isActive()) return;
    // Sink já criado no startup; revalida caso a saída padrão tenha mudado.
    prewarmAudioSink();
    const Clip* clip = clipAt(m_playhead);
    if (!clip) return;
    const MediaItem* media = m_project->findMedia(clip->mediaId);
    if (!media) return;

    const int widgetW = m_videoRect.width() > 0 ? m_videoRect.width() : 960;
    const int decW = qMax(160, qMax(m_previewQuality, widgetW));

    // Vídeo: aquece na thread de prefetch (ociosa fora do play). O pipeline
    // ignora o pedido se já houver um warm em andamento — o quadro chega de
    // qualquer forma pelo FrameWorker.
    if (media->hasVideo && m_pipeline && m_decPool
        && !media->filePath.isEmpty()) {
        const QString vpath = resolvePreviewVideo(media->filePath);
        if (!vpath.isEmpty() && !m_decPool->contains(vpath)) {
            // Mesmo tempo-fonte que o quadro da agulha (respeita in/speed).
            const double srcT = clipSrcTime(*clip, m_playhead - clip->pos);
            m_pipeline->warmNow(vpath, srcT, decW);
        }
    }

    // Áudio: pede (async) a janela de conform do trecho sob a agulha. No play,
    // updateSources() pede a MESMA janela — já preenchida, o sink parte com o
    // conteúdo certo em vez de silêncio.
    const QVector<AudioMixer::SourceInfo>& sources = mixSourcesCached(m_project, m_playhead);
    if (!sources.isEmpty()) {
        AudioConformCache& conform = AudioConformCache::instance();
        for (const AudioMixer::SourceInfo& w : sources) {
            if (w.path.isEmpty()) continue;
            // Só até o fim do clipe (um SFX de 0,2 s não pede 6 s de decode).
            const double remainingOut =
                qMax(0.0, w.clipPos + w.clipDur - m_playhead);
            const double reqLen =
                qMin(6.0, remainingOut * qMax(0.01, w.speed) + 0.1);
            if (reqLen <= 0.0) continue;
            const AudioConformCache::Ref c = conform.get(w.path, w.audioStream);
            conform.request(c, w.mediaPos, reqLen, m_playhead);
        }
    }
}

