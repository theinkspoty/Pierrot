// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/audio/MixerWidget.h"
#include "ui/timeline/TimelinePaintPriv.h"
#include "ui/core/Theme.h"
#include "ui/monitor/PreviewWidget.h"
#include "colombina/models/Project.h"

#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QtMath>
#include <algorithm>
#include <cmath>

// ══════════════════════════════════════════════════════════════════════
// Cores flat estilo filmcraft / Premiere (dark)
// ══════════════════════════════════════════════════════════════════════

namespace MixerTheme {
    static const QColor bgDark{0x1a, 0x1a, 0x1a};    // fundo do painel
    static const QColor stripBg{0x24, 0x24, 0x24};    // fundo do strip (#24)
    static const QColor masterBg{0x1c, 0x1c, 0x1c};   // master (mais escuro)
    static const QColor separator{0x32, 0x32, 0x32};  // linha à direita do strip
    static const QColor btnBorder{0x4a, 0x4a, 0x4a};  // borda dos botões M/S/fx
    static const QColor textMain{0xd1, 0xd1, 0xd1};
    static const QColor textDim{0x82, 0x82, 0x82};
    static const QColor scaleText{0x9c, 0x9c, 0x9c};  // números da escala dB
    static const QColor accent{0x2f, 0x6b, 0xdf};     // destaque do cap quando tocado
    static const QColor capIdle{0xe0, 0xe0, 0xe0};    // cap do fader em repouso
    static const QColor grooveBg{0x10, 0x10, 0x10};   // canal do fader
    static const QColor grooveBorder{0x50, 0x50, 0x50};
    static const QColor capFill{0x2a, 0x2a, 0x2a};
    static const QColor vuBg{0x10, 0x10, 0x10};
    static const QColor meterGreenA{0x57, 0x9f, 0x51}; // topo (faixa verde)
    static const QColor meterGreenB{0x70, 0xdc, 0x5d}; // base
    static const QColor meterYellow{0xf0, 0xf0, 0x4f}; // > -12 dB
    static const QColor meterRed{0xe3, 0x48, 0x50};    // > -3 dB
    static const QColor danger{0xd8, 0x50, 0x3f};      // clip / record
    static const QColor muteOn{0x2d, 0x9d, 0x78};      // M verde
    static const QColor soloOn{0xf0, 0xf0, 0x4f};      // S amarelo
    static const QColor knobRing{0xb0, 0xb0, 0xb0};
    static const QColor darkSeg{0x30, 0x30, 0x30};     // clip light apagada
    static const QColor scrollHandle{0x55, 0x55, 0x55}; // alça da scrollbar do strip
}

// Lei de taper do fader (filmcraft): mais curso em torno da unidade.
// par (dB, posição 0..1).
static const double kTaperDb[]  = { -96, -60, -40, -30, -20, -12, -6, 0, 6, 12 };
static const double kTaperPos[] = { 0.0, 0.05, 0.14, 0.24, 0.38, 0.52, 0.64, 0.76, 0.88, 1.0 };
static const double kFaderMaxDb = 12.0; // topo do fader (+12 dB = vol ≈4.0 — folga p/ áudios baixos)

double dbToPos(double db) {
    if (db <= kTaperDb[0]) return 0.0;
    for (int i = 0; i < 9; ++i) {
        if (db <= kTaperDb[i + 1]) {
            const double t = (db - kTaperDb[i]) / (kTaperDb[i + 1] - kTaperDb[i]);
            return kTaperPos[i] + t * (kTaperPos[i + 1] - kTaperPos[i]);
        }
    }
    return 1.0;
}

double posToDb(double p) {
    p = std::clamp(p, 0.0, 1.0);
    for (int i = 0; i < 9; ++i) {
        if (p <= kTaperPos[i + 1]) {
            const double t = (p - kTaperPos[i]) / (kTaperPos[i + 1] - kTaperPos[i]);
            return kTaperDb[i] + t * (kTaperDb[i + 1] - kTaperDb[i]);
        }
    }
    return kTaperDb[9];
}

static QFont smallFont() {
    QFont f;
    f.setPixelSize(ThemeFont::micro);
    return f;
}

// Norma dBFS do meter: -60 dB → 0, 0 dB → 1.
static float meterNormDb(float db) {
    return std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);
}

// ══════════════════════════════════════════════════════════════════════
// Conversões dB
// ══════════════════════════════════════════════════════════════════════

double volToDb(double vol) {
    if (vol < 1e-6) return -96.0;
    return 20.0 * std::log10(vol);
}

double dbToVol(double db) {
    if (db < -90.0) return 0.0;
    return std::pow(10.0, db / 20.0);
}

// ══════════════════════════════════════════════════════════════════════
// VuMeter — barra Premiere (gradiente contínuo + peak hold + clip light)
// ══════════════════════════════════════════════════════════════════════

VuMeter::VuMeter(QWidget* parent) : QWidget(parent) {
    m_peakTimer.start();
}

void VuMeter::setLevel(float rms) {
    float clamped = std::clamp(rms, 0.0f, 1.0f);
    float db = (clamped < 1e-6f) ? -60.0f : 20.0f * std::log10(clamped);
    db = std::max(db, -60.0f);

    // Pico SEMPRE atualiza (antes do early-return): com nível estável a
    // decadência não rodava e o pico/CLIP travavam no valor antigo.
    if (db >= m_peakDb - 0.02f) {
        m_peakDb = db;
        m_peakTimer.restart();
    } else if (m_peakTimer.elapsed() > 1000) {
        // Decadência do pico: ~6 dB/s (como o filmcraft).
        m_peakDb = std::max(-60.0f, m_peakDb - 6.0f * 0.033f);
    }

    // Chip de leitura no strip (nível em dB, ou CLIP em vermelho) — só
    // emite quando o texto muda.
    const bool clipNow = m_peakDb >= -0.1f;
    const QString txt = clipNow ? QStringLiteral("CLIP")
                       : (db <= -59.5f ? QStringLiteral("-∞")
                                       : QStringLiteral("%1 dB").arg(db, 0, 'f', 1));
    if (txt != m_lastReadout) {
        m_lastReadout = txt;
        emit readoutChanged(txt, clipNow);
    }

    if (std::fabs(db - m_db) < 0.05f) { update(); return; }
    m_db = db;
    update();
}

void VuMeter::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);
    const QRect r = rect();
    const int w = r.width();

    // Cor do degradê em função da altura (verde → amarelo >-12 → vermelho >-3).
    auto ramp = [](float f1) -> QColor {
        const float dbHere = -60.0f + f1 * 60.0f;
        if (dbHere > -3.0f) return MixerTheme::meterRed;
        if (dbHere > -12.0f) return MixerTheme::meterYellow;
        const float k = std::clamp(f1 / 0.8f, 0.0f, 1.0f);
        return QColor::fromRgbF(
            MixerTheme::meterGreenA.redF()
                + (MixerTheme::meterGreenB.redF() - MixerTheme::meterGreenA.redF()) * k,
            MixerTheme::meterGreenA.greenF()
                + (MixerTheme::meterGreenB.greenF() - MixerTheme::meterGreenA.greenF()) * k,
            MixerTheme::meterGreenA.blueF()
                + (MixerTheme::meterGreenB.blueF() - MixerTheme::meterGreenA.blueF()) * k);
    };

    // Barra cheia (o chip de leitura dB/CLIP mora no strip — readoutChanged;
    // a antiga luz de clip de4px no topo foi substituída pelo chip "CLIP").
    const QRect bar = r;
    p.fillRect(bar, MixerTheme::vuBg);

    // Escala em SEGMENTOS (LED de hardware — mockup2026-12-09): blocos com
    // gap; abaixo do sinal em cor cheia, acima em tom apagado (escala
    // sempre acesa, como no resto do mixer).
    const int seg = 6, gap = 2;
    const float level = meterNormDb(m_db);
    for (int i = 0; ; ++i) {
        const int y0 = bar.bottom() - (i + 1) * seg - i * gap + 1;
        if (y0 < bar.top() - seg) break;
        const float midF =
            float(i * (seg + gap) + seg * 0.5f) / float(bar.height());
        QColor c = ramp(midF);
        if (midF > level) c.setAlpha(56);
        const int y0c = std::max(y0, int(bar.top()));
        p.fillRect(QRect(r.x(), y0c, w, (y0 + seg) - y0c), c);
    }

    // Linha de pico (hold; vermelha perto do clip).
    const float peakY = bar.bottom() - bar.height() * meterNormDb(m_peakDb);
    if (m_peakDb > -60.0f) {
        p.setPen(m_peakDb > -0.5f ? MixerTheme::danger : MixerTheme::meterYellow);
        p.drawLine(bar.left(), int(peakY), bar.right(), int(peakY));
    }
}

// ══════════════════════════════════════════════════════════════════════
// MeterScale — escala em dB (0..-54) ao lado do meter
// ══════════════════════════════════════════════════════════════════════

MeterScale::MeterScale(QWidget* parent) : QWidget(parent) {}

void MeterScale::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setFont(smallFont());
    p.setPen(MixerTheme::scaleText);

    const int H = height();
    const double top = 6.0;
    const double h = H - top;
    for (int d = 0; d >= -54; d -= 6) {
        const double yy = top + h * (-d / 60.0);
        // Tique (maior a cada 18 dB).
        const int tw = (d % 18 == 0) ? 7 : 4;
        p.drawLine(0, int(yy), tw, int(yy));
        if (d % 18 == 0) {
            p.drawText(QRectF(tw + 1, yy - 5, qMax(0, width() - tw - 1), 10),
                       Qt::AlignRight | Qt::AlignVCenter, QString::number(d));
        }
    }
    // Sem header "dB" aqui: ele encostava na luz de clip escura do meter ao
    // lado e formava um "- dB" ilegível. A unidade já aparece na escala do
    // fader (à esquerda).
}

// ══════════════════════════════════════════════════════════════════════
// PanKnob — anel com ponteiro (estilo filmcraft), ±135°, L/R
// ══════════════════════════════════════════════════════════════════════

PanKnob::PanKnob(QWidget* parent) : QWidget(parent) {
    setCursor(Qt::PointingHandCursor);
}

void PanKnob::setPan(double pan) {
    double clamped = std::clamp(pan, -1.0, 1.0);
    if (std::fabs(clamped - m_pan) < 0.005) return;
    m_pan = clamped;
    update();
}

void PanKnob::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF c(width() / 2.0, 14.0);
    const double radius = 12.0;
    const QRectF arcRect(c.x() - radius, c.y() - radius, radius * 2, radius * 2);

    // Trilha circular com gap embaixo (270° — estilo mockup/plugin).
    p.setPen(QPen(MixerTheme::darkSeg, 3.0, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(arcRect, -45 * 16, 270 * 16);

    // Arco ativo do topo até a posição do pan (+ direita, - esquerda).
    if (std::fabs(m_pan) > 0.005) {
        p.setPen(QPen(MixerTheme::accent, 3.0, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(arcRect, 90 * 16, int(-m_pan * 135.0 * 16.0));
    }

    // Ponteiro radial (pan0 = topo; +135° =4:30, casando com o arco).
    const double rad = qDegreesToRadians(90.0 - m_pan * 135.0);
    const QColor ptr = m_dragging ? MixerTheme::accent : MixerTheme::capIdle;
    p.setPen(QPen(ptr, 2.0, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(c, QPointF(c.x() + std::cos(rad) * radius * 0.8,
                          c.y() - std::sin(rad) * radius * 0.8));

    // Ponto central.
    p.setBrush(MixerTheme::capFill);
    p.setPen(Qt::NoPen);
    p.drawEllipse(c, 2.2, 2.2);

    // Rótulos L / R.
    p.setPen(MixerTheme::scaleText);
    p.setFont(smallFont());
    p.drawText(QRectF(0, 26, 16, 12), Qt::AlignCenter, QStringLiteral("L"));
    p.drawText(QRectF(width() - 16, 26, 16, 12), Qt::AlignCenter, QStringLiteral("R"));

    // Valor SEMPRE visível (mockup2026-12-09): centro = "C" neutro
    // (sem falso "0 dB" ao lado da escala); fora do centro = L15/R15 em
    // accent — mesma hierarquia do fader.
    const int pc = qRound(std::fabs(m_pan) * 100.0);
    if (pc < 2) {
        p.setPen(MixerTheme::textDim);
        p.drawText(QRectF(0, 36, width(), 8), Qt::AlignCenter, QStringLiteral("C"));
    } else {
        p.setPen(MixerTheme::accent);
        const QString t = (m_pan < 0 ? QStringLiteral("L") : QStringLiteral("R"))
                          + QString::number(pc);
        p.drawText(QRectF(0, 36, width(), 8), Qt::AlignCenter, t);
    }
}

void PanKnob::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton) {
        m_dragging = true;
        m_lastPos = e->pos();
        emit panTouchedUp();
    }
}

void PanKnob::mouseMoveEvent(QMouseEvent* e) {
    if (!m_dragging) return;
    // Incremental (dx - dy), como o filmcraft.
    const QPoint d = e->pos() - m_lastPos;
    m_lastPos = e->pos();
    // Shift = fino (5× menos sensível) — arraste diagonal.
    const double sens = (e->modifiers() & Qt::ShiftModifier) ? 0.002 : 0.01;
    const double np = std::clamp(m_pan + (d.x() - d.y()) * sens, -1.0, 1.0);
    if (np != m_pan) {
        m_pan = np;
        update();
    }
    emit panChanged(m_pan);
}

void PanKnob::mouseReleaseEvent(QMouseEvent*) {
    if (!m_dragging) return;
    m_dragging = false;
    update();
    emit panReleased();
}

void PanKnob::mouseDoubleClickEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton) {
        m_dragging = false;
        setPan(0.0);
        emit panChanged(m_pan);
    }
}

void PanKnob::wheelEvent(QWheelEvent* e) {
    const double step = (e->angleDelta().y() > 0) ? 0.05 : -0.05;
    setPan(m_pan + step);
    emit panChanged(m_pan);
}

// ══════════════════════════════════════════════════════════════════════
// FaderSlider — fader de volume estilo Premiere (escala dB + cap)
// API: 0..400 = volume x100 (topo +12 dB; compatível com o antigo QSlider).
// ══════════════════════════════════════════════════════════════════════

FaderSlider::FaderSlider(QWidget* parent) : QWidget(parent) {
    setCursor(Qt::PointingHandCursor);
}

void FaderSlider::setValue(int v) {
    const int nv = std::clamp(v, 0, 400);
    if (nv == m_value) return;
    m_value = nv;
    update();
}

// Posição do groove (constantes espelhando o filmcraft).
// labels à direita em x≈26, tiques em 28..31, groove em 33..37.
static const int kScaleRight = 26;
static const int kTick0 = 28;
static const int kTick1 = 31;
static const int kGrooveX = 33;
static const int kGrooveW = 4;
static const int kGrooveTop = 10;
static const int kGrooveBottomMargin = 10;

double FaderSlider::yPosToDb(double y) const {
    const double top = double(kGrooveTop);
    const double h = double(height()) - top - kGrooveBottomMargin;
    return posToDb((height() - y) / h);
}

double FaderSlider::dbToYPos(double db) const {
    const double top = double(kGrooveTop);
    const double h = double(height()) - top - kGrooveBottomMargin;
    return height() - kGrooveBottomMargin - dbToPos(db) * h;
}

void FaderSlider::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const int H = height();

    // Escala dB à esquerda.
    p.setFont(smallFont());
    p.drawText(QRectF(0, 0, kScaleRight, 10), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("dB"),
               nullptr);
    for (double db : { -96.0, -60.0, -40.0, -30.0, -20.0, -12.0, -6.0, 0.0, 6.0, 12.0 }) {
        const double yy = dbToYPos(db);
        p.setPen(MixerTheme::scaleText);
        const QString label = (db <= -96.0) ? QStringLiteral("-∞") : QString::number(int(db));
        p.drawText(QRectF(0, yy - 5, kScaleRight, 10), Qt::AlignRight | Qt::AlignVCenter, label);
        p.setPen(MixerTheme::scaleText);
        p.drawLine(kTick0, int(yy), kTick1, int(yy));
    }

    // Groove.
    const QRectF track(kGrooveX, kGrooveTop, kGrooveW, H - kGrooveTop - kGrooveBottomMargin);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(MixerTheme::grooveBorder);
    p.setBrush(MixerTheme::grooveBg);
    p.drawRoundedRect(track, 1.5, 1.5);

    // Cap (alça) do fader.
    const double vol = m_value / 100.0;
    const double db = volToDb(vol);
    const double cy = dbToYPos(std::clamp(db, -96.0, kFaderMaxDb));
    const bool active = m_drag || underMouse();
    const QColor col = active ? MixerTheme::accent : MixerTheme::capIdle;
    const QRectF cap(track.center().x() - 9.0, cy - 13.0, 18.0, 26.0);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(col, 2.0));
    p.setBrush(MixerTheme::capFill);
    p.drawRoundedRect(cap, 3.0, 3.0);
    p.drawLine(QPointF(cap.left() + 5.0, cy), QPointF(cap.right() - 5.0, cy));
}

void FaderSlider::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton) {
        m_drag = true;
        // Salta o cap para o cursor (como o Premiere).
        const double db = yPosToDb(e->pos().y());
        const double vol = std::clamp(dbToVol(db), 0.0, 4.0);
        const int nv = qRound(vol * 100.0);
        if (nv != m_value) {
            m_value = nv;
            update();
            emit valueChanged(m_value);
        }
        emit sliderPressed();
        e->accept();
    }
}

void FaderSlider::mouseMoveEvent(QMouseEvent* e) {
    if (!m_drag) return;
    const double db = yPosToDb(e->pos().y());
    const double vol = std::clamp(dbToVol(db), 0.0, 4.0);
    const int nv = qRound(vol * 100.0);
    if (nv != m_value) {
        m_value = nv;
        update();
        emit valueChanged(m_value);
    }
    e->accept();
}

void FaderSlider::mouseReleaseEvent(QMouseEvent* e) {
    if (!m_drag) return;
    m_drag = false;
    update();
    emit sliderReleased();
    e->accept();
}

void FaderSlider::mouseDoubleClickEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton) {
        // Duplo clique: volta para 0 dB (volume unitário).
        m_drag = false;
        setValue(100);
        emit valueChanged(100);
        emit sliderReleased();
        e->accept();
    }
}

void FaderSlider::wheelEvent(QWheelEvent* e) {
    const double db = volToDb(m_value / 100.0);
    const double step = (e->angleDelta().y() > 0) ? 1.0 : -1.0;
    const double ndb = std::clamp(db + step, -96.0, kFaderMaxDb);
    const int nv = qRound(dbToVol(ndb) * 100.0);
    if (nv != m_value) {
        m_value = nv;
        update();
        emit valueChanged(m_value);
    }
    e->accept();
}

// ══════════════════════════════════════════════════════════════════════
// MixerStrip — canal individual
// ══════════════════════════════════════════════════════════════════════

// Valor do fader em CAIXA (mockup2026-12-09): tom neutro em0dB
// (referência), accent quando alterado — hierarquia de leitura.
static QString volLabelStyle(bool altered) {
    return QStringLiteral(
               "color:%1; font-size:9px; background:%2; border:1px solid %3;"
               " border-radius:4px; padding:2px 0px;")
        .arg(altered ? MixerTheme::accent.name() : MixerTheme::textMain.name(),
             MixerTheme::grooveBg.name(), MixerTheme::separator.name());
}

// Chip de leitura do sinal (nível em dB; CLIP em vermelho).
static QString levelChipStyle(bool clip) {
    return QStringLiteral(
               "color:%1; font-size:9px; background:%2; border:1px solid %3;"
               " border-radius:3px; padding:1px 6px;")
        .arg(clip ? QStringLiteral("#ffffff") : MixerTheme::scaleText.name(),
             clip ? MixerTheme::danger.name() : MixerTheme::grooveBg.name(),
             clip ? MixerTheme::danger.name() : MixerTheme::separator.name());
}

MixerStrip::MixerStrip(const QString& name, int trackIndex, bool isAudio,
                       bool isMaster, const QColor& bandColor,
                       QWidget* parent)
    : QWidget(parent), m_trackIndex(trackIndex), m_isAudio(isAudio),
      m_isMaster(isMaster),
      m_bandColor(isMaster ? MixerTheme::scaleText : bandColor)
{
    // Reformulação em CARD (mockup2026-12-09): fundo, borda arredondada e
    // banda de cor são PINTADOS no paintEvent (cantos não recortam filhos
    // via QSS). Aqui ficam só os botões — idle discreto, ativo aceso.
    setStyleSheet(QStringLiteral(
        "QPushButton { background-color: transparent; color: %1;"
        "  border: 1px solid %2; border-radius: 2px; font-size:9px;"
        "  font-weight: bold; padding: 0; }"
    ).arg(MixerTheme::textDim.name(), MixerTheme::btnBorder.name()));
    // Largura do filmcraft; vídeo (sem escala) é mais estreito.
    setFixedWidth(isMaster || isAudio ? 96 : 66);

    auto* lay = new QVBoxLayout(this);
    // topo16: a banda de cor com número (14px) é pintada pelo paintEvent.
    lay->setContentsMargins(2, 16, 2, 2);
    lay->setSpacing(2);

    // (A banda de cor é pintada no paintEvent — m_bandColor.)

    // Nome da faixa.
    auto* nameLabel = new QLabel(isMaster ? tr("Mix") : name);
    nameLabel->setAlignment(Qt::AlignCenter);
    nameLabel->setStyleSheet(QStringLiteral("color: %1; font-size:9px; font-weight: bold;")
                                .arg(MixerTheme::textMain.name()));
    nameLabel->setMaximumHeight(14);
    nameLabel->setToolTip(name);
    lay->addWidget(nameLabel);

    // Pan knob (só em faixas, não no master).
    if (!isMaster) {
        m_panKnob = new PanKnob;
        m_panKnob->setFixedSize(32, 44);
        m_panKnob->setToolTip(tr("Pan (posição estéreo). Duplo clique: centro."));
        lay->addWidget(m_panKnob, 0, Qt::AlignHCenter);

        connect(m_panKnob, &PanKnob::panChanged, this, [this](double pan) {
            if (m_updating) return;
            emit panChanged(m_trackIndex, m_isAudio, pan);
        });
        // Toque/largada do knob (Touch/Latch de pan).
        connect(m_panKnob, &PanKnob::panTouchedUp, this, [this]() {
            emit panTouched(m_trackIndex, m_isAudio);
        });
        connect(m_panKnob, &PanKnob::panReleased, this, [this]() {
            emit panReleased(m_trackIndex, m_isAudio);
        });
    }

    // Botões M / S / R em LINHA (volta da coluna — mockup: com cards mais
    // altos, a linha horizontal sobra espaço e o topo fica simétrico).
    if (!isMaster) {
        auto* btnRow = new QHBoxLayout;
        btnRow->setSpacing(2);
        m_muteBtn = new QPushButton(QStringLiteral("M"));
        m_soloBtn = new QPushButton(QStringLiteral("S"));
        m_autoBtn = new QPushButton(QStringLiteral("R"));
        const QSize btnSize(20, 16);
        m_muteBtn->setFixedSize(btnSize);
        m_soloBtn->setFixedSize(btnSize);
        m_autoBtn->setFixedSize(btnSize);
        m_muteBtn->setCheckable(true);
        m_soloBtn->setCheckable(true);
        m_muteBtn->setToolTip(tr("Mudo"));
        m_soloBtn->setToolTip(tr("Solo"));
        btnRow->addWidget(m_muteBtn);
        btnRow->addWidget(m_soloBtn);
        btnRow->addWidget(m_autoBtn);
        lay->addLayout(btnRow);

        updateAutoButton();

        connect(m_muteBtn, &QPushButton::toggled, this, [this](bool checked) {
            if (m_updating) return;
            m_muteBtn->setStyleSheet(checked
                ? QStringLiteral("background-color: %1; color: black; border: 1px solid %1;")
                      .arg(MixerTheme::muteOn.name())
                : QString());
            emit muteChanged(m_trackIndex, m_isAudio, checked);
        });
        connect(m_soloBtn, &QPushButton::toggled, this, [this](bool checked) {
            if (m_updating) return;
            m_soloBtn->setStyleSheet(checked
                ? QStringLiteral("background-color: %1; color: black; border: 1px solid %1;")
                      .arg(MixerTheme::soloOn.name())
                : QString());
            emit soloChanged(m_trackIndex, m_isAudio, checked);
        });
        connect(m_autoBtn, &QPushButton::clicked, this, [this]() {
            // Ciclo: desligado → Touch → Write → Latch → desligado.
            if (!m_autoArmed) {
                m_autoArmed = true;
                m_autoMode = 0;
            } else if (m_autoMode == 0) {
                m_autoMode = 1;
            } else if (m_autoMode == 1) {
                m_autoMode = 2;
            } else {
                m_autoArmed = false;
            }
            updateAutoButton();
            emit automationToggled(m_trackIndex, m_isAudio, m_autoArmed, m_autoMode);
        });
    }

    // Chip de leitura do sinal (nível em dB ou CLIP) — alinhado à direita,
    // acima do fader/meter (mockup). Alimentado por VuMeter::readoutChanged.
    {
        auto* chipRow = new QHBoxLayout;
        chipRow->setContentsMargins(0, 2, 0, 0);
        chipRow->addStretch(1);
        m_levelLabel = new QLabel(QStringLiteral("-∞"));
        m_levelLabel->setStyleSheet(levelChipStyle(false));
        chipRow->addWidget(m_levelLabel);
        lay->addLayout(chipRow);
    }

    // Fader à esquerda, VU + escala à direita.
    auto* meterFaderRow = new QHBoxLayout;
    meterFaderRow->setSpacing(2);
    meterFaderRow->setContentsMargins(0, 0, 0, 0);

    m_fader = new FaderSlider;
    m_fader->setValue(100);      // 0 dB
    m_fader->setFixedWidth(52);
    meterFaderRow->addWidget(m_fader, 1);

    m_meter = new VuMeter;
    m_meter->setFixedWidth(11);
    // Meter e escala em altura TOTAL (antes AlignVCenter = flutuavam no
    // meio com buraco embaixo — pedido: estender a faixa até o -60).
    meterFaderRow->addWidget(m_meter);

    m_meterScale = (isAudio || isMaster) ? new MeterScale : nullptr;
    if (m_meterScale) {
        m_meterScale->setFixedWidth(20);
        meterFaderRow->addWidget(m_meterScale);
    }

    lay->addLayout(meterFaderRow, 1);

    // Chip de leitura → label (nível em dB / CLIP em vermelho).
    connect(m_meter, &VuMeter::readoutChanged, this,
            [this](const QString& t, bool clip) {
                if (!m_levelLabel) return;
                m_levelLabel->setText(t);
                m_levelLabel->setStyleSheet(levelChipStyle(clip));
            });

    // Label de volume em dB (caixa com o valor do fader).
    m_volLabel = new QLabel(QStringLiteral("0.0 dB"));
    m_volLabel->setAlignment(Qt::AlignCenter);
    m_volLabel->setStyleSheet(volLabelStyle(false));
    m_volLabel->setMaximumHeight(13);
    lay->addWidget(m_volLabel);

    // Conexão do fader.
    connect(m_fader, &FaderSlider::valueChanged, this, [this](int val) {
        if (m_updating) return;
        const double vol = val / 100.0;
        const double db = volToDb(vol);
        m_volLabel->setText(QStringLiteral("%1 dB")
                                .arg(db > -90.0 ? QString::number(db, 'f', 1) : QStringLiteral("-∞")));
        m_volLabel->setStyleSheet(volLabelStyle(std::fabs(db) > 0.05));
        emit volumeChanged(m_trackIndex, m_isAudio, vol);
    });

    // Toque no fader (para automação Touch/Latch).
    connect(m_fader, &FaderSlider::sliderPressed, this, [this]() {
        emit volumeTouched(m_trackIndex, m_isAudio);
    });
    connect(m_fader, &FaderSlider::sliderReleased, this, [this]() {
        emit volumeReleased(m_trackIndex, m_isAudio);
    });

    // Trigger inicial do label.
    const double initDb = volToDb(1.0);
    m_volLabel->setText(QStringLiteral("%1 dB").arg(initDb, 0, 'f', 1));
}

void MixerStrip::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

    // Card arredondado (mockup2026-12-09): fundo e borda pintados aqui
    // (QSS não recorta cantos de filhos — a banda precisa deste clip).
    p.setPen(QPen(MixerTheme::separator, 1));
    p.setBrush(m_isMaster ? MixerTheme::masterBg : MixerTheme::stripBg);
    p.drawRoundedRect(r, 6, 6);

    // Banda de cor com NÚMERO (funde chip+banda — mesmo padrão do header
    // da timeline; Vegas: chip "A1"). Master (índice -1) fica sem número.
    if (m_bandColor.isValid()) {
        QPainterPath clip;
        clip.addRoundedRect(r, 6, 6);
        p.save();
        p.setClipPath(clip);
        p.setPen(Qt::NoPen);
        p.setBrush(m_bandColor);
        p.drawRect(QRectF(r.left(), r.top(), r.width(), 14));
        if (m_trackIndex >= 0) {
            QFont bf = font();
            bf.setBold(true);
            bf.setPixelSize(ThemeFont::micro);
            p.setFont(bf);
            p.setPen(m_bandColor.lightness() > 140 ? QColor(24, 24, 24)
                                                    : Qt::white);
            p.drawText(QRectF(r.left() + 5, r.top(),24, 14),
                       int(Qt::AlignLeft | Qt::AlignVCenter),
                       QString::number(m_trackIndex + 1));
        }
        p.restore();
    }
}

void MixerStrip::setVolume(double vol) {
    QSignalBlocker block(m_fader);
    m_updating = true;
    m_fader->setValue(qRound(std::clamp(vol, 0.0, 4.0) * 100.0));
    const double db = volToDb(vol);
    m_volLabel->setText(QStringLiteral("%1 dB")
                            .arg(db > -90.0 ? QString::number(db, 'f', 1) : QStringLiteral("-∞")));
    m_volLabel->setStyleSheet(volLabelStyle(std::fabs(db) > 0.05));
    m_updating = false;
}

void MixerStrip::setPan(double pan) {
    if (m_panKnob) m_panKnob->setPan(pan);
}

void MixerStrip::setMuted(bool m) {
    if (!m_muteBtn) return;
    QSignalBlocker block(m_muteBtn);
    m_updating = true;
    m_muteBtn->setChecked(m);
    m_muteBtn->setStyleSheet(m
        ? QStringLiteral("background-color: %1; color: black; border: 1px solid %1;")
              .arg(MixerTheme::muteOn.name())
        : QString());
    m_updating = false;
}

void MixerStrip::setSolo(bool s) {
    if (!m_soloBtn) return;
    QSignalBlocker block(m_soloBtn);
    m_updating = true;
    m_soloBtn->setChecked(s);
    m_soloBtn->setStyleSheet(s
        ? QStringLiteral("background-color: %1; color: black; border: 1px solid %1;")
              .arg(MixerTheme::soloOn.name())
        : QString());
    m_updating = false;
}

void MixerStrip::setRmsLevel(float rms) {
    m_meter->setLevel(rms);
}

double MixerStrip::volume() const { return m_fader ? m_fader->value() / 100.0 : 1.0; }
double MixerStrip::pan() const { return m_panKnob ? m_panKnob->value() : 0.0; }

void MixerStrip::updateAutoButton() {
    if (!m_autoBtn) return;
    if (!m_autoArmed) {
        // Read: mostra a curva (sem gravar).
        m_autoBtn->setText(QStringLiteral("R"));
        m_autoBtn->setStyleSheet(QString());
        m_autoBtn->setToolTip(tr("Automação desligada (ler envelope). Clique para gravar."));
        return;
    }
    const char* t = (m_autoMode == 0) ? "T" : (m_autoMode == 1) ? "W" : "L";
    m_autoBtn->setText(QString::fromLatin1(t));
    const QColor c = (m_autoMode == 0) ? MixerTheme::meterYellow
                    : (m_autoMode == 1) ? MixerTheme::danger
                    : MixerTheme::muteOn;
    const QColor textCol = (m_autoMode == 0) ? QColor(Qt::black) : QColor(Qt::white);
    m_autoBtn->setStyleSheet(
        QStringLiteral("background-color: %1; color: %2; border: 1px solid %1; font-weight: bold;")
            .arg(c.name(), textCol.name()));
    const QString desc = (m_autoMode == 0) ? tr("Touch (grava enquanto segura)")
                       : (m_autoMode == 1) ? tr("Write (grava durante a reprodução)")
                       : tr("Latch (começa a gravar ao tocar)");
    m_autoBtn->setToolTip(tr("Modo de automação: %1. Clique para alternar T→W→L→desligado.").arg(desc));
}

void MixerStrip::setAutomationArmed(bool armed, int mode) {
    m_autoArmed = armed;
    m_autoMode = mode;
    updateAutoButton();
}

// ══════════════════════════════════════════════════════════════════════
// MixerWidget — dock principal
// ══════════════════════════════════════════════════════════════════════

MixerWidget::MixerWidget(QWidget* parent) : QWidget(parent) {
    setStyleSheet(QStringLiteral("background-color: %1;").arg(MixerTheme::bgDark.name()));

    auto* mainLay = new QVBoxLayout(this);
    mainLay->setContentsMargins(0, 0, 0, 0);
    mainLay->setSpacing(0);

    m_scrollArea = new QScrollArea;
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->setStyleSheet(QStringLiteral(
        "QScrollArea { background-color: %1; border: none; }"
        "QScrollBar:horizontal { background: %1; height: 8px; }"
        "QScrollBar::handle:horizontal { background: %2; border-radius: 3px; }"
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }")
        .arg(MixerTheme::bgDark.name(), MixerTheme::scrollHandle.name()));

    auto* container = new QWidget;
    container->setStyleSheet(QStringLiteral("background-color: %1;").arg(MixerTheme::bgDark.name()));
    m_channelsLayout = new QHBoxLayout(container);
    m_channelsLayout->setContentsMargins(6, 6, 6, 6);
    m_channelsLayout->setSpacing(6);
    m_channelsLayout->addStretch(1);
    m_scrollArea->setWidget(container);
    mainLay->addWidget(m_scrollArea);

    m_levelTimer = new QTimer(this);
    m_levelTimer->setInterval(33);
    connect(m_levelTimer, &QTimer::timeout, this, &MixerWidget::updateLevels);
    m_levelTimer->start();
}

void MixerWidget::setProject(Project* p) {
    m_project = p;
    refresh();
}

void MixerWidget::setPreview(PreviewWidget* pw) {
    m_preview = pw;
}

void MixerWidget::clearStrips() {
    for (auto* s : m_audioStrips) { s->deleteLater(); }
    m_audioStrips.clear();
    if (m_masterStrip) { m_masterStrip->deleteLater(); m_masterStrip = nullptr; }
}

void MixerWidget::refresh() {
    clearStrips();
    if (!m_project) return;

    auto connectStrip = [this](MixerStrip* strip) {
        connect(strip, &MixerStrip::volumeChanged, this,
            [this](int idx, bool audio, double vol) {
                if (!m_project) return;
                Track& tr = audio ? m_project->audioTracks[idx]
                                  : m_project->videoTracks[idx];
                tr.volume = vol;
                // Grava automação se a faixa estiver armada (Touch/Latch/Write).
                writeAutoPoint(audio, idx, QStringLiteral("volume"), vol);
                emit modified();
            });
        connect(strip, &MixerStrip::panChanged, this,
            [this](int idx, bool audio, double pan) {
                if (!m_project) return;
                Track& tr = audio ? m_project->audioTracks[idx]
                                  : m_project->videoTracks[idx];
                tr.pan = pan;
                writeAutoPoint(audio, idx, QStringLiteral("pan"), pan);
                emit modified();
            });
        connect(strip, &MixerStrip::volumeTouched, this,
            [this](int idx, bool audio) {
                beginTouch(audio, idx, QStringLiteral("volume"));
            });
        connect(strip, &MixerStrip::volumeReleased, this,
            [this](int idx, bool audio) {
                endTouch(audio, idx, QStringLiteral("volume"));
            });
        connect(strip, &MixerStrip::panTouched, this,
            [this](int idx, bool audio) {
                beginTouch(audio, idx, QStringLiteral("pan"));
            });
        connect(strip, &MixerStrip::panReleased, this,
            [this](int idx, bool audio) {
                endTouch(audio, idx, QStringLiteral("pan"));
            });
        connect(strip, &MixerStrip::automationToggled, this,
            [this](int idx, bool audio, bool armed, int mode) {
                if (!m_project) return;
                Track& tr = audio ? m_project->audioTracks[idx]
                                  : m_project->videoTracks[idx];
                tr.automationArmed = armed;
                tr.automationMode = mode;
            });
        connect(strip, &MixerStrip::muteChanged, this,
            [this](int idx, bool audio, bool muted) {
                if (!m_project) return;
                Track& tr = audio ? m_project->audioTracks[idx]
                                  : m_project->videoTracks[idx];
                tr.muted = muted;
                emit modified();
            });
        connect(strip, &MixerStrip::soloChanged, this,
            [this](int idx, bool audio, bool solo) {
                if (!m_project) return;
                Track& tr = audio ? m_project->audioTracks[idx]
                                  : m_project->videoTracks[idx];
                tr.solo = solo;
                emit modified();
            });
    };

    auto addStrip = [&](MixerStrip* strip, int insertPos) {
        connectStrip(strip);
        m_channelsLayout->insertWidget(insertPos, strip);
    };

    int pos = 0;

    // Só faixas de ÁUDIO têm strip no mixer. Faixas de vídeo nunca são fonte
    // de áudio neste app (o áudio de um vídeo vive na faixa de áudio pareada),
    // então fader/VU/pan delas não fazem sentido aqui.
    for (int i = 0; i < m_project->audioTracks.size(); ++i) {
        const Track& t = m_project->audioTracks[i];
        auto* strip = new MixerStrip(t.name, i, true, false,
                                     trackColorAt(t, i));
        strip->setVolume(t.volume);
        strip->setPan(t.pan);
        strip->setMuted(t.muted);
        strip->setSolo(t.solo);
        strip->setAutomationArmed(t.automationArmed, t.automationMode);
        m_audioStrips.append(strip);
        addStrip(strip, pos++);
    }

    // Master (os cards se separam pelo vão do layout — sem separador).
    m_masterStrip = new MixerStrip(QStringLiteral("Master"), -1, false, true);
    m_masterStrip->setVolume(m_project->masterVolume);
    m_masterStrip->setToolTip(tr("Volume geral (master)"));

    connect(m_masterStrip, &MixerStrip::volumeChanged, this,
        [this](int, bool, double vol) {
            if (!m_project) return;
            m_project->masterVolume = vol;
            emit modified();
        });

    m_channelsLayout->insertWidget(pos, m_masterStrip);
}

void MixerWidget::updateLevels() {
    if (!m_preview) return;

    const PreviewWidget::AudioLevels levels = m_preview->audioLevels();

    for (auto* strip : m_audioStrips) {
        const auto key = qMakePair(true, strip->trackIndex());
        strip->setRmsLevel(levels.rms.value(key, 0.0f));
    }
    if (m_masterStrip)
        m_masterStrip->setRmsLevel(levels.masterRms);
}

// ══════════════════════════════════════════════════════════════════════
// Automação gravável (estilo Vegas: Touch / Write / Latch)
// ══════════════════════════════════════════════════════════════════════

Track* MixerWidget::findTrack(bool isAudio, int index) {
    if (!m_project) return nullptr;
    QVector<Track>& tracks = isAudio ? m_project->audioTracks : m_project->videoTracks;
    if (index < 0 || index >= tracks.size()) return nullptr;
    return &tracks[index];
}

void MixerWidget::setPlayhead(double t) {
    m_playhead = t;
    if (!m_playing) return;
    // Durante a reprodução: grava automação em modo Write (contínuo) e em Touch
    // (apenas enquanto o fader/knob está sendo segurado).
    for (auto* strip : m_audioStrips) {
        Track* tr = findTrack(true, strip->trackIndex());
        if (tr && tr->automationArmed) writeAutoPoint(true, strip->trackIndex(), QStringLiteral("volume"), strip->volume());
        if (tr && tr->automationArmed) writeAutoPoint(true, strip->trackIndex(), QStringLiteral("pan"), strip->pan());
    }
}

void MixerWidget::setPlaying(bool playing) {
    m_playing = playing;
}

bool MixerWidget::hasAutomation() const {
    if (!m_project) return false;
    for (const Track& t : m_project->videoTracks)
        if (t.hasAutomation()) return true;
    for (const Track& t : m_project->audioTracks)
        if (t.hasAutomation()) return true;
    return false;
}

void MixerWidget::beginTouch(bool isAudio, int index, const QString& prop) {
    m_touching.insert(qMakePair(qMakePair(isAudio, index), prop));
}

void MixerWidget::endTouch(bool isAudio, int index, const QString& prop) {
    m_touching.remove(qMakePair(qMakePair(isAudio, index), prop));
}

void MixerWidget::writeAutoPoint(bool isAudio, int index, const QString& prop,
                                 double value) {
    Track* tr = findTrack(isAudio, index);
    if (!tr || !tr->automationArmed) return;

    // Modo Touch: só grava enquanto o usuário segura o fader/knob.
    const auto touchKey = qMakePair(qMakePair(isAudio, index), prop);
    if (tr->automationMode == 0 && !m_touching.contains(touchKey))
        return;

    QVector<Keyframe>& keys = (prop == QStringLiteral("volume"))
                                  ? tr->kfVolume : tr->kfPan;
    upsertKeyframe(keys, m_playhead, value);
}
