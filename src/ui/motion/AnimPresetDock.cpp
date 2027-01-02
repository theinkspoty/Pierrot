// Pierrot — editor de vídeo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/motion/AnimPresetDock.h"
#include "ui/core/Theme.h"
#include "ui/timeline/TimelineWidget.h"
#include "colombina/models/Project.h"
#include "colombina/render/Transition.h"
#include "colombina/render/TransitionBlur.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QListWidget>
#include <QScrollArea>
#include <QFont>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QMouseEvent>
#include <QLinearGradient>
#include <QColor>
#include <QImage>
#include <QPolygonF>
#include <QTimer>
#include <QEvent>
#include <cmath>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QEnterEvent>
#endif
#include <algorithm>
#include <limits>

namespace {

// Helper: grava keyframes ABSOLUTOS (segundos) numa prop, substituindo os
// existentes; base = valor do primeiro key efetivo.
struct K { double t; double v; int i; };

void setKf(QVector<Keyframe>& kf, double& base, const QVector<K>& keys) {
    kf.clear();
    for (const K& k : keys) {
        // Mesmo instante: substitui a key INTEIRA. O upsertKeyframe global só
        // troca o valor e preserva a interpolação do primeiro — os presets de
        // laço semeiam t=0 com Linear e o key real (Sm/Bo/Bk) do1º ciclo era
        // descartado (Wiggle começava retinho, Flicker em vez de corte seco
        // fazia fade, Respiração perdia o quique inicial).
        for (int i = kf.size() - 1; i >= 0; --i)
            if (qAbs(kf[i].time - k.t) < 1e-9) kf.removeAt(i);
        upsertKeyframe(kf, k.t, k.v, k.i);
    }
    if (!kf.isEmpty()) base = kf.first().value;
}

// Clipes curtos passam pelo mesmo deslocamento em menos tempo — o movimento
// some antes de "ler". Abaixo de ~1 s, amplia os offsets espaciais (até 1,6×)
// sem mexer nos tempos das keyframes, que já escalam com a duração do clipe.
double distanceBoost(double dur) {
    return 1.0 + 0.6 * qBound(0.0, 1.0 - dur, 1.0);
}

// Afasta os valores do centro neutro (0 nos offsets/rotação; 1 na escala).
// `maxDev` evita exagerar movimentos que já são grandes de propósito (giro de
// 360°, flip em scaleX −1, zoom de entrada a partir de 0): só a amplitude
// pequena ganha reforço.
void amplifyKeys(QVector<Keyframe>& keys, double center, double factor,
                 double maxDev) {
    for (Keyframe& k : keys) {
        const double dev = k.value - center;
        if (qAbs(dev) <= maxDev) k.value = center + dev * factor;
    }
}

// Tamanho aparente do clipe (zoom reduzido + escala X/Y) para calibrar os
// deslocamentos das entradas reduzidas. A escala dos keyframes usa só c.scale,
// para não multiplicar duas vezes a escala X/Y que o clipe já tinha.
double pipScale(const Clip& c) { return qMax(0.01, c.scale); }
double pipSize(const Clip& c) {
    return pipScale(c) * qMax(0.01, qMax(qAbs(c.scaleX), qAbs(c.scaleY)));
}

using PresetFn = void (*)(Clip&, double W, double H);

// S ≈ 1 (0.95) — atalho de leitura dos easings.
constexpr int Sm = KfSmooth, El = KfElastic, Bo = KfBounce, Bk = KfBack;

// ─── ENTRADAS ─────────────────────────────────────────────────────────────
void pPop(Clip& c, double, double H) {
    const double d = qBound(0.6, c.dur, 2.5);
    setKf(c.kfOpacity, c.opacity, {{0, 0, Sm}, {qMin(0.12, d * 0.1), 1, KfLinear}});
    setKf(c.kfScale, c.scale, {{0, 0, El}, {d * 0.35, 1, KfLinear}});
    setKf(c.kfTy, c.ty, {{0, -0.16 * H, El}, {d * 0.35, 0, KfLinear}});
}

void pSlideEsq(Clip& c, double W, double) {
    const double d = qBound(0.6, c.dur, 2.5);
    setKf(c.kfOpacity, c.opacity, {{0, 0, Sm}, {qMin(0.12, d * 0.1), 1, KfLinear}});
    setKf(c.kfTx, c.tx, {{0, -0.40 * W, Bk}, {d * 0.32, 0, KfLinear}});
}

void pSlideDir(Clip& c, double W, double) {
    const double d = qBound(0.6, c.dur, 2.5);
    setKf(c.kfOpacity, c.opacity, {{0, 0, Sm}, {qMin(0.12, d * 0.1), 1, KfLinear}});
    setKf(c.kfTx, c.tx, {{0, 0.40 * W, Bk}, {d * 0.32, 0, KfLinear}});
}

void pCai(Clip& c, double, double H) {
    const double d = qBound(0.6, c.dur, 2.5);
    setKf(c.kfOpacity, c.opacity, {{0, 0, Sm}, {qMin(0.1, d * 0.08), 1, KfLinear}});
    setKf(c.kfTy, c.ty, {{0, -0.34 * H, El}, {d * 0.32, 0, KfLinear}});
    setKf(c.kfScaleX, c.scaleX, {{d * 0.18, 1.25, Bk}, {d * 0.32, 1, KfLinear}});
    setKf(c.kfScaleY, c.scaleY, {{d * 0.18, 0.75, Bk}, {d * 0.32, 1, KfLinear}});
}

void pZoomBack(Clip& c, double, double) {
    const double d = qBound(0.6, c.dur, 2.5);
    setKf(c.kfOpacity, c.opacity, {{0, 0, Sm}, {qMin(0.15, d * 0.12), 1, KfLinear}});
    setKf(c.kfScale, c.scale, {{0, 1.7, Bk}, {d * 0.35, 1, KfLinear}});
}

void pFadeUp(Clip& c, double, double H) {
    const double d = qBound(0.6, c.dur, 2.5);
    setKf(c.kfOpacity, c.opacity, {{0, 0, Sm}, {d * 0.22, 1, KfLinear}});
    setKf(c.kfTy, c.ty, {{0, 0.10 * H, Sm}, {d * 0.28, 0, KfLinear}});
}

// Queda com quique real (bounceOut assenta sozinho no "chão") e squash
// desenhado no instante do primeiro impacto — antecipação de peso.
void pBounceCima(Clip& c, double, double H) {
    const double d = qBound(0.7, c.dur, 2.5);
    const double tQ = d * 0.55;  // fim da sequência de quiques
    const double ti = tQ * 0.36; // 1º impacto (bounceOut chega a 1 em 1/2.75)
    setKf(c.kfOpacity, c.opacity, {{0, 0, Sm}, {qMin(0.1, d * 0.08), 1, KfLinear}});
    setKf(c.kfTy, c.ty, {{0, -0.45 * H, Bo}, {tQ, 0, KfLinear}});
    setKf(c.kfScaleX, c.scaleX, {{0, 1, KfLinear}, {ti, 1.16, Bk},
                                 {ti + d * 0.12, 0.96, Sm}, {ti + d * 0.30, 1, KfLinear}});
    setKf(c.kfScaleY, c.scaleY, {{0, 1, KfLinear}, {ti, 0.84, Bk},
                                 {ti + d * 0.12, 1.05, Sm}, {ti + d * 0.30, 1, KfLinear}});
}

// Entra deslizando de baixo — espelho vertical dos slides laterais.
void pSlideBaixo(Clip& c, double, double H) {
    const double d = qBound(0.6, c.dur, 2.5);
    setKf(c.kfOpacity, c.opacity, {{0, 0, Sm}, {qMin(0.12, d * 0.1), 1, KfLinear}});
    setKf(c.kfTy, c.ty, {{0, 0.42 * H, Bk}, {d * 0.32, 0, KfLinear}});
}

// Entra girando: quase de lado (−90°) e miúdo, assenta com back-out.
void pGiraEntra(Clip& c, double, double) {
    const double d = qBound(0.7, c.dur, 2.5);
    setKf(c.kfOpacity, c.opacity, {{0, 0, Sm}, {qMin(0.14, d * 0.12), 1, KfLinear}});
    setKf(c.kfRotation, c.rotation, {{0, -90, Bk}, {d * 0.45, 0, KfLinear}});
    setKf(c.kfScale, c.scale, {{0, 0.35, El}, {d * 0.5, 1, KfLinear}});
}

// Cortina: abre na vertical como persiana, com leve estica na horizontal.
void pCortina(Clip& c, double, double) {
    const double d = qBound(0.6, c.dur, 2.5);
    setKf(c.kfOpacity, c.opacity, {{0, 0, Sm}, {qMin(0.12, d * 0.1), 1, KfLinear}});
    setKf(c.kfScaleY, c.scaleY, {{0, 0.06, Bk}, {d * 0.4, 1, KfLinear}});
    setKf(c.kfScaleX, c.scaleX, {{0, 1.08, KfLinear}, {d * 0.4, 1, KfLinear}});
}

// Fade cinematográfico: dissolve lento (meio da janela) com recuo sutil de
// escala — para B-roll, entrevistas e transições de cena.
void pFadeCine(Clip& c, double, double) {
    const double d = qBound(0.8, c.dur, 3.0);
    setKf(c.kfOpacity, c.opacity, {{0, 0, Sm}, {d * 0.45, 1, KfLinear}});
    setKf(c.kfScale, c.scale, {{0, 1.06, Sm}, {d * 0.55, 1, KfLinear}});
}

// ─── ENTRADAS REDUZIDAS (PiP) ─────────────────────────────────────────────
// Partem do transform ATUAL e terminam em `kRedFator` × a escala atual —
// o preset sempre deixa o clipe menor que estava. Os deslocamentos
// acompanham o tamanho APARENTE final (escala atual × fator).

// Escala final das entradas reduzidas: quanto do tamanho atual o clipe
// mantém no fim do preset (0.5 = termina com metade). Único ponto de ajuste.
constexpr double kRedFator = 0.5;

void pRedPop(Clip& c, double, double H) {
    const double d = qBound(0.6, c.dur, 2.5);
    const double sc = pipScale(c) * kRedFator, sz = pipSize(c) * kRedFator,
                 y = c.ty, o = c.opacity;
    setKf(c.kfOpacity, c.opacity,
          {{0, 0, Sm}, {qMin(0.12, d * 0.1), o, KfLinear}});
    setKf(c.kfScale, c.scale, {{0, sc * 0.4, El}, {d * 0.35, sc, KfLinear}});
    setKf(c.kfTy, c.ty, {{0, y - 0.10 * H * sz, El}, {d * 0.35, y, KfLinear}});
}

void pRedEsq(Clip& c, double W, double) {
    const double d = qBound(0.6, c.dur, 2.5);
    const double sc = pipScale(c), sz = pipSize(c) * kRedFator, x = c.tx,
                 o = c.opacity;
    setKf(c.kfOpacity, c.opacity,
          {{0, 0, Sm}, {qMin(0.12, d * 0.1), o, KfLinear}});
    setKf(c.kfTx, c.tx,
          {{0, x - 0.35 * W * sz, Bk}, {d * 0.32, x, KfLinear}});
    setKf(c.kfScale, c.scale,
          {{0, sc, KfLinear}, {d * 0.32, sc * kRedFator, KfLinear}});
}

void pRedDir(Clip& c, double W, double) {
    const double d = qBound(0.6, c.dur, 2.5);
    const double sc = pipScale(c), sz = pipSize(c) * kRedFator, x = c.tx,
                 o = c.opacity;
    setKf(c.kfOpacity, c.opacity,
          {{0, 0, Sm}, {qMin(0.12, d * 0.1), o, KfLinear}});
    setKf(c.kfTx, c.tx,
          {{0, x + 0.35 * W * sz, Bk}, {d * 0.32, x, KfLinear}});
    setKf(c.kfScale, c.scale,
          {{0, sc, KfLinear}, {d * 0.32, sc * kRedFator, KfLinear}});
}

void pRedSobe(Clip& c, double, double H) {
    const double d = qBound(0.6, c.dur, 2.5);
    const double sc = pipScale(c), sz = pipSize(c) * kRedFator, y = c.ty,
                 o = c.opacity;
    setKf(c.kfOpacity, c.opacity,
          {{0, 0, Sm}, {qMin(0.12, d * 0.1), o, KfLinear}});
    setKf(c.kfTy, c.ty,
          {{0, y + 0.35 * H * sz, Bk}, {d * 0.32, y, KfLinear}});
    setKf(c.kfScale, c.scale,
          {{0, sc, KfLinear}, {d * 0.32, sc * kRedFator, KfLinear}});
}

void pRedZoom(Clip& c, double, double) {
    const double d = qBound(0.6, c.dur, 2.5);
    const double sc = pipScale(c) * kRedFator, o = c.opacity;
    setKf(c.kfOpacity, c.opacity,
          {{0, 0, Sm}, {qMin(0.12, d * 0.1), o, KfLinear}});
    setKf(c.kfScale, c.scale, {{0, sc * 0.8, Sm}, {d * 0.4, sc, KfLinear}});
}

void pRedFade(Clip& c, double, double) {
    const double d = qBound(0.8, c.dur, 3.0);
    setKf(c.kfOpacity, c.opacity, {{0, 0, Sm}, {d * 0.45, c.opacity, KfLinear}});
}

// ─── SAÍDAS ───────────────────────────────────────────────────────────────
void pSairPop(Clip& c, double, double) {
    const double t0 = qMax(0.0, c.dur - qBound(0.5, c.dur * 0.25, 1.0));
    setKf(c.kfScale, c.scale, {{0, 1, KfLinear}, {t0, 1, El}, {c.dur, 1.55, KfLinear}});
    setKf(c.kfOpacity, c.opacity, {{0, 1, KfLinear}, {t0, 1, Sm}, {c.dur, 0, KfLinear}});
}

void pSairDir(Clip& c, double W, double) {
    const double t0 = qMax(0.0, c.dur - qBound(0.5, c.dur * 0.25, 1.0));
    setKf(c.kfTx, c.tx, {{0, 0, KfLinear}, {t0, 0, Bk}, {c.dur, 0.45 * W, KfLinear}});
    setKf(c.kfOpacity, c.opacity, {{0, 1, KfLinear}, {t0, 1, Sm}, {c.dur, 0, KfLinear}});
}

void pSairSobe(Clip& c, double, double H) {
    const double t0 = qMax(0.0, c.dur - qBound(0.5, c.dur * 0.25, 1.0));
    setKf(c.kfTy, c.ty, {{0, 0, KfLinear}, {t0, 0, El}, {c.dur, -0.35 * H, KfLinear}});
    setKf(c.kfOpacity, c.opacity, {{0, 1, KfLinear}, {t0, 1, Sm}, {c.dur, 0, KfLinear}});
}

void pSairEsq(Clip& c, double W, double) {
    const double t0 = qMax(0.0, c.dur - qBound(0.5, c.dur * 0.25, 1.0));
    setKf(c.kfTx, c.tx, {{0, 0, KfLinear}, {t0, 0, Bk}, {c.dur, -0.45 * W, KfLinear}});
    setKf(c.kfOpacity, c.opacity, {{0, 1, KfLinear}, {t0, 1, Sm}, {c.dur, 0, KfLinear}});
}

void pSairBaixo(Clip& c, double, double H) {
    const double t0 = qMax(0.0, c.dur - qBound(0.5, c.dur * 0.25, 1.0));
    setKf(c.kfTy, c.ty, {{0, 0, KfLinear}, {t0, 0, Bk}, {c.dur, 0.40 * H, KfLinear}});
    setKf(c.kfOpacity, c.opacity, {{0, 1, KfLinear}, {t0, 1, Sm}, {c.dur, 0, KfLinear}});
}

// Recolhe no lugar (back-out = não passa do alvo) e ainda gira no caminho.
void pSairEncolhe(Clip& c, double, double) {
    const double t0 = qMax(0.0, c.dur - qBound(0.5, c.dur * 0.3, 1.1));
    setKf(c.kfScale, c.scale, {{0, 1, KfLinear}, {t0, 1, Bk}, {c.dur, 0.14, KfLinear}});
    setKf(c.kfRotation, c.rotation, {{0, 0, KfLinear}, {t0, 0, Sm}, {c.dur, 20, KfLinear}});
    setKf(c.kfOpacity, c.opacity, {{0, 1, KfLinear}, {t0, 1, KfLinear},
                                   {t0 + (c.dur - t0) * 0.7, 0.5, Sm},
                                   {c.dur, 0, KfLinear}});
}

// Sai girando para fora de quadro (meia volta suave + encolhimento).
void pSairGira(Clip& c, double, double) {
    const double t0 = qMax(0.0, c.dur - qBound(0.5, c.dur * 0.3, 1.1));
    setKf(c.kfRotation, c.rotation, {{0, 0, KfLinear}, {t0, 0, Sm},
                                     {c.dur, -150, KfLinear}});
    setKf(c.kfScale, c.scale, {{0, 1, KfLinear}, {t0, 1, Sm},
                               {c.dur, 0.35, KfLinear}});
    setKf(c.kfOpacity, c.opacity, {{0, 1, KfLinear}, {t0, 1, KfLinear},
                                   {c.dur, 0, KfLinear}});
}

// Dissolve lento na metade final — transição de cena dentro do próprio clipe.
void pSairFade(Clip& c, double, double) {
    const double t0 = qMax(0.0, c.dur - qBound(0.6, c.dur * 0.45, 2.0));
    setKf(c.kfOpacity, c.opacity, {{0, 1, KfLinear}, {t0, 1, Sm}, {c.dur, 0, KfLinear}});
    setKf(c.kfScale, c.scale, {{0, 1, KfLinear}, {t0, 1, Sm}, {c.dur, 1.05, KfLinear}});
}

// ─── IDLE (laço até o fim do clipe) ───────────────────────────────────────
void pRespira(Clip& c, double, double) {
    const double passo = 1.4;
    QVector<K> kf{{0, 1, KfLinear}};
    for (double t = 0; t + passo < c.dur; t += passo) {
        kf << K{t, 1, Bo} << K{t + passo * 0.45, 1.06, Sm} << K{t + passo, 1, KfLinear};
    }
    setKf(c.kfScale, c.scale, kf);
}

void pWiggle(Clip& c, double, double) {
    const double passo = 1.0;
    QVector<K> kf{{0, 0, KfLinear}};
    bool up = true;
    for (double t = 0; t + passo < c.dur; t += passo) {
        kf << K{t, up ? -3.5 : 3.5, Sm} << K{t + passo, up ? 3.5 : -3.5, KfLinear};
        up = !up;
    }
    kf << K{qMax(0.0, c.dur - 0.2), 0, Sm};
    setKf(c.kfRotation, c.rotation, kf);
}

void pFlutua(Clip& c, double, double H) {
    const double amp = 0.03 * H;
    const double passo = 2.0;
    QVector<K> kfY{{0, 0, KfLinear}}, kfX{{0, 0, KfLinear}};
    bool up = true;
    for (double t = 0; t + passo < c.dur; t += passo) {
        const double dir = up ? 1.0 : -1.0;
        kfY << K{t, dir * amp, Sm} << K{t + passo, -dir * amp, KfLinear};
        kfX << K{t, dir * amp * 0.5, Sm} << K{t + passo, -dir * amp * 0.5, KfLinear};
        up = !up;
    }
    setKf(c.kfTy, c.ty, kfY);
    setKf(c.kfTx, c.tx, kfX);
}

// Pêndulo: balanço de rotação passando por0 (quadrantes em Suave ≈ seno).
void pPendulo(Clip& c, double, double) {
    const double passo = 1.6;
    QVector<K> kf{{0, 0, KfLinear}};
    bool up = true;
    for (double t = 0; t + passo < c.dur; t += passo) {
        const double dir = up ? 1.0 : -1.0;
        kf << K{t + passo * 0.25, dir * 7, Sm}
           << K{t + passo * 0.75, -dir * 7, Sm}
           << K{t + passo, 0, KfLinear};
        up = !up;
    }
    setKf(c.kfRotation, c.rotation, kf);
}

// Órbita: círculo lento — tx/ty em quadratura (90° fora de fase).
void pOrbita(Clip& c, double, double H) {
    const double passo = 1.6;
    const double a = 0.03 * H;
    QVector<K> x{{0, a, KfLinear}}, y{{0, 0, KfLinear}};
    for (double t = 0; t + passo < c.dur; t += passo) {
        const double q = passo * 0.25;
        x << K{t + q, 0, Sm} << K{t + 2 * q, -a, Sm}
          << K{t + 3 * q, 0, Sm} << K{t + passo, a, KfLinear};
        y << K{t + q, a, Sm} << K{t + 2 * q, 0, Sm}
          << K{t + 3 * q, -a, Sm} << K{t + passo, 0, KfLinear};
    }
    setKf(c.kfTx, c.tx, x);
    setKf(c.kfTy, c.ty, y);
}

// Pulso (latida): dois batidos curtos de escala, tipo "coração".
void pPulso(Clip& c, double, double) {
    const double passo = 0.8;
    QVector<K> kf{{0, 1, KfLinear}};
    for (double t = 0; t + passo < c.dur; t += passo) {
        kf << K{t + 0.10, 1.07, Bk} << K{t + 0.28, 1.0, KfLinear}
           << K{t + 0.40, 1.045, Bk} << K{t + passo, 1, KfLinear};
    }
    setKf(c.kfScale, c.scale, kf);
}

// Deriva lenta: pan de um lado ao outro (Ken Burns) preenchendo o clipe.
void pDeriva(Clip& c, double W, double) {
    const double passo = qBound(0.8, c.dur * 0.5, 2.5);
    QVector<K> kf{{0, -0.02 * W, KfLinear}};
    bool pos = true;
    for (double t = 0; t + passo < c.dur; t += passo) {
        kf << K{t + passo, pos ? 0.02 * W : -0.02 * W, Sm};
        pos = !pos;
    }
    // Fecha voltando ao outro lado (e cobre clipe curto, onde o laço não roda).
    const double volta = -kf.last().v;
    if (c.dur - kf.last().t > 0.15) kf << K{c.dur, volta, Sm};
    setKf(c.kfTx, c.tx, kf);
}

// Tremida leve: vibração rápida de posição (câmera na mão / corte energético).
void pTremida(Clip& c, double W, double) {
    const double passo = 0.16;
    const double amp = 0.006 * W;
    QVector<K> x{{0, 0, KfLinear}}, y{{0, 0, KfLinear}};
    bool up = true;
    for (double t = 0; t + passo < c.dur; t += passo) {
        x << K{t + passo * 0.5, up ? amp : -amp, KfSmooth};
        y << K{t + passo * 0.5, up ? -amp * 0.8 : amp * 0.8, KfSmooth};
        up = !up;
    }
    x << K{c.dur, 0, KfLinear};
    y << K{c.dur, 0, KfLinear};
    setKf(c.kfTx, c.tx, x);
    setKf(c.kfTy, c.ty, y);
}

// ─── EFEITOS ──────────────────────────────────────────────────────────────
void pGiro(Clip& c, double, double) {
    const double d = qBound(0.8, c.dur, 3.0);
    // A interpolação mora no1º key do segmento (Sm = S no par isolado); a que
    // estava no último era inerte e o giro saía reto (linear cru).
    setKf(c.kfRotation, c.rotation, {{0, 0, Sm}, {d * 0.75, 360, KfLinear}});
    setKf(c.kfScale, c.scale, {{0, 0.4, El}, {d * 0.4, 1, KfLinear}});
    setKf(c.kfOpacity, c.opacity, {{0, 0, Sm}, {qMin(0.15, d * 0.1), 1, KfLinear}});
}

void pSquash(Clip& c, double, double) {
    const double passo = 1.2;
    QVector<K> sx{{0, 1, KfLinear}}, sy{{0, 1, KfLinear}};
    for (double t = 0; t + passo < c.dur; t += passo) {
        sx << K{t, 1, Bk} << K{t + passo * 0.3, 1.18, Sm} << K{t + passo * 0.65, 0.92, Sm}
           << K{t + passo, 1, KfLinear};
        sy << K{t, 1, Bk} << K{t + passo * 0.3, 0.85, Sm} << K{t + passo * 0.65, 1.08, Sm}
           << K{t + passo, 1, KfLinear};
    }
    setKf(c.kfScaleX, c.scaleX, sx);
    setKf(c.kfScaleY, c.scaleY, sy);
}

void pFlicker(Clip& c, double, double) {
    const double passo = 0.5;
    QVector<K> kf{{0, 1, KfLinear}};
    bool on = true;
    for (double t = 0; t + passo < c.dur; t += passo) {
        kf << K{t, on ? 1.0 : 0.25, KfStep};
        on = !on;
    }
    kf << K{qMax(0.0, c.dur - 0.15), 1, KfLinear};
    setKf(c.kfOpacity, c.opacity, kf);
}

// Meia volta com assentamento — reveal de verso (títulos, cartões).
void pGiro180(Clip& c, double, double) {
    const double d = qBound(0.7, c.dur, 2.5);
    setKf(c.kfRotation, c.rotation, {{0, 0, Sm}, {d * 0.6, 180, KfLinear}});
}

// Impacto: soco de escala uma única vez (hit/trailer) + tranco de rotação.
void pImpacto(Clip& c, double, double) {
    const double d = qBound(0.5, c.dur, 2.0);
    setKf(c.kfScale, c.scale, {{0, 1, Bk}, {d * 0.12, 1.16, Sm},
                               {d * 0.26, 0.97, Sm}, {d * 0.42, 1, KfLinear}});
    setKf(c.kfRotation, c.rotation, {{0, 0, Bk}, {d * 0.14, -3, Sm},
                                     {d * 0.42, 0, KfLinear}});
}

// Flip: vira como cartinha — passa por scaleX 0 (canto de vista) e volta.
void pFlip(Clip& c, double, double) {
    const double d = qBound(0.6, c.dur, 2.5);
    setKf(c.kfOpacity, c.opacity, {{0, 0, KfLinear},
                                   {qMin(0.06, d * 0.05), 1, KfLinear}});
    setKf(c.kfScaleX, c.scaleX, {{0, 1, Sm}, {d * 0.45, -1, Bk},
                                 {d * 0.9, 1, KfLinear}});
    setKf(c.kfRotation, c.rotation, {{0, -6, Sm}, {d * 0.45, 6, Sm},
                                     {d * 0.9, 0, KfLinear}});
}

// Zoom por cortes: saltos secos de escala estilo vlog/TikTok (Degrau).
void pJumpZoom(Clip& c, double, double) {
    const double passo = 0.7;
    QVector<K> kf{{0, 1.0, KfStep}};
    int n = 0;
    for (double t = 0; t + passo < c.dur; t += passo)
        kf << K{t + passo, (++n % 2) ? 1.09 : 1.0, KfStep};
    setKf(c.kfScale, c.scale, kf);
}

// Estroboscópio: corte seco de opacidade a cada ~0,16 s (acende/apaga).
void pStrobe(Clip& c, double, double) {
    const double passo = 0.16;
    QVector<K> kf{{0, 1, KfStep}};
    bool on = true;
    for (double t = 0; t + passo < c.dur; t += passo) {
        kf << K{t, on ? 1.0 : 0.0, KfStep};
        on = !on;
    }
    kf << K{qMax(0.1, c.dur - 0.08), 1, KfLinear};
    setKf(c.kfOpacity, c.opacity, kf);
}

void pSemear(Clip& c, double W, double) {
    // Stagger lateral: entra pela esquerda com overshoot e assenta.
    const double d = qBound(0.6, c.dur, 2.5);
    setKf(c.kfOpacity, c.opacity, {{0, 0, Sm}, {qMin(0.12, d * 0.1), 1, KfLinear}});
    setKf(c.kfTx, c.tx, {{0, -0.55 * W, El}, {d * 0.30, 0.03 * W, Sm},
                         {d * 0.42, -0.01 * W, Sm}, {d * 0.52, 0, KfLinear}});
    setKf(c.kfRotation, c.rotation, {{0, -12, El}, {d * 0.40, 0, KfLinear}});
}

// ─── ELÁSTICOS (novos) ────────────────────────────────────────────────────
// Trio profissional com overshoot/oscilação amortecida forte (KfElastic),
// squash & stretch antifase e follow-through de rotação.

// Entrada: cai de cima e "esmaga" no impacto com deformação elástica.
void pSlam(Clip& c, double, double H) {
    const double d = qBound(0.8, c.dur, 3.0);
    const double ti = d * 0.30; // instante do impacto
    setKf(c.kfOpacity, c.opacity, {{0, 0, KfLinear}, {qMin(0.07, d * 0.05), 1, KfLinear}});
    // queda com overshoot elástico (passa do chão e quica)
    setKf(c.kfTy, c.ty, {{0, -0.62 * H, El}, {ti, 0.03 * H, Bk},
                         {ti + d * 0.12, -0.012 * H, Sm}, {ti + d * 0.24, 0, KfLinear}});
    // squash & stretch: achata no impacto, estica na recuperação (antifase)
    setKf(c.kfScaleY, c.scaleY, {{0, 1.30, El}, {ti, 0.70, Bk},
                                 {ti + d * 0.14, 1.14, El}, {ti + d * 0.30, 1, KfLinear}});
    setKf(c.kfScaleX, c.scaleX, {{0, 0.82, El}, {ti, 1.34, Bk},
                                 {ti + d * 0.14, 0.92, El}, {ti + d * 0.30, 1, KfLinear}});
    // giro amortecido acompanhando o impacto
    setKf(c.kfRotation, c.rotation, {{0, -8, El}, {ti, 4, El},
                                     {ti + d * 0.26, 0, KfLinear}});
}

// Saída: comprime (anticipation), lança com elastic gigante e desaparece.
void pEsticaSome(Clip& c, double W, double) {
    const double t0 = qMax(0.0, c.dur - qBound(0.7, c.dur * 0.35, 1.4));
    // recuo sutil antes de disparar; o segmento de saída usa back-out
    // (interpolação do key em t0) e estica até além do alvo
    setKf(c.kfTx, c.tx, {{0, 0, KfLinear}, {t0, -0.05 * W, Bk},
                         {c.dur, 0.55 * W, KfLinear}});
    // squash antifase com overshoot elástico na fuga
    setKf(c.kfScaleX, c.scaleX, {{0, 1, KfLinear}, {t0, 0.85, KfLinear},
                                 {c.dur, 1.60, El}});
    setKf(c.kfScaleY, c.scaleY, {{0, 1, KfLinear}, {t0, 1.18, KfLinear},
                                 {c.dur, 0.55, El}});
    setKf(c.kfRotation, c.rotation, {{0, 0, KfLinear}, {t0, -5, KfLinear},
                                     {c.dur, 20, El}});
    setKf(c.kfOpacity, c.opacity, {{0, 1, KfLinear}, {t0, 1, KfLinear},
                                   {t0 + (c.dur - t0) * 0.6, 0.85, Sm},
                                   {c.dur, 0, KfLinear}});
}

// Idle: loop de mola — bob vertical + squash/twist antifase, tudo elástico.
void pMola(Clip& c, double, double H) {
    const double passo = 1.1;
    QVector<K> ty{{0, 0, El}}, sx{{0, 1, El}}, sy{{0, 1, El}},
               rot{{0, 0, El}}, sc{{0, 1, El}};
    bool up = true;
    for (double t = 0; t + passo < c.dur; t += passo) {
        const double dir = up ? 1.0 : -1.0;
        const double m = t + passo * 0.5;
        ty   << K{m, dir * 0.055 * H, El} << K{t + passo, 0, El};
        sx   << K{m, 1.0 + dir * 0.11, El} << K{t + passo, 1, El};
        sy   << K{m, 1.0 - dir * 0.09, El} << K{t + passo, 1, El};
        rot  << K{m, dir * 5, El}           << K{t + passo, 0, El};
        sc   << K{m, 1.0 + dir * 0.04, El} << K{t + passo, 1, El};
        up = !up;
    }
    setKf(c.kfTy, c.ty, ty);
    setKf(c.kfScaleX, c.scaleX, sx);
    setKf(c.kfScaleY, c.scaleY, sy);
    setKf(c.kfRotation, c.rotation, rot);
    setKf(c.kfScale, c.scale, sc);
}

// Recoil: recuo tipo arma/câmera — soco seco para trás, volta com contragolpe
// elástico e micro-ring na posição.
void pRecoil(Clip& c, double W, double) {
    const double d = qBound(0.5, c.dur, 2.0);
    const double ti = d * 0.14; // pico do recuo
    setKf(c.kfTx, c.tx, {{0, 0, KfLinear}, {ti, -0.05 * W, Bk},
                         {ti + d * 0.20, 0.012 * W, El},
                         {ti + d * 0.45, 0, KfLinear}});
    setKf(c.kfRotation, c.rotation, {{0, 0, KfLinear}, {ti, -7, Bk},
                                     {ti + d * 0.26, 1.5, El},
                                     {ti + d * 0.50, 0, KfLinear}});
    setKf(c.kfScale, c.scale, {{0, 1, KfLinear}, {ti, 1.10, Bk},
                               {ti + d * 0.24, 0.98, El},
                               {ti + d * 0.50, 1, KfLinear}});
    // squash antifase acompanhando o tranco
    setKf(c.kfScaleX, c.scaleX, {{0, 1, KfLinear}, {ti, 1.14, Bk},
                                 {ti + d * 0.24, 0.95, Sm},
                                 {ti + d * 0.50, 1, KfLinear}});
    setKf(c.kfScaleY, c.scaleY, {{0, 1, KfLinear}, {ti, 0.86, Bk},
                                 {ti + d * 0.24, 1.06, Sm},
                                 {ti + d * 0.50, 1, KfLinear}});
}

// Salto: antecipação (esmaga no chão) + voo com elástico no topo +
// aterrissagem quicando, com squash na recepção.
void pSalto(Clip& c, double, double H) {
    const double d = qBound(0.8, c.dur, 3.0);
    const double t1 = d * 0.18; // fim da antecipação
    const double t2 = d * 0.55; // topo do salto
    const double t3 = d * 0.78; // aterrissagem
    setKf(c.kfOpacity, c.opacity, {{0, 0, KfLinear},
                                   {qMin(0.08, d * 0.06), 1, KfLinear}});
    setKf(c.kfTy, c.ty, {{0, 0, KfLinear}, {t1, 0.06 * H, Sm},
                         {t2, -0.30 * H, Bo}, {t3, 0, KfLinear}});
    setKf(c.kfScaleY, c.scaleY, {{0, 1, KfLinear}, {t1, 0.80, Bk},
                                 {t1 + d * 0.10, 1.12, KfLinear},
                                 {t2, 1.0, KfLinear}, {t3, 0.86, Bo},
                                 {d, 1, KfLinear}});
    setKf(c.kfScaleX, c.scaleX, {{0, 1, KfLinear}, {t1, 1.18, Bk},
                                 {t1 + d * 0.10, 0.92, KfLinear},
                                 {t2, 1.0, KfLinear}, {t3, 1.12, Bo},
                                 {d, 1, KfLinear}});
}

// Estalo (snap): entra miúdo e elástico, com giro e squash que assentam.
void pSnap(Clip& c, double, double) {
    const double d = qBound(0.6, c.dur, 2.5);
    setKf(c.kfOpacity, c.opacity, {{0, 0, KfLinear},
                                   {qMin(0.05, d * 0.04), 1, KfLinear}});
    setKf(c.kfScale, c.scale, {{0, 0.55, El}, {d * 0.30, 1, KfLinear}});
    setKf(c.kfRotation, c.rotation, {{0, 14, El}, {d * 0.32, 0, KfLinear}});
    setKf(c.kfScaleX, c.scaleX, {{0, 1.28, El}, {d * 0.30, 1, KfLinear}});
    setKf(c.kfScaleY, c.scaleY, {{0, 0.78, El}, {d * 0.30, 1, KfLinear}});
}

// ─── CÂMERA (Ken Burns — movimento lento na duração inteira) ─────────────
// Par de keys com Suave: S macia ponta a ponta (sem tranco nas bordas).

void pPushIn(Clip& c, double, double) {
    const double d = qMax(0.3, c.dur);
    setKf(c.kfScale, c.scale, {{0, 1.0, Sm}, {d, 1.12, KfLinear}});
}

void pPullOut(Clip& c, double, double) {
    const double d = qMax(0.3, c.dur);
    setKf(c.kfScale, c.scale, {{0, 1.14, Sm}, {d, 1.0, KfLinear}});
}

void pPanDir(Clip& c, double W, double) {
    const double d = qMax(0.3, c.dur);
    setKf(c.kfTx, c.tx, {{0, -0.055 * W, Sm}, {d, 0.055 * W, KfLinear}});
}

void pPanEsq(Clip& c, double W, double) {
    const double d = qMax(0.3, c.dur);
    setKf(c.kfTx, c.tx, {{0, 0.055 * W, Sm}, {d, -0.055 * W, KfLinear}});
}

void pSobe(Clip& c, double, double H) { // subida tipo drone
    const double d = qMax(0.3, c.dur);
    setKf(c.kfTy, c.ty, {{0, 0.07 * H, Sm}, {d, -0.07 * H, KfLinear}});
}

void pDutch(Clip& c, double, double) { // giro holandês sutil + leve zoom
    const double d = qMax(0.3, c.dur);
    setKf(c.kfRotation, c.rotation, {{0, -2.5, Sm}, {d, 2.5, KfLinear}});
    setKf(c.kfScale, c.scale, {{0, 1.0, Sm}, {d, 1.07, KfLinear}});
}

// ── Presets de TEXTO (Text Animator — estilo After Effects / Motion) ──────
// Gravam o TextAnimator do clipe + keyframes em kfTextOffset; o render
// (TextRender.h) varre a janela por glifo / palavra / linha e aplica a
// propriedade em cada unidade. Surtam efeito SOMENTE em clipes de texto —
// num clipe de vídeo o animador é ignorado (o transform continua valendo).

// Máquina de escrever: opacidade caractere a caractere.
void pTxtDigita(Clip& c, double, double) {
    const double d = qBound(0.5, c.dur * 0.75, 3.0);
    c.textAnim = TextAnimator();
    c.textAnim.on = true;
    c.textAnim.property = TextAnimOpacity;
    c.textAnim.basedOn = TextAnimChars;
    c.textAnim.amount = 1.0;
    setKf(c.kfTextOffset, c.textAnim.offset,
          {{0, 0, KfLinear}, {d, 1, KfLinear}});
}

// Cascata: cada palavra desce pro lugar, uma após a outra.
void pTxtCascata(Clip& c, double, double) {
    const double d = qBound(0.6, c.dur * 0.8, 3.0);
    c.textAnim = TextAnimator();
    c.textAnim.on = true;
    c.textAnim.property = TextAnimPositionY;
    c.textAnim.basedOn = TextAnimWords;
    c.textAnim.amount = 0.06; // fração da altura do quadro
    setKf(c.kfTextOffset, c.textAnim.offset,
          {{0, 0, KfLinear}, {d, 1, KfSmooth}});
}

// Fly In de baixo: caractere a caractere, com mais distância e assentando.
void pTxtFlyIn(Clip& c, double, double) {
    const double d = qBound(0.5, c.dur * 0.6, 2.5);
    c.textAnim = TextAnimator();
    c.textAnim.on = true;
    c.textAnim.property = TextAnimPositionY;
    c.textAnim.basedOn = TextAnimChars;
    c.textAnim.amount = 0.12;
    setKf(c.kfTextOffset, c.textAnim.offset,
          {{0, 0, KfLinear}, {d, 1, KfElastic}});
}

// Pop palavra a palavra: cada palavra cresce de 0 com estouro.
void pTxtPop(Clip& c, double, double) {
    const double d = qBound(0.5, c.dur * 0.7, 2.5);
    c.textAnim = TextAnimator();
    c.textAnim.on = true;
    c.textAnim.property = TextAnimScale;
    c.textAnim.basedOn = TextAnimWords;
    c.textAnim.amount = 1.0; // escala varre de 0 a 1
    setKf(c.kfTextOffset, c.textAnim.offset,
          {{0, 0, KfLinear}, {d, 1, KfBack}});
}

// Tracking In: as letras nacem espaçadas e fecham.
void pTxtTracking(Clip& c, double, double) {
    const double d = qBound(0.5, c.dur * 0.8, 3.0);
    c.textAnim = TextAnimator();
    c.textAnim.on = true;
    c.textAnim.property = TextAnimTracking;
    c.textAnim.basedOn = TextAnimChars;
    c.textAnim.amount = 0.6; // fração da altura de linha
    setKf(c.kfTextOffset, c.textAnim.offset,
          {{0, 0, KfLinear}, {d, 1, KfSmooth}});
}

// Revela linha a linha (bloco de texto).
void pTxtLinhas(Clip& c, double, double) {
    const double d = qBound(0.5, c.dur * 0.8, 3.0);
    c.textAnim = TextAnimator();
    c.textAnim.on = true;
    c.textAnim.property = TextAnimOpacity;
    c.textAnim.basedOn = TextAnimLines;
    c.textAnim.amount = 1.0;
    setKf(c.kfTextOffset, c.textAnim.offset,
          {{0, 0, KfLinear}, {d, 1, KfLinear}});
}

// Palavras aleatórias: entra numa ordem embaralhada.
void pTxtAleatorio(Clip& c, double, double) {
    const double d = qBound(0.5, c.dur * 0.75, 3.0);
    c.textAnim = TextAnimator();
    c.textAnim.on = true;
    c.textAnim.property = TextAnimOpacity;
    c.textAnim.basedOn = TextAnimWords;
    c.textAnim.randomize = true;
    c.textAnim.amount = 1.0;
    setKf(c.kfTextOffset, c.textAnim.offset,
          {{0, 0, KfLinear}, {d, 1, KfLinear}});
}

// Saída: apaga caractere a caractere (offset 1 → 0).
void pTxtSai(Clip& c, double, double) {
    const double d = qBound(0.4, c.dur * 0.6, 2.0);
    c.textAnim = TextAnimator();
    c.textAnim.on = true;
    c.textAnim.property = TextAnimOpacity;
    c.textAnim.basedOn = TextAnimChars;
    c.textAnim.amount = 1.0;
    setKf(c.kfTextOffset, c.textAnim.offset,
          {{0, 1, KfLinear}, {d, 0, KfLinear}});
}

struct Preset {
    const char* name;
    PresetFn fn;
};

const Preset kTexto[] = {
    {"Máquina de Escrever", pTxtDigita},
    {"Cascata", pTxtCascata},
    {"Fly In", pTxtFlyIn},
    {"Pop por Palavra", pTxtPop},
    {"Tracking In", pTxtTracking},
    {"Revelar por Linha", pTxtLinhas},
    {"Palavras Aleatórias", pTxtAleatorio},
    {"Saída: Apagar", pTxtSai},
};

const Preset kEntradas[] = {
    {"Pop Elástico", pPop},
    {"Slide Esquerda", pSlideEsq},
    {"Slide Direita", pSlideDir},
    {"Cai de Cima", pCai},
    {"Slide Baixo", pSlideBaixo},
    {"Bounce de Cima", pBounceCima},
    {"Girar Entrando", pGiraEntra},
    {"Cortina Vertical", pCortina},
    {"Zoom Back", pZoomBack},
    {"Fade Up", pFadeUp},
    {"Fade Cinemático", pFadeCine},
    {"Semeia (AE)", pSemear},
};

const Preset kEntradasReduzidas[] = {
    {"Pop Reduzido", pRedPop},
    {"Deslizar Esquerda", pRedEsq},
    {"Deslizar Direita", pRedDir},
    {"Subir Suave", pRedSobe},
    {"Zoom Suave", pRedZoom},
    {"Fade Reduzido", pRedFade},
};

const Preset kSaidas[] = {
    {"Sair Pop", pSairPop},
    {"Sair p/ Direita", pSairDir},
    {"Sair p/ Esquerda", pSairEsq},
    {"Sair Subindo", pSairSobe},
    {"Sair Descendo", pSairBaixo},
    {"Sair Encolhendo", pSairEncolhe},
    {"Sair Girando", pSairGira},
    {"Saída em Fade", pSairFade},
};

const Preset kCamera[] = {
    {"Push In", pPushIn},
    {"Pull Out", pPullOut},
    {"Pan Direita", pPanDir},
    {"Pan Esquerda", pPanEsq},
    {"Subida Suave", pSobe},
    {"Dr. Holandês", pDutch},
};

const Preset kIdle[] = {
    {"Respiração", pRespira},
    {"Wiggle", pWiggle},
    {"Flutuação", pFlutua},
    {"Pêndulo", pPendulo},
    {"Órbita", pOrbita},
    {"Pulso (latida)", pPulso},
    {"Deriva Lenta", pDeriva},
    {"Tremida Leve", pTremida},
};

const Preset kEfeitos[] = {
    {"Giro 360", pGiro},
    {"Giro 180", pGiro180},
    {"Impacto", pImpacto},
    {"Flip Horizontal", pFlip},
    {"Squash & Stretch", pSquash},
    {"Zoom por Cortes", pJumpZoom},
    {"Flicker", pFlicker},
    {"Stroboscópio", pStrobe},
};

const Preset kElasticos[] = {
    {"Slam Elástico", pSlam},
    {"Salto Elástico", pSalto},
    {"Recoil", pRecoil},
    {"Estalo", pSnap},
    {"Estica e Some", pEsticaSome},
    {"Mola (laço)", pMola},
};

// ── Transições (grupo separado: seta o TransitionSpec, não keyframes) ───
// Os movimentos entram antes dos wipes legados; o card usa o MESMO avaliador
// (`transition::evaluate`) do preview/export, então a miniatura não mente.
struct TransDef { const char* name; const char* type; int direction; };
const TransDef kTransicoes[] = {
    {"Dissolve",     "dissolve", 0},
    {"Zoom",         "zoom",     0},
    {"Slide ←",      "slide",    0},
    {"Slide →",      "slide",    1},
    {"Slide ↑",      "slide",    2},
    {"Slide ↓",      "slide",    3},
    {"Giro",         "spin",     0},
    {"Desfoque",     "blur",     0},
    {"Wipe Esquerda","wipeleft", 0},
    {"Wipe Direita", "wiperight",0},
    {"Wipe Cima",    "wipeup",   0},
    {"Wipe Baixo",   "wipedown", 0},
    {"Canto TL",     "wipetl",   0},
    {"Canto TR",     "wipetr",   0},
    {"Canto BR",     "wipebr",   0},
    {"Canto BL",     "wipebl",   0},
};

// ── Card de transição: miniatura animada de dois quadros ────────────────
// Os dois padrões (A frio com grade/círculo, B quente com triângulo/faixas)
// tornam zoom/slide/giro/desfoque legíveis. O estado vem do MESMO avaliador
// usado pelo preview e pelo export — a miniatura não pode mentir.
QImage makeTransitionThumb(const QSize& size, bool warm) {
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);

    QLinearGradient g(0, 0, size.width(), size.height());
    if (warm) {
        g.setColorAt(0.0, QColor("#e07c28"));
        g.setColorAt(1.0, QColor("#66250b"));
    } else {
        g.setColorAt(0.0, QColor("#1f4e7a"));
        g.setColorAt(1.0, QColor("#0b1829"));
    }
    p.fillRect(QRect(QPoint(0, 0), size), g);

    // Brilho sutil de canto para dar profundidade de quadro de vídeo
    QRadialGradient glow(QPointF(size.width() * 0.25, size.height() * 0.2),
                         size.width() * 0.8);
    glow.setColorAt(0.0, QColor(255, 255, 255, warm ? 42 : 30));
    glow.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.fillRect(QRect(QPoint(0, 0), size), glow);

    if (warm) {
        // Faixas diagonais suaves + silhueta limpa (Clipe B)
        p.setPen(QPen(QColor(255, 255, 255, 24), 1.5));
        for (int x = -size.height(); x < size.width(); x += 12)
            p.drawLine(x, size.height(), x + size.height(), 0);
        QPolygonF tri;
        tri << QPointF(size.width() * 0.50, size.height() * 0.22)
            << QPointF(size.width() * 0.78, size.height() * 0.78)
            << QPointF(size.width() * 0.22, size.height() * 0.78);
        p.setPen(QPen(QColor(255, 250, 240, 220), 1.2));
        p.setBrush(QColor(255, 240, 220, 175));
        p.drawPolygon(tri);
    } else {
        // Grade sutil + esferas limpas (Clipe A)
        p.setPen(QPen(QColor(255, 255, 255, 18), 1));
        for (int x = 12; x < size.width(); x += 12)
            p.drawLine(x, 0, x, size.height());
        for (int y = 12; y < size.height(); y += 12)
            p.drawLine(0, y, size.width(), y);
        p.setPen(QPen(QColor(180, 225, 255, 180), 1.2));
        p.setBrush(QColor(110, 185, 255, 165));
        p.drawEllipse(QPointF(size.width() * 0.36, size.height() * 0.44),
                      size.width() * 0.16, size.width() * 0.16);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 105));
        p.drawEllipse(QPointF(size.width() * 0.70, size.height() * 0.62),
                      size.width() * 0.08, size.width() * 0.08);
    }

    // Badge discreto "A" ou "B" no canto superior esquerdo
    const QRectF badge(4, 4, 14, 13);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 120));
    p.drawRoundedRect(badge, 3, 3);
    p.setPen(QColor(255, 255, 255, 220));
    QFont bf(QStringLiteral("Sans"), 7, QFont::Bold);
    p.setFont(bf);
    p.drawText(badge, Qt::AlignCenter, warm ? QStringLiteral("B") : QStringLiteral("A"));

    p.end();
    return img;
}

void drawTransitionFrame(QPainter& p, const QImage& img, const QRectF& frame,
                         double scale, double rot, double dx, double dy,
                         double alpha) {
    if (img.isNull() || alpha <= 0.001) return;
    p.save();
    p.setOpacity(std::clamp(alpha, 0.0, 1.0));
    // Offsets normalizados (1.0 = quadro inteiro), iguais ao preview/export.
    p.translate(frame.center() + QPointF(dx * frame.width(), dy * frame.height()));
    p.rotate(rot);
    p.scale(scale, scale);
    p.translate(-frame.width() / 2.0, -frame.height() / 2.0);
    p.drawImage(QRectF(0, 0, frame.width(), frame.height()), img);
    p.restore();
}

class TransitionCard : public QWidget {
public:
    TransitionCard(const QString& type, const QString& name, int direction,
                   AnimPresetDock* dock, QWidget* parent = nullptr)
        : QWidget(parent), m_type(type), m_name(name),
          m_direction(direction), m_dock(dock) {
        setObjectName(QStringLiteral("transBtn_") + name);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        setToolTip(name);
        setMinimumSize(sizeHint());
        m_t = restProgress();
        if (QTimer* t = dock->thumbTimer())
            connect(t, &QTimer::timeout, this, [this]() { tick(); });
    }

    QString transitionType() const { return m_type; }
    QString displayName() const { return m_name; }

    QSize sizeHint() const override { return {140, 108}; }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setPen(QPen(m_hover ? themeColors().accent : themeColors().inputBorder,
                      m_hover ? 1.4 : 1.0));
        p.setBrush(m_hover ? themeColors().ctrlHover : themeColors().expressCardBg);
        p.drawRoundedRect(r, 6, 6);

        const QRectF th = r.adjusted(4, 4, -4, -20);
        QPainterPath clipPath;
        clipPath.addRoundedRect(th, 4, 4);
        p.save();
        p.setClipPath(clipPath);
        p.fillRect(th, themeColors().monitorBg);

        const double k = qMin(th.width() / 1920.0, th.height() / 1080.0);
        const QPointF ctr = th.center();
        QRectF frame(-960 * k, -540 * k, 1920 * k, 1080 * k);
        frame.moveCenter(ctr);

        // Gera os padrões no tamanho do quadro (cache; só refaz no resize).
        const QSize isz(qMax(1, qRound(frame.width())),
                        qMax(1, qRound(frame.height())));
        if (m_imgA.size() != isz) {
            m_imgA = makeTransitionThumb(isz, false);
            m_imgB = makeTransitionThumb(isz, true);
            m_imgABlur = m_imgA;
            transition::boxBlur(
                m_imgABlur,
                qMax(1, qRound(transition::blurFraction(0.5) * isz.width())));
        }

        const TransitionSpec spec = transition::defaultSpec(m_type, m_direction);
        const transition::State st =
            transition::evaluate(spec, qBound(0.0, m_t, 1.0));

        const QImage& imgA = st.blurBack > 0.0 ? m_imgABlur : m_imgA;
        drawTransitionFrame(p, imgA, frame, st.sBack, st.rotBack,
                            st.dxBack, st.dyBack, st.aBack);
        drawTransitionFrame(p, m_imgB, frame, st.sFront, st.rotFront,
                            st.dxFront, st.dyFront, st.aFront);

        // Moldura sutil do quadro
        p.setPen(QPen(QColor(255, 255, 255, 30), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(frame);

        // Mini pill de play no canto inferior direito (não tapa o efeito)
        if (!m_running) {
            const QRectF pill(th.right() - 18, th.bottom() - 15, 14, 11);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 145));
            p.drawRoundedRect(pill, 3, 3);
            const QPointF pc = pill.center();
            QPolygonF tri;
            tri << QPointF(pc.x() - 2.2, pc.y() - 3.0)
                << QPointF(pc.x() + 3.2, pc.y())
                << QPointF(pc.x() - 2.2, pc.y() + 3.0);
            p.setBrush(QColor(255, 255, 255, 200));
            p.drawPolygon(tri);
        } else {
            // Barra de progresso discreta durante o hover
            const double prog = qBound(0.0, m_t, 1.0);
            p.setPen(Qt::NoPen);
            p.setBrush(themeColors().accent);
            p.drawRect(QRectF(th.left(), th.bottom() - 2.0, th.width() * prog, 2.0));
        }
        p.restore();

        // Borda interna sutil do thumb
        p.setPen(QPen(QColor(0, 0, 0, 90), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(th, 4, 4);

        // Rótulo
        p.setPen(m_hover ? themeColors().text : themeColors().expressDescText);
        QFont f = font();
        f.setPointSizeF(7.8);
        f.setBold(true);
        p.setFont(f);
        const QRectF labelR = r.adjusted(5, th.height() + 6, -5, -3);
        p.drawText(labelR, Qt::AlignCenter | Qt::TextSingleLine,
                   p.fontMetrics().elidedText(m_name, Qt::ElideRight,
                                              int(labelR.width())));
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    void enterEvent(QEnterEvent*) override {
        m_hover = true;
        m_t = 0.0;
        m_running = true;
        update();
    }
#else
    void enterEvent(QEvent*) override {
        m_hover = true;
        m_t = 0.0;
        m_running = true;
        update();
    }
#endif
    void leaveEvent(QEvent*) override {
        m_hover = false;
        m_running = false;
        m_t = restProgress();
        update();
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton && m_dock) {
            e->accept();
            m_dock->applyTransition(m_type, m_direction);
        }
    }

private:
    // Progresso do quadro estático: metade da transição, para o card mostrar
    // o efeito (e não só o quadro A) sem precisar de hover.
    static double restProgress() { return 0.55; }

    void tick() {
        if (!m_running || !isVisible()) return;
        m_t += 0.035; // ~35 ms por passo a 33 ms de timer → ~1.1 s por loop
        if (m_t > 1.15) m_t = 0.0; // pausa breve no fim antes de reiniciar
        update();
    }

    QString m_type;
    QString m_name;
    int m_direction = 0;
    AnimPresetDock* m_dock = nullptr;
    double m_t = 0.0;
    bool m_hover = false;
    bool m_running = false;
    // Padrões dos dois quadros + versão desfocada do A (saída), gerados no
    // tamanho da miniatura e reaproveitados entre frames.
    QImage m_imgA;
    QImage m_imgB;
    QImage m_imgABlur;
};

// Página de Transições — mesmo formato das demais (grade de3, sem caixa).
QWidget* makeTransitionPage(AnimPresetDock* dock) {
    auto* page = new QWidget(dock);
    auto* grid = new QGridLayout(page);
    grid->setContentsMargins(8, 8, 8, 8);
    grid->setSpacing(6);
    const int n = int(sizeof(kTransicoes) / sizeof(kTransicoes[0]));
    const int cols = 3;
    for (int i = 0; i < n; ++i) {
        auto* card = new TransitionCard(
            QString::fromUtf8(kTransicoes[i].type),
            QString::fromUtf8(kTransicoes[i].name),
            kTransicoes[i].direction, dock, page);
        grid->addWidget(card, i / cols, i % cols);
    }
    grid->setRowStretch(n / cols + 1, 1);
    return page;
}

// ── Miniatura animada (estilo Vegas) ──────────────────────────────────────
// Simula o preset num clipe dummy (1920×1080, 2 s). Em repouso mostra um
// quadro estático representativo; ao passar o mouse por cima, o loop (~30 fps)
// roda do início — sai de novo ao retirar o mouse.
class PresetCard : public QWidget {
public:
    PresetCard(PresetFn fn, const QString& name,
               AnimPresetDock* dock, QWidget* parent = nullptr)
        : QWidget(parent), m_name(name), m_dock(dock) {
        setObjectName(QStringLiteral("presetBtn_") + name);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        setToolTip(name);
        // nunca encolhe: com 3 colunas o scroll aparece se faltar espaço
        setMinimumSize(sizeHint());
        m_clip.dur = 2.0;
        fn(m_clip, 1920.0, 1080.0);
        m_t = restT(); // quadro estático inicial (visível em todos os presets)
        if (QTimer* t = dock->thumbTimer()) {
            connect(t, &QTimer::timeout, this, [this]() { tick(); });
        }
    }

    QSize sizeHint() const override { return {140, 108}; }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setPen(QPen(m_hover ? themeColors().accent : themeColors().inputBorder,
                      m_hover ? 1.4 : 1.0));
        p.setBrush(m_hover ? themeColors().ctrlHover : themeColors().expressCardBg);
        p.drawRoundedRect(r, 6, 6);

        // ── área do thumb com cantos arredondados ──
        const QRectF th = r.adjusted(4, 4, -4, -20);
        QPainterPath clipPath;
        clipPath.addRoundedRect(th, 4, 4);
        p.save();
        p.setClipPath(clipPath);

        // Fundo com vinheta sutil de estúdio
        QRadialGradient bgGrad(th.center(), th.width() * 0.7);
        bgGrad.setColorAt(0.0, themeColors().monitorBg.lighter(120));
        bgGrad.setColorAt(1.0, themeColors().monitorBg);
        p.fillRect(th, bgGrad);

        const double k = qMin(th.width() / 1920.0, th.height() / 1080.0);
        const QPointF ctr = th.center();

        // moldura do "projeto" (referência de quadro)
        QRectF frame(-960 * k, -540 * k, 1920 * k, 1080 * k);
        frame.moveCenter(ctr);
        p.setPen(QPen(QColor(255, 255, 255, 28), 1, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(frame);

        // fantasma em repouso (evidencia deslocamento/escala/rotação)
        const QRectF corpo(-frame.width() * 0.34, -frame.height() * 0.34,
                           frame.width() * 0.68, frame.height() * 0.68);
        p.setPen(QPen(QColor(255, 255, 255, 24), 1, Qt::DotLine));
        p.drawRoundedRect(QRectF(corpo).translated(ctr), 4, 4);

        // avalia o preset simulado no instante do loop
        const double rel = m_t;
        const double tx = kfValue(m_clip.kfTx, m_clip.tx, rel);
        const double ty = kfValue(m_clip.kfTy, m_clip.ty, rel);
        const double sc = kfValue(m_clip.kfScale, m_clip.scale, rel);
        const double sx = kfValue(m_clip.kfScaleX, m_clip.scaleX, rel);
        const double sy = kfValue(m_clip.kfScaleY, m_clip.scaleY, rel);
        const double rot = kfValue(m_clip.kfRotation, m_clip.rotation, rel);
        const double op =
            std::clamp(kfValue(m_clip.kfOpacity, m_clip.opacity, rel), 0.0, 1.0);

        p.save();
        p.setOpacity(op);
        p.translate(ctr.x() + tx * k, ctr.y() + ty * k);
        p.rotate(rot);
        p.scale(sc * sx, sc * sy);
        // Arte do dono (assets/pierrot-anim-thumb.png, alias :/anim-thumb.png)
        // no lugar do bloco sólido — o mascote "veste" a animação, como o
        // fx-thumb.png faz nos efeitos. Sem arte no qrc, cai no bloco.
        static const QImage animArt = [] {
            QImage a(QStringLiteral(":/anim-thumb.png"));
            return a.isNull() ? a : a.convertToFormat(QImage::Format_ARGB32);
        }();
        if (!animArt.isNull()) {
            // Preenche o QUADRO DO PROJETO inteiro (16:9 — mesma proporção
            // da arte, sem distorção). Em `corpo` (68%) o mascote ficava
            // pequeno demais pra reconhecer. O deslocamento do preset ainda
            // aparece: a arte sai do quadro e volta (a moldura tracejada e o
            // fantasma ficam embaixo, visíveis quando ela se move).
            const QRectF dest(-frame.width() / 2.0, -frame.height() / 2.0,
                              frame.width(), frame.height());
            p.drawImage(dest, animArt);
        } else {
            p.setBrush(themeColors().accent);
            p.setPen(QPen(QColor(255, 255, 255, 170), 1.2));
            p.drawRoundedRect(corpo, 4, 4);
        }
        // (sem o ícone play nem o destaque do topo: eram marcas do bloco
        // sólido e cobriam o rosto do mascote — pedido do dono,02/01.)
        p.restore();

        // Barra de progresso discreta durante o hover
        if (m_hover) {
            const double prog = qBound(0.0, m_t / qMax(0.1, m_clip.dur), 1.0);
            p.setPen(Qt::NoPen);
            p.setBrush(themeColors().accent);
            p.drawRect(QRectF(th.left(), th.bottom() - 2.0, th.width() * prog, 2.0));
        }
        p.restore();

        // Borda interna sutil do thumb
        p.setPen(QPen(QColor(0, 0, 0, 90), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(th, 4, 4);

        // ── nome ──
        p.setPen(m_hover ? themeColors().text : themeColors().expressDescText);
        QFont f = font();
        f.setPointSizeF(7.8);
        f.setBold(true);
        p.setFont(f);
        const QRectF lr = r.adjusted(5, th.height() + 6, -5, -3);
        p.drawText(lr, Qt::AlignCenter | Qt::TextSingleLine,
                   QFontMetrics(f).elidedText(m_name, Qt::ElideRight,
                                              int(lr.width())));
    }

    void mouseReleaseEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton && m_dock) {
            e->accept();
            m_dock->applyPreset(m_name);
        }
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    void enterEvent(QEnterEvent*) override { m_hover = true; m_t = 0.0; update(); }
#else
    void enterEvent(QEvent*) override { m_hover = true; m_t = 0.0; update(); }
#endif
    void leaveEvent(QEvent*) override {
        m_hover = false;
        m_t = restT();
        update();
    }

private:
    // Quadro estático de repouso: meio da animação — visível tanto nos
    // presets de entrada (assentou) quanto de saída (antes de ir embora).
    double restT() const { return m_clip.dur * 0.5; }

    void tick() {
        if (!isVisible() || !m_hover) return; // só toca com o mouse em cima
        m_t += 1.0 / 30.0;
        // loop: animação (2 s) + pausa no estado final antes de repetir
        if (m_t > m_clip.dur + 0.9) m_t = 0.0;
        update();
    }

    QString m_name;
    AnimPresetDock* m_dock = nullptr;
    Clip m_clip;   // clipe dummy com os keyframes do preset aplicados
    double m_t = 0.0;
    bool m_hover = false;
};

// Página de uma categoria: grade de 3 colunas com os cards. Sem QGroupBox e
// sem cor fixa — o fundo e as bordas vêm do tema (sólidas), como no resto
// do app (pedido do dono, 31/12).
QWidget* makePage(const Preset* list, int n, AnimPresetDock* dock) {
    auto* page = new QWidget(dock);
    auto* grid = new QGridLayout(page);
    grid->setContentsMargins(8, 8, 8, 8);
    grid->setSpacing(6);
    const int cols = 3; // fileiras de 3, sem espremer (minimum = sizeHint)
    for (int i = 0; i < n; ++i) {
        auto* card = new PresetCard(list[i].fn,
                                    QString::fromUtf8(list[i].name), dock, page);
        grid->addWidget(card, i / cols, i % cols);
    }
    // Empurra a grade pro topo quando a categoria tem poucos cards.
    grid->setRowStretch(n / cols + 1, 1);
    return page;
}

} // namespace

AnimPresetDock::AnimPresetDock(QWidget* parent) : QWidget(parent) {
    // Timer único da miniatura animada: cards se conectam ao sinal e só
    // redesenham quando visíveis; o dock para/retoma no hide/show.
    m_timer = new QTimer(this);
    m_timer->setInterval(33);
    if (isVisible()) m_timer->start(); // senão o showEvent inicia

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->setSpacing(6);

    m_helpLabel = new QLabel(tr("Selecione clipe(s) na timeline e clique num "
                                "preset para aplicar. Passe o mouse sobre a "
                                "miniatura para ver a animação."),
                             this);
    m_helpLabel->setWordWrap(true);
    lay->addWidget(m_helpLabel);

    // ── Corpo: coluna de categorias (esquerda) + cards da ativa (direita) ─
    auto* body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);

    // Coluna esquerda: categorias. Clicar filtra a área da direita.
    // Cores só do tema — sem hex fixo por categoria.
    m_categories = new QListWidget(this);
    m_categories->setObjectName(QStringLiteral("animCategories"));
    m_categories->setFixedWidth(128);
    m_categories->setSelectionMode(QAbstractItemView::SingleSelection);
    m_categories->setFocusPolicy(Qt::NoFocus);
    m_categories->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_categories->setStyleSheet(QStringLiteral(
        "QListWidget { background:%1; border:none; border-right:1px solid %2;"
        "  font-size:11px; outline:none; }"
        "QListWidget::item { padding:7px 9px; border-radius:5px;"
        "  color:%3; }"
        "QListWidget::item:hover { background:%4; }"
        "QListWidget::item:selected { background:%5; color:%6; }")
        .arg(themeColors().expressCardBg.name(),
             themeColors().dockBorder.name(),
             themeColors().trackLabelText.name(),
             themeColors().ctrlHover.name(),
             themeColors().toolBtnChecked.name(),
             themeColors().trackLabelText.name()));
    body->addWidget(m_categories);

    // Direita: scroll com TODAS as páginas; só a ativa fica visível.
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* pagesHost = new QWidget;
    m_pagesLay = new QVBoxLayout(pagesHost);
    m_pagesLay->setContentsMargins(0, 0, 0, 0);
    m_pagesLay->setSpacing(0);
    scroll->setWidget(pagesHost);
    body->addWidget(scroll, 1);

    lay->addLayout(body, 1);

    // ── Monta as categorias (ordem da lista = ordem das páginas) ──────────
    // Todas as páginas nascem criadas: as miniaturas animadas vivem nelas —
    // recriar a cada clique reiniciaria a animação.
    m_pages = {
        // Texto primeiro: é a linha nova (Text Animator estilo AE/Motion).
        makePage(kTexto, int(sizeof(kTexto) / sizeof(kTexto[0])), this),
        makePage(kEntradas, int(sizeof(kEntradas) / sizeof(kEntradas[0])), this),
        makePage(kEntradasReduzidas,
                 int(sizeof(kEntradasReduzidas)
                     / sizeof(kEntradasReduzidas[0])), this),
        makePage(kSaidas, int(sizeof(kSaidas) / sizeof(kSaidas[0])), this),
        makePage(kCamera, int(sizeof(kCamera) / sizeof(kCamera[0])), this),
        makePage(kIdle, int(sizeof(kIdle) / sizeof(kIdle[0])), this),
        makePage(kEfeitos, int(sizeof(kEfeitos) / sizeof(kEfeitos[0])), this),
        makePage(kElasticos,
                 int(sizeof(kElasticos) / sizeof(kElasticos[0])), this),
        makeTransitionPage(this),
    };
    const QStringList titles = {
        tr("Texto (incompleto)"),   tr("Entradas"),    tr("Entrada Reduzida"),
        tr("Saídas"),               tr("Câmera (Ken Burns)"),
        tr("Idle (laço)"),          tr("Efeitos"),     tr("Elásticos"),
        tr("Transições"),
    };
    for (int i = 0; i < titles.size() && i < m_pages.size(); ++i) {
        m_categories->addItem(titles[i]);
        m_pagesLay->addWidget(m_pages[i]);
        m_pages[i]->setVisible(false);
    }
    m_pagesLay->addStretch(1);

    // Filtra ao clicar: mostra só a página da categoria escolhida.
    connect(m_categories, &QListWidget::currentRowChanged, this,
            [this](int row) {
                for (int i = 0; i < m_pages.size(); ++i)
                    m_pages[i]->setVisible(i == row);
            });
    m_categories->setCurrentRow(0); // começa em Entradas

    // Largura mínima para 3 colunas de 140 px sem espremer + barra de
    // rolagem vertical da área de scroll (≈15 px); se ficar menor, aparece
    // rolagem horizontal em vez de encolher os cards.
    setMinimumSize(480, 420);
}

AnimPresetDock::~AnimPresetDock() = default;

QTimer* AnimPresetDock::thumbTimer() const {
    return m_timer;
}

void AnimPresetDock::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    if (m_timer) m_timer->start();
}

void AnimPresetDock::hideEvent(QHideEvent* e) {
    QWidget::hideEvent(e);
    if (m_timer) m_timer->stop();
}

void AnimPresetDock::setTimeline(TimelineWidget* tl) {
    m_timeline = tl;
}

void AnimPresetDock::applyPreset(const QString& name) {
    if (!m_timeline) return;
    Project* p = m_timeline->project();
    if (!p) return;

    const QStringList ids = m_timeline->selectedIds();
    if (ids.isEmpty()) {
        m_helpLabel->setText(tr("Selecione pelo menos um clipe na timeline "
                                "antes de aplicar um preset."));
        return;
    }

    PresetFn fn = nullptr;
    auto findIn = [&](const Preset* list, int n) {
        // fromUtf8 nos DOIS lados: QString == QLatin1String lê os bytes como
        // Latin-1, e os nomes vêm do UTF-8 da fonte — "Pop Elástico" nunca
        // casava e o clique era silenciosamente ignorado.
        const QString alvo = name;
        for (int i = 0; i < n; ++i)
            if (alvo == QString::fromUtf8(list[i].name)) {
                fn = list[i].fn;
                return true;
            }
        return false;
    };
    const bool reduced =
        findIn(kEntradasReduzidas,
               int(sizeof(kEntradasReduzidas) / sizeof(kEntradasReduzidas[0])));
    if (!reduced
        && !findIn(kEntradas, int(sizeof(kEntradas) / sizeof(kEntradas[0])))
        && !findIn(kSaidas, int(sizeof(kSaidas) / sizeof(kSaidas[0])))
        && !findIn(kCamera, int(sizeof(kCamera) / sizeof(kCamera[0])))
        && !findIn(kIdle, int(sizeof(kIdle) / sizeof(kIdle[0])))
        && !findIn(kEfeitos, int(sizeof(kEfeitos) / sizeof(kEfeitos[0])))
        && !findIn(kElasticos, int(sizeof(kElasticos) / sizeof(kElasticos[0]))))
        return;

    const double W = p->width > 0 ? p->width : 1920.0;
    const double H = p->height > 0 ? p->height : 1080.0;

    emit m_timeline->editStart();
    int applied = 0;
    for (Track& tr : p->videoTracks) {
        for (Clip& c : tr.clips) {
            if (!ids.contains(c.id)) continue;
            // O preset substitui as keyframes das props que ele toca.
            fn(c, W, H);
            // As entradas reduzidas já dimensionam o movimento pelo tamanho
            // aparente do clipe; ampliar offsets ao redor de 0 deslocaria a
            // posição/escala atuais que elas justamente preservam.
            if (!reduced) {
                const double boost = distanceBoost(c.dur);
                if (boost > 1.0) {
                    const double inf = std::numeric_limits<double>::max();
                    amplifyKeys(c.kfTx, 0.0, boost, inf);
                    amplifyKeys(c.kfTy, 0.0, boost, inf);
                    amplifyKeys(c.kfRotation, 0.0, boost, 30.0);
                    amplifyKeys(c.kfScale, 1.0, boost, 0.35);
                    amplifyKeys(c.kfScaleX, 1.0, boost, 0.35);
                    amplifyKeys(c.kfScaleY, 1.0, boost, 0.35);
                }
            }
            ++applied;
        }
    }
    m_timeline->invalidateScene();
    m_timeline->update();
    emit m_timeline->modified();

    m_helpLabel->setText(tr("Preset \"%1\" aplicado em %2 clipe(s).")
                             .arg(name).arg(applied));
    emit presetsApplied(applied);
}

void AnimPresetDock::applyTransition(const QString& type, int direction) {
    if (!m_timeline) return;
    Project* p = m_timeline->project();
    if (!p) return;

    const QStringList ids = m_timeline->selectedIds();
    if (ids.isEmpty()) {
        m_helpLabel->setText(tr("Selecione pelo menos um clipe na timeline "
                                "antes de aplicar uma transição."));
        return;
    }

    emit m_timeline->editStart();
    int applied = 0;
    int noOverlap = 0;
    for (Track& tr : p->videoTracks) {
        for (Clip& c : tr.clips) {
            if (!ids.contains(c.id)) continue;
            c.transition = transition::defaultSpec(type, direction);
            ++applied;
            // Verifica se há sobreposição com o próximo clipe da faixa.
            bool hasOverlap = false;
            for (const Clip& other : tr.clips) {
                if (other.id == c.id) continue;
                if (other.pos < c.pos + c.dur && other.pos > c.pos) {
                    hasOverlap = true;
                    break;
                }
            }
            if (!hasOverlap) ++noOverlap;
        }
    }
    m_timeline->invalidateScene();
    m_timeline->update();
    emit m_timeline->modified();

    if (noOverlap > 0) {
        m_helpLabel->setText(
            tr("Transição \"%1\" aplicada em %2 clipe(s). %3 sem sobreposição "
               "— arraste um clipe para sobrepor o anterior.")
                .arg(type).arg(applied).arg(noOverlap));
    } else {
        m_helpLabel->setText(tr("Transição \"%1\" aplicada em %2 clipe(s).")
                                 .arg(type).arg(applied));
    }
    emit presetsApplied(applied);
}
