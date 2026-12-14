// Pierrot — editor de vídeo
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/panels/ColorDock.h"
#include "ui/core/Theme.h"
#include "ui/panels/ColorWheel.h"
#include "ui/timeline/TimelineWidget.h"
#include "ui/monitor/PreviewWidget.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QSlider>
#include <QPushButton>
#include <QTabWidget>
#include <QScrollArea>
#include <QFrame>
#include <QSpacerItem>
#include <QDoubleSpinBox>
#include <QAbstractSpinBox>
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QButtonGroup>
#include <QSignalBlocker>
#include <QInputDialog>
#include <QMessageBox>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QStandardPaths>
#include <QtMath>
#include <algorithm>
#include <cmath>

// ── Editor de curvas RGB estilo VEGAS Pro ─────────────────────────────────
class VegasCurveWidget : public QWidget {
public:
    enum Channel { Master = 0, Red = 1, Green = 2, Blue = 3 };

    explicit VegasCurveWidget(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumSize(180, 150);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setMouseTracking(true);
    }

    std::function<void()> onLiveChanged;
    std::function<void()> onCommitted;

    void setChannel(Channel ch) {
        m_channel = ch;
        m_dragIdx = -1;
        update();
    }
    Channel channel() const { return m_channel; }

    void setCurves(const QVector<QPointF>& master, const QVector<QPointF>& r,
                   const QVector<QPointF>& g, const QVector<QPointF>& b) {
        m_curves[Master] = master;
        m_curves[Red] = r;
        m_curves[Green] = g;
        m_curves[Blue] = b;
        update();
    }

    const QVector<QPointF>& curve(Channel ch) const { return m_curves[ch]; }

    void resetActive() {
        if (m_curves[m_channel].isEmpty()) return;
        m_curves[m_channel].clear();
        update();
        if (onLiveChanged) onLiveChanged();
        if (onCommitted) onCommitted();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF box = QRectF(rect()).adjusted(4, 4, -4, -4);
        p.fillRect(box, QColor(20, 20, 24));
        p.setPen(QPen(QColor(52, 52, 60), 1.0));
        p.drawRect(box);

        // Grade 4×4
        p.setPen(QPen(QColor(38, 38, 44), 1.0));
        for (int i = 1; i < 4; ++i) {
            const double gx = box.left() + box.width() * (i / 4.0);
            const double gy = box.top() + box.height() * (i / 4.0);
            p.drawLine(QPointF(gx, box.top()), QPointF(gx, box.bottom()));
            p.drawLine(QPointF(box.left(), gy), QPointF(box.right(), gy));
        }

        // Diagonal de referência (y = x)
        p.setPen(QPen(QColor(64, 64, 72), 1.0, Qt::DashLine));
        p.drawLine(box.bottomLeft(), box.topRight());

        auto toScreen = [&](const QPointF& pt) -> QPointF {
            return QPointF(box.left() + pt.x() * box.width(),
                           box.bottom() - pt.y() * box.height());
        };

        auto drawCurve = [&](Channel ch, const QColor& col, bool active) {
            const auto& pts = m_curves[ch];
            if (!active && pts.isEmpty()) return;
            QVector<QPointF> full;
            if (pts.isEmpty()) {
                full << QPointF(0, 0) << QPointF(1, 1);
            } else {
                if (pts.first().x() > 0.0)
                    full << QPointF(0.0, pts.first().y());
                full += pts;
                if (pts.last().x() < 1.0)
                    full << QPointF(1.0, pts.last().y());
            }
            QPainterPath path;
            path.moveTo(toScreen(full.first()));
            for (int i = 1; i < full.size(); ++i)
                path.lineTo(toScreen(full[i]));
            QColor c = col;
            if (!active) c.setAlpha(95);
            p.setPen(QPen(c, active ? 1.8 : 1.1));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);

            if (active) {
                for (int i = 0; i < pts.size(); ++i) {
                    const QPointF sp = toScreen(pts[i]);
                    p.setPen(QPen(QColor(20, 20, 24), 1.2));
                    p.setBrush(i == m_dragIdx ? QColor(255, 220, 80) : QColor(240, 240, 245));
                    p.drawEllipse(sp, 4.5, 4.5);
                }
            }
        };

        const QColor cols[4] = {
            QColor(235, 235, 240), QColor(235, 85, 85),
            QColor(85, 210, 105),  QColor(90, 155, 245)
        };
        for (int i = 0; i < 4; ++i)
            if (i != m_channel) drawCurve(Channel(i), cols[i], false);
        drawCurve(m_channel, cols[m_channel], true);
    }

    void mousePressEvent(QMouseEvent* e) override {
        const QRectF box = QRectF(rect()).adjusted(4, 4, -4, -4);
        auto fromScreen = [&](const QPointF& sp) -> QPointF {
            return QPointF(std::clamp((sp.x() - box.left()) / box.width(), 0.0, 1.0),
                           std::clamp((box.bottom() - sp.y()) / box.height(), 0.0, 1.0));
        };
        auto toScreen = [&](const QPointF& pt) -> QPointF {
            return QPointF(box.left() + pt.x() * box.width(),
                           box.bottom() - pt.y() * box.height());
        };
        auto& pts = m_curves[m_channel];
        int hit = -1;
        for (int i = 0; i < pts.size(); ++i) {
            if (QLineF(toScreen(pts[i]), e->position()).length() <= 8.0) {
                hit = i;
                break;
            }
        }
        if (e->button() == Qt::RightButton) {
            if (hit >= 0) {
                pts.remove(hit);
                update();
                if (onLiveChanged) onLiveChanged();
                if (onCommitted) onCommitted();
            }
            return;
        }
        if (e->button() == Qt::LeftButton) {
            if (hit >= 0) {
                m_dragIdx = hit;
            } else {
                const QPointF np = fromScreen(e->position());
                pts.append(np);
                std::sort(pts.begin(), pts.end(),
                          [](const QPointF& a, const QPointF& b) { return a.x() < b.x(); });
                for (int i = 0; i < pts.size(); ++i) {
                    if (std::fabs(pts[i].x() - np.x()) < 1e-6 &&
                        std::fabs(pts[i].y() - np.y()) < 1e-6) {
                        m_dragIdx = i;
                        break;
                    }
                }
                if (onLiveChanged) onLiveChanged();
            }
            update();
        }
    }

    void mouseMoveEvent(QMouseEvent* e) override {
        if (m_dragIdx < 0) return;
        const QRectF box = QRectF(rect()).adjusted(4, 4, -4, -4);
        auto& pts = m_curves[m_channel];
        if (m_dragIdx >= pts.size()) return;
        const double xMin = (m_dragIdx > 0) ? pts[m_dragIdx - 1].x() + 0.005 : 0.0;
        const double xMax = (m_dragIdx + 1 < pts.size()) ? pts[m_dragIdx + 1].x() - 0.005 : 1.0;
        const double nx = std::clamp((e->position().x() - box.left()) / box.width(), xMin, xMax);
        const double ny = std::clamp((box.bottom() - e->position().y()) / box.height(), 0.0, 1.0);
        pts[m_dragIdx] = QPointF(nx, ny);
        update();
        if (onLiveChanged) onLiveChanged();
    }

    void mouseReleaseEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton && m_dragIdx >= 0) {
            m_dragIdx = -1;
            update();
            if (onCommitted) onCommitted();
        }
    }

    void mouseDoubleClickEvent(QMouseEvent*) override {
        resetActive();
    }

private:
    Channel m_channel = Master;
    QVector<QPointF> m_curves[4];
    int m_dragIdx = -1;
};

ColorDock::ColorDock(QWidget* parent) : QWidget(parent) {
    buildUi();
}

void ColorDock::setPreview(PreviewWidget* p) {
    m_preview = p;
}

// Mapeia o offset do puck (-1..1) num canal LGG. A direção injeta a matiz e a
// distância do centro define a intensidade do tint. Lift/Gain têm neutro 0.
static void offsetToRgb(const QVector2D& o, double& r, double& g, double& b) {
    const double ang = std::atan2(-double(o.y()), double(o.x())); // -pi..pi
    const double dist = qMin(1.0, double(o.length()));
    const double hr = std::cos(ang);
    const double hg = std::cos(ang - 2.0943951); // -120°
    const double hb = std::cos(ang + 2.0943951); // +120°
    r = dist * hr;
    g = dist * hg;
    b = dist * hb;
}

// Inversa exata de offsetToRgb: recupera direção (matiz) + intensidade.
static QVector2D rgbToOffset(double r, double g, double b) {
    const double dist = qMin(1.0, std::sqrt(r * r + g * g + b * b) * 0.577350269);
    if (dist < 1e-4) return QVector2D(0.0f, 0.0f);
    const double ang = std::atan2(-b + g, r);
    return QVector2D(float(dist * std::cos(ang)), float(-dist * std::sin(ang)));
}

void ColorDock::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 4);
    root->setSpacing(6);

    // Barra superior estilo VEGAS: título à esquerda, status + Resetar tudo à direita
    auto* topBar = new QHBoxLayout;
    topBar->setSpacing(6);
    auto* title = new QLabel(tr("Technicolor"), this);
    title->setStyleSheet(QStringLiteral("font-weight:bold; font-size:12px;"));
    topBar->addWidget(title);

    m_status = new QLabel(tr("Selecione um clipe na timeline."), this);
    m_status->setStyleSheet(QStringLiteral("color:%1; font-size:11px;")
                                .arg(themeColors().expressDescText.name()));
    topBar->addWidget(m_status, 1);

    m_resetBtn = new QPushButton(tr("Resetar grade"), this);
    m_resetBtn->setFixedHeight(22);
    topBar->addWidget(m_resetBtn);
    root->addLayout(topBar);

    // Corpo principal responsivo: lado a lado quando largo (dock inferior VEGAS),
    // empilhado quando estreito (dock lateral).
    m_mainSplit = new QBoxLayout(QBoxLayout::LeftToRight);
    m_mainSplit->setContentsMargins(0, 0, 0, 0);
    m_mainSplit->setSpacing(8);
    root->addLayout(m_mainSplit, 1);

    auto* wheelsHost = new QWidget(this);
    buildWheelsPane(wheelsHost);
    m_mainSplit->addWidget(wheelsHost, 3);

    m_tabs = new QTabWidget(this);
    m_tabs->setDocumentMode(true);
    buildTabs();
    m_mainSplit->addWidget(m_tabs, 2);

    auto wireCard = [&](WheelCard& card, double defVal) {
        connect(card.wheel, &ColorWheel::offsetChanged, this, [this, &card, defVal](const QVector2D&) {
            if (m_updating) return;
            double r = defVal, g = defVal, b = defVal;
            applyCardToRgb(card, defVal, r, g, b);
            {
                const QSignalBlocker br(card.rSpin), bg(card.gSpin), bb(card.bSpin);
                card.rSpin->setValue(r);
                card.gSpin->setValue(g);
                card.bSpin->setValue(b);
            }
            writeWorkFromWheels();
            applyLive();
        });
        connect(card.wheel, &ColorWheel::adjusted, this, [this]() {
            if (m_updating) return;
            pushUndo();
        });
        connect(card.ySlider, &QSlider::valueChanged, this, [this, &card, defVal](int v) {
            if (m_updating) return;
            const double yVal = v / 1000.0;
            {
                const QSignalBlocker by(card.ySpin);
                card.ySpin->setValue(yVal);
            }
            double r = defVal, g = defVal, b = defVal;
            applyCardToRgb(card, defVal, r, g, b);
            {
                const QSignalBlocker br(card.rSpin), bg(card.gSpin), bb(card.bSpin);
                card.rSpin->setValue(r);
                card.gSpin->setValue(g);
                card.bSpin->setValue(b);
            }
            writeWorkFromWheels();
            applyLive();
        });
        connect(card.ySlider, &QSlider::sliderPressed, this, [this]() { pushUndo(); });
        connect(card.ySpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
                [this, &card, defVal](double val) {
                    if (m_updating) return;
                    {
                        const QSignalBlocker bs(card.ySlider);
                        card.ySlider->setValue(qRound(val * 1000.0));
                    }
                    double r = defVal, g = defVal, b = defVal;
                    applyCardToRgb(card, defVal, r, g, b);
                    {
                        const QSignalBlocker br(card.rSpin), bg(card.gSpin), bb(card.bSpin);
                        card.rSpin->setValue(r);
                        card.gSpin->setValue(g);
                        card.bSpin->setValue(b);
                    }
                    writeWorkFromWheels();
                    applyLive();
                });
        for (QDoubleSpinBox* sp : {card.rSpin, card.gSpin, card.bSpin}) {
            connect(sp, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
                    [this, &card, defVal](double) {
                        if (m_updating) return;
                        syncCardFromRgb(card, card.rSpin->value(), card.gSpin->value(),
                                        card.bSpin->value(), defVal);
                        writeWorkFromWheels();
                        applyLive();
                    });
        }
        connect(card.resetBtn, &QPushButton::clicked, this, [this, &card, defVal]() {
            if (!m_clip) return;
            pushUndo();
            resetWheelCard(card, defVal);
            writeWorkFromWheels();
            applyLive();
        });
    };
    wireCard(m_liftCard,  0.0);
    wireCard(m_gammaCard, 1.0);
    wireCard(m_gainCard,  0.0);

    if (m_exposure) {
        auto updateLabels = [this]() {
            // Hierarquia da aurora (ponto único dos6 valores): neutro no
            // padrão, accent quando alterado.
            const auto tint = [this](QLabel* l, bool alt) {
                if (l) l->setStyleSheet(QStringLiteral("color:%1; font-weight:600;")
                    .arg(alt ? themeColors().accent.name()
                             : themeColors().trackLabelText.name()));
            };
            if (m_exposureVal) {
                m_exposureVal->setText(QString::number(m_exposure->value() / 100.0, 'f', 2));
                tint(m_exposureVal, m_exposure->value() != 0);
            }
            if (m_contrastVal) {
                m_contrastVal->setText(QString::number(m_contrast->value()));
                tint(m_contrastVal, m_contrast->value() != 0);
            }
            if (m_saturationVal) {
                m_saturationVal->setText(QString::number(m_saturation->value()));
                tint(m_saturationVal, m_saturation->value() != 0);
            }
            if (m_temperatureVal) {
                m_temperatureVal->setText(QString::number(m_temperature->value()));
                tint(m_temperatureVal, m_temperature->value() != 0);
            }
            if (m_tintVal) {
                m_tintVal->setText(QString::number(m_tint->value()));
                tint(m_tintVal, m_tint->value() != 0);
            }
            if (m_blendVal) {
                m_blendVal->setText(QStringLiteral("%1%").arg(m_blend->value()));
                tint(m_blendVal, m_blend->value() != 100);
            }
        };
        for (QSlider* s : {m_exposure, m_contrast, m_saturation,
                           m_temperature, m_tint, m_blend}) {
            connect(s, &QSlider::valueChanged, this, [this, updateLabels](int) {
                updateLabels();
                if (m_updating) return;
                writeWorkFromWheels();
                applyLive();
            });
            connect(s, &QSlider::sliderPressed, this, [this]() { pushUndo(); });
        }
    }

    if (m_resetBtn) {
        connect(m_resetBtn, &QPushButton::clicked, this, [this]() {
            if (!m_clip) return;
            pushUndo();
            const QString lut = m_work.cgLutPath;
            const double lutStr = m_work.cgLutStrength;
            m_work = Clip{};
            m_work.cgLutPath = lut;
            m_work.cgLutStrength = lutStr;
            readWheelsFromWork();
            applyLive();
        });
    }

    if (m_saveLookBtn) {
        connect(m_saveLookBtn, &QPushButton::clicked, this, [this]() {
            if (!m_clip) return;
            bool ok = false;
            const QString name = QInputDialog::getText(this, tr("Salvar Look"),
                                                       tr("Nome do look:"), QLineEdit::Normal,
                                                       tr("Meu look"), &ok);
            if (!ok || name.trimmed().isEmpty()) return;
            ColorLook lk = lookFromClip(m_work, name.trimmed(), false);
            lk.id = QStringLiteral("user_%1").arg(QDateTime::currentMSecsSinceEpoch());
            m_looks.append(lk);
            saveUserLooks();
            refreshLooksGrid();
        });
    }

    initBuiltInLooks();
    loadUserLooks();
    // Tamanho mínimo do Technicolor (pedido2026-12-10):320 era pequeno
    // demais — as rodas/campos entravam um dentro do outro.420×400 cobre
    // as3 abas (Correção6 linhas, Rodas3 rodas+campos, Curvas180×150).
    setMinimumSize(420, 400);
}

void ColorDock::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    if (m_mainSplit) {
        const auto dir = (width() >= 660) ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom;
        if (m_mainSplit->direction() != dir)
            m_mainSplit->setDirection(dir);
    }
}

ColorDock::WheelCard ColorDock::buildWheelCard(const QString& title, double defaultVal,
                                               double yMin, double yMax, QWidget* parent) {
    WheelCard card;
    auto* frame = new QFrame(parent);
    frame->setFrameShape(QFrame::StyledPanel);
    frame->setStyleSheet(QStringLiteral(
        "QFrame { background:#1f1f24; border:1px solid #32323a; border-radius:4px; }"
        "QLabel { border:none; background:transparent; color:#d4d4dc; font-size:11px; }"
        "QDoubleSpinBox { background:#141418; color:#e4e4ec; border:1px solid #32323a; "
        "border-radius:2px; padding:1px 3px; font-size:10px; min-width:44px; max-width:52px; }"));

    auto* vl = new QVBoxLayout(frame);
    vl->setContentsMargins(6, 5, 6, 6);
    vl->setSpacing(4);

    // Cabeçalho do card: Título + botão ↺
    auto* hdr = new QHBoxLayout;
    hdr->setSpacing(4);
    auto* lbl = new QLabel(title, frame);
    lbl->setStyleSheet(QStringLiteral("font-weight:bold; font-size:11px; color:#e4e4ec; border:none;"));
    hdr->addWidget(lbl);
    hdr->addStretch(1);
    card.resetBtn = new QPushButton(QStringLiteral("↺"), frame);
    card.resetBtn->setFixedSize(20, 18);
    card.resetBtn->setToolTip(tr("Resetar %1").arg(title));
    card.resetBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background:#2a2a30; border:1px solid #3a3a44; border-radius:3px; color:#ccc; font-size:11px; }"
        "QPushButton:hover { background:#35353e; color:#fff; }"));
    hdr->addWidget(card.resetBtn);
    vl->addLayout(hdr);

    // Meio: ColorWheel à esquerda + R/G/B numéricos no canto superior direito
    auto* mid = new QHBoxLayout;
    mid->setSpacing(4);
    card.wheel = new ColorWheel(title, frame);
    card.wheel->setShowTitle(false);
    mid->addWidget(card.wheel, 1);

    auto* rgbGrid = new QGridLayout;
    rgbGrid->setSpacing(2);
    rgbGrid->setContentsMargins(0, 0, 0, 0);
    auto mkSpin = [&](const QString& ch, int row) -> QDoubleSpinBox* {
        auto* cl = new QLabel(ch, frame);
        cl->setStyleSheet(QStringLiteral("color:#9a9aa6; font-size:10px; border:none;"));
        auto* sp = new QDoubleSpinBox(frame);
        sp->setButtonSymbols(QAbstractSpinBox::NoButtons);
        sp->setDecimals(3);
        sp->setRange(-2.0, 4.0);
        sp->setSingleStep(0.01);
        sp->setValue(defaultVal);
        rgbGrid->addWidget(cl, row, 0, Qt::AlignRight | Qt::AlignVCenter);
        rgbGrid->addWidget(sp, row, 1);
        return sp;
    };
    card.rSpin = mkSpin(QStringLiteral("R:"), 0);
    card.gSpin = mkSpin(QStringLiteral("G:"), 1);
    card.bSpin = mkSpin(QStringLiteral("B:"), 2);
    rgbGrid->setRowStretch(3, 1);
    mid->addLayout(rgbGrid);
    vl->addLayout(mid, 1);

    // Rodapé do card: Y: + slider horizontal + spinbox numérico
    auto* bot = new QHBoxLayout;
    bot->setSpacing(4);
    auto* yLbl = new QLabel(QStringLiteral("Y:"), frame);
    yLbl->setStyleSheet(QStringLiteral("color:#9a9aa6; font-size:10px; border:none;"));
    bot->addWidget(yLbl);

    card.ySlider = new QSlider(Qt::Horizontal, frame);
    card.ySlider->setRange(qRound(yMin * 1000.0), qRound(yMax * 1000.0));
    card.ySlider->setValue(qRound(defaultVal * 1000.0));
    bot->addWidget(card.ySlider, 1);

    card.ySpin = new QDoubleSpinBox(frame);
    card.ySpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    card.ySpin->setDecimals(3);
    card.ySpin->setRange(yMin, yMax);
    card.ySpin->setSingleStep(0.01);
    card.ySpin->setValue(defaultVal);
    bot->addWidget(card.ySpin);
    vl->addLayout(bot);

    // Guarda o frame como parent layout item adicionando ao parent
    if (parent && parent->layout())
        parent->layout()->addWidget(frame);
    return card;
}

void ColorDock::buildWheelsPane(QWidget* parent) {
    auto* vl = new QVBoxLayout(parent);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(4);

    auto* row = new QHBoxLayout;
    row->setSpacing(6);
    auto* rowHost = new QWidget(parent);
    rowHost->setLayout(row);

    m_liftCard  = buildWheelCard(tr("Lift"),  0.0, -0.5, 0.5, rowHost);
    m_gammaCard = buildWheelCard(tr("Gamma"), 1.0,  0.2, 2.5, rowHost);
    m_gainCard  = buildWheelCard(tr("Gain"),  0.0, -0.5, 0.5, rowHost);

    vl->addWidget(rowHost, 1);
}

void ColorDock::buildTabs() {
    if (!m_tabs) return;
    auto* curves = new QWidget(m_tabs);
    buildCurvesTab(curves);
    m_tabs->addTab(curves, tr("Curvas RGB"));

    auto* corr = new QWidget(m_tabs);
    buildCorrectionTab(corr);
    m_tabs->addTab(corr, tr("Correção"));

    auto* looks = new QWidget(m_tabs);
    buildLooksTab(looks);
    m_tabs->addTab(looks, tr("Looks"));
}

void ColorDock::buildCurvesTab(QWidget* parent) {
    auto* root = new QVBoxLayout(parent);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(4);

    auto* bar = new QHBoxLayout;
    bar->setSpacing(4);
    auto* grp = new QButtonGroup(parent);
    grp->setExclusive(true);

    auto addChBtn = [&](const QString& label, int chId, bool checked) {
        auto* b = new QPushButton(label, parent);
        b->setCheckable(true);
        b->setChecked(checked);
        b->setFixedHeight(20);
        grp->addButton(b, chId);
        bar->addWidget(b);
    };
    addChBtn(tr("RGB"), 0, true);
    addChBtn(tr("R"),   1, false);
    addChBtn(tr("G"),   2, false);
    addChBtn(tr("B"),   3, false);
    bar->addStretch(1);

    auto* resetCurve = new QPushButton(QStringLiteral("↺"), parent);
    resetCurve->setFixedSize(22, 20);
    resetCurve->setToolTip(tr("Resetar curva ativa"));
    bar->addWidget(resetCurve);
    root->addLayout(bar);

    m_curveWidget = new VegasCurveWidget(parent);
    root->addWidget(m_curveWidget, 1);

    connect(grp, &QButtonGroup::idClicked, this, [this](int id) {
        if (m_curveWidget) m_curveWidget->setChannel(VegasCurveWidget::Channel(id));
    });
    connect(resetCurve, &QPushButton::clicked, this, [this]() {
        if (m_curveWidget) m_curveWidget->resetActive();
    });

    m_curveWidget->onLiveChanged = [this]() {
        if (m_updating || !m_curveWidget) return;
        m_work.cgMasterCurve = m_curveWidget->curve(VegasCurveWidget::Master);
        m_work.cgRCurve      = m_curveWidget->curve(VegasCurveWidget::Red);
        m_work.cgGCurve      = m_curveWidget->curve(VegasCurveWidget::Green);
        m_work.cgBCurve      = m_curveWidget->curve(VegasCurveWidget::Blue);
        applyLive();
    };
    m_curveWidget->onCommitted = [this]() {
        if (!m_updating) pushUndo();
    };
}

void ColorDock::buildCorrectionTab(QWidget* parent) {
    auto* root = new QVBoxLayout(parent);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(6);

    auto* basic = new QGroupBox(tr("Básico"), parent);
    auto* bl = new QGridLayout(basic);
    bl->setSpacing(5);
    auto addSlider = [&](int row, const QString& name, QSlider** out, QLabel** valLbl,
                         int lo, int hi, int val, const QString& initTxt) {
        bl->addWidget(new QLabel(name, basic), row, 0);
        auto* s = new QSlider(Qt::Horizontal, basic);
        s->setRange(lo, hi);
        s->setValue(val);
        bl->addWidget(s, row, 1);
        auto* vl = new QLabel(initTxt, basic);
        vl->setMinimumWidth(42);
        vl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        // Valor em destaque (hierarquia da aurora): bold no tom do valor;
        // o accent quando alterado vem do updateLabels (ponto único).
        vl->setStyleSheet(QStringLiteral("color:%1; font-weight:600;")
                              .arg(themeColors().trackLabelText.name()));
        bl->addWidget(vl, row, 2);
        *out = s;
        *valLbl = vl;
    };
    addSlider(0, tr("Exposição"),   &m_exposure,   &m_exposureVal,   -500, 500, 0, QStringLiteral("0.00"));
    addSlider(1, tr("Contraste"),   &m_contrast,   &m_contrastVal,   -100, 100, 0, QStringLiteral("0"));
    addSlider(2, tr("Saturação"),   &m_saturation, &m_saturationVal, -100, 100, 0, QStringLiteral("0"));
    addSlider(3, tr("Temperatura"), &m_temperature,&m_temperatureVal,-100, 100, 0, QStringLiteral("0"));
    addSlider(4, tr("Matiz"),       &m_tint,       &m_tintVal,       -100, 100, 0, QStringLiteral("0"));
    addSlider(5, tr("Intensidade"), &m_blend,      &m_blendVal,         0, 100, 100, QStringLiteral("100%"));
    root->addWidget(basic);
    root->addStretch(1);
}

void ColorDock::buildLooksTab(QWidget* parent) {
    auto* root = new QVBoxLayout(parent);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(6);

    auto* top = new QHBoxLayout;
    auto* lbl = new QLabel(tr("Looks"), parent);
    lbl->setStyleSheet(QStringLiteral("font-weight:bold;"));
    top->addWidget(lbl);
    top->addStretch(1);
    m_saveLookBtn = new QPushButton(tr("Salvar look atual"), parent);
    top->addWidget(m_saveLookBtn);
    root->addLayout(top);

    auto* hint = new QLabel(tr("Clique para aplicar ao clipe selecionado."), parent);
    hint->setStyleSheet(QStringLiteral("color:%1;").arg(themeColors().expressDescText.name()));
    root->addWidget(hint);

    m_looksScroll = new QScrollArea(parent);
    m_looksScroll->setWidgetResizable(true);
    m_looksScroll->setFrameShape(QFrame::NoFrame);
    m_looksGridHost = new QWidget(m_looksScroll);
    m_looksGrid = new QGridLayout(m_looksGridHost);
    m_looksGrid->setSpacing(6);
    m_looksGridHost->setLayout(m_looksGrid);
    m_looksScroll->setWidget(m_looksGridHost);
    root->addWidget(m_looksScroll, 1);
}

void ColorDock::setClip(Clip* c) {
    if (m_clip == c) return;
    m_clip = c;
    refreshFromClip();
}

void ColorDock::setClipById(const QString& id) {
    if (!m_timeline) { setClip(nullptr); return; }
    setClip(id.isEmpty() ? nullptr : m_timeline->findClipById(id));
}

void ColorDock::refreshFromClip() {
    if (!m_clip) {
        m_status->setText(tr("Selecione um clipe na timeline."));
        return;
    }
    m_work = *m_clip;
    readWheelsFromWork();
    m_status->setText(tr("Clipe: %1").arg(m_clip->name));
}

void ColorDock::syncCardFromRgb(WheelCard& card, double r, double g, double b, double) {
    const double yVal = (r + g + b) / 3.0;
    const QSignalBlocker bw(card.wheel), bs(card.ySlider), by(card.ySpin);
    const QSignalBlocker br(card.rSpin), bg(card.gSpin), bb(card.bSpin);
    card.wheel->setOffset(rgbToOffset(r - yVal, g - yVal, b - yVal));
    card.ySlider->setValue(qRound(yVal * 1000.0));
    card.ySpin->setValue(yVal);
    card.rSpin->setValue(r);
    card.gSpin->setValue(g);
    card.bSpin->setValue(b);
}

void ColorDock::applyCardToRgb(const WheelCard& card, double, double& r, double& g, double& b) {
    double cr = 0, cg = 0, cb = 0;
    offsetToRgb(card.wheel->offset(), cr, cg, cb);
    const double yVal = card.ySpin->value();
    r = yVal + cr;
    g = yVal + cg;
    b = yVal + cb;
}

void ColorDock::resetWheelCard(WheelCard& card, double defVal) {
    syncCardFromRgb(card, defVal, defVal, defVal, defVal);
}

void ColorDock::readWheelsFromWork() {
    m_updating = true;
    syncCardFromRgb(m_liftCard,  m_work.liftR,  m_work.liftG,  m_work.liftB,  0.0);
    syncCardFromRgb(m_gammaCard, m_work.gammaR, m_work.gammaG, m_work.gammaB, 1.0);
    syncCardFromRgb(m_gainCard,  m_work.gainR,  m_work.gainG,  m_work.gainB,  0.0);
    if (m_curveWidget)
        m_curveWidget->setCurves(m_work.cgMasterCurve, m_work.cgRCurve,
                                 m_work.cgGCurve, m_work.cgBCurve);
    const QSignalBlocker b1(m_exposure), b2(m_contrast), b3(m_saturation);
    const QSignalBlocker b4(m_temperature), b5(m_tint), b6(m_blend);
    m_exposure->setValue(int(std::lround(m_work.cgExposure * 100.0)));
    m_contrast->setValue(int(std::lround(m_work.cgContrast)));
    m_saturation->setValue(int(std::lround(m_work.cgSaturation)));
    m_temperature->setValue(int(std::lround(m_work.cgTemperature)));
    m_tint->setValue(int(std::lround(m_work.cgTint)));
    m_blend->setValue(int(std::lround(m_work.cgBlend * 100.0)));
    if (m_exposureVal) m_exposureVal->setText(QString::number(m_work.cgExposure, 'f', 2));
    if (m_contrastVal) m_contrastVal->setText(QString::number(int(std::lround(m_work.cgContrast))));
    if (m_saturationVal) m_saturationVal->setText(QString::number(int(std::lround(m_work.cgSaturation))));
    if (m_temperatureVal) m_temperatureVal->setText(QString::number(int(std::lround(m_work.cgTemperature))));
    if (m_tintVal) m_tintVal->setText(QString::number(int(std::lround(m_work.cgTint))));
    if (m_blendVal) m_blendVal->setText(QStringLiteral("%1%").arg(int(std::lround(m_work.cgBlend * 100.0))));
    m_updating = false;
}

void ColorDock::writeWorkFromWheels() {
    applyCardToRgb(m_liftCard,  0.0, m_work.liftR,  m_work.liftG,  m_work.liftB);
    applyCardToRgb(m_gammaCard, 1.0, m_work.gammaR, m_work.gammaG, m_work.gammaB);
    m_work.gammaR = qBound(0.1, m_work.gammaR, 4.0);
    m_work.gammaG = qBound(0.1, m_work.gammaG, 4.0);
    m_work.gammaB = qBound(0.1, m_work.gammaB, 4.0);
    applyCardToRgb(m_gainCard,  0.0, m_work.gainR,  m_work.gainG,  m_work.gainB);
    m_work.cgExposure   = m_exposure->value() / 100.0;
    m_work.cgContrast   = m_contrast->value();
    m_work.cgSaturation = m_saturation->value();
    m_work.cgTemperature= m_temperature->value();
    m_work.cgTint       = m_tint->value();
    m_work.cgBlend      = m_blend->value() / 100.0;
}

void ColorDock::applyLive() {
    if (!m_clip) return;
    *m_clip = m_work;
    updatePreviewFrame();
    if (m_timeline) {
        m_timeline->update();
        m_timeline->invalidateScene();
    }
}

void ColorDock::updatePreviewFrame() {
    // O PreviewWidget já recompõe a partir do clipe a cada refreshView();
    // o applyLive() chama m_timeline->update() que dispara essa recomposição.
    if (m_preview) m_preview->refreshView();
}

void ColorDock::pushUndo() {
    if (m_timeline) emit m_timeline->editStart();
}

// ── Looks ──────────────────────────────────────────────────────────────

QString ColorDock::looksDir() const {
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir d(base);
    if (!d.exists(QStringLiteral("pierrot"))) d.mkpath(QStringLiteral("pierrot"));
    if (!d.cd(QStringLiteral("pierrot"))) return base;
    if (!d.exists(QStringLiteral("looks"))) d.mkpath(QStringLiteral("looks"));
    d.cd(QStringLiteral("looks"));
    return d.absolutePath();
}

void ColorDock::initBuiltInLooks() {
    if (!m_builtInLooks.isEmpty()) return;
    auto mk = [&](const QString& name, double ex, double con, double sat, double temp, double tint,
                  double fr, double liftR, double liftG, double liftB, double gammaR, double gammaG, double gammaB,
                  double gainR, double gainG, double gainB, double vib) {
        ColorLook lk;
        QString nid = name.toLower();
        nid.replace(QStringLiteral(" "), QStringLiteral("_"));
        nid.replace(QStringLiteral("á"), QStringLiteral("a"));
        nid.replace(QStringLiteral("à"), QStringLiteral("a"));
        nid.replace(QStringLiteral("ã"), QStringLiteral("a"));
        nid.replace(QStringLiteral("â"), QStringLiteral("a"));
        nid.replace(QStringLiteral("é"), QStringLiteral("e"));
        nid.replace(QStringLiteral("ê"), QStringLiteral("e"));
        nid.replace(QStringLiteral("í"), QStringLiteral("i"));
        nid.replace(QStringLiteral("ó"), QStringLiteral("o"));
        nid.replace(QStringLiteral("ô"), QStringLiteral("o"));
        nid.replace(QStringLiteral("õ"), QStringLiteral("o"));
        nid.replace(QStringLiteral("ú"), QStringLiteral("u"));
        nid.replace(QStringLiteral("ç"), QStringLiteral("c"));
        lk.id = QStringLiteral("builtin_") + nid;
        lk.name = name;
        lk.builtIn = true;
        lk.cgExposure = ex; lk.cgContrast = con; lk.cgSaturation = sat; lk.cgTemperature = temp; lk.cgTint = tint;
        lk.cgVibrance = vib; lk.cgFadedFilm = fr; lk.cgBlend = 1.0;
        lk.liftR=liftR; lk.liftG=liftG; lk.liftB=liftB;
        lk.gammaR=gammaR; lk.gammaG=gammaG; lk.gammaB=gammaB;
        lk.gainR=gainR; lk.gainG=gainG; lk.gainB=gainB;
        m_builtInLooks.append(lk);
    };
    // Looks inspirados no espírito analógico, sutis para vídeo
    mk(tr("Neutro Revelado"), 0.05, 8, -4, 2, 0, 4, -0.02, -0.01, 0, 1.02, 1.01, 1.0, 0.02, 0.01, 0, 4);
    mk(tr("Cine Suave"), 0.08, 12, -8, 6, -2, 10, -0.04, -0.02, 0, 1.04, 1.02, 0.98, 0.04, 0.02, -0.01, 8);
    mk(tr("Película Quente"), 0.06, 10, -6, 10, -4, 12, -0.03, -0.015, 0.01, 1.03, 1.015, 0.98, 0.05, 0.02, 0, 6);
    mk(tr("Fresco"), -0.02, 6, -2, -6, 4, 6, -0.01, -0.005, 0.02, 1.01, 1.01, 1.02, 0.01, 0.01, 0.03, 4);
    mk(tr("Nostálgico"), 0.04, 6, -12, 12, -6, 18, -0.05, -0.02, 0, 1.02, 1.0, 0.96, 0.03, 0.01, -0.02, 10);
    mk(tr("Crepúsculo"), -0.04, 14, -10, 14, -2, 8, -0.03, -0.015, 0.02, 1.05, 1.02, 0.96, 0.06, 0.03, 0, 10);
    refreshLooksGrid();
}

void ColorDock::loadUserLooks() {
    const QString dir = looksDir();
    QDir d(dir);
    for (const QString& f : d.entryList({QStringLiteral("*.json")}, QDir::Files)) {
        QFile file(d.filePath(f));
        if (!file.open(QIODevice::ReadOnly)) continue;
        const auto doc = QJsonDocument::fromJson(file.readAll());
        if (!doc.isObject()) continue;
        const auto o = doc.object();
        ColorLook lk;
        lk.id = o.value(QStringLiteral("id")).toString();
        lk.name = o.value(QStringLiteral("name")).toString();
        lk.builtIn = false;
        lk.liftR=o.value(QStringLiteral("liftR")).toDouble(0); lk.liftG=o.value(QStringLiteral("liftG")).toDouble(0); lk.liftB=o.value(QStringLiteral("liftB")).toDouble(0);
        lk.gammaR=o.value(QStringLiteral("gammaR")).toDouble(1); lk.gammaG=o.value(QStringLiteral("gammaG")).toDouble(1); lk.gammaB=o.value(QStringLiteral("gammaB")).toDouble(1);
        lk.gainR=o.value(QStringLiteral("gainR")).toDouble(0); lk.gainG=o.value(QStringLiteral("gainG")).toDouble(0); lk.gainB=o.value(QStringLiteral("gainB")).toDouble(0);
        lk.cgExposure=o.value(QStringLiteral("cgExposure")).toDouble(0); lk.cgContrast=o.value(QStringLiteral("cgContrast")).toDouble(0);
        lk.cgHighlights=o.value(QStringLiteral("cgHighlights")).toDouble(0); lk.cgShadows=o.value(QStringLiteral("cgShadows")).toDouble(0);
        lk.cgWhites=o.value(QStringLiteral("cgWhites")).toDouble(0); lk.cgBlacks=o.value(QStringLiteral("cgBlacks")).toDouble(0);
        lk.cgSaturation=o.value(QStringLiteral("cgSaturation")).toDouble(0); lk.cgVibrance=o.value(QStringLiteral("cgVibrance")).toDouble(0);
        lk.cgTemperature=o.value(QStringLiteral("cgTemperature")).toDouble(0); lk.cgTint=o.value(QStringLiteral("cgTint")).toDouble(0);
        lk.cgFadedFilm=o.value(QStringLiteral("cgFadedFilm")).toDouble(0); lk.cgSharpen=o.value(QStringLiteral("cgSharpen")).toDouble(0);
        lk.cgVignette=o.value(QStringLiteral("cgVignette")).toDouble(0); lk.cgVignetteFeather=o.value(QStringLiteral("cgVignetteFeather")).toDouble(50);
        lk.cgBlend=o.value(QStringLiteral("cgBlend")).toDouble(1.0);
        lk.cgLutPath=o.value(QStringLiteral("cgLutPath")).toString();
        lk.cgLutStrength=o.value(QStringLiteral("cgLutStrength")).toDouble(1.0);
        if (!lk.name.isEmpty()) {
            bool exists = false;
            for (const auto& x : m_looks) if (x.id == lk.id) { exists = true; break; }
            if (!exists) m_looks.append(lk);
        }
    }
    refreshLooksGrid();
}

void ColorDock::saveUserLooks() {
    for (const auto& lk : m_looks) {
        if (lk.builtIn) continue;
        QJsonObject o;
        o[QStringLiteral("id")] = lk.id; o[QStringLiteral("name")] = lk.name;
        o[QStringLiteral("liftR")]=lk.liftR; o[QStringLiteral("liftG")]=lk.liftG; o[QStringLiteral("liftB")]=lk.liftB;
        o[QStringLiteral("gammaR")]=lk.gammaR; o[QStringLiteral("gammaG")]=lk.gammaG; o[QStringLiteral("gammaB")]=lk.gammaB;
        o[QStringLiteral("gainR")]=lk.gainR; o[QStringLiteral("gainG")]=lk.gainG; o[QStringLiteral("gainB")]=lk.gainB;
        o[QStringLiteral("cgExposure")]=lk.cgExposure; o[QStringLiteral("cgContrast")]=lk.cgContrast;
        o[QStringLiteral("cgHighlights")]=lk.cgHighlights; o[QStringLiteral("cgShadows")]=lk.cgShadows;
        o[QStringLiteral("cgWhites")]=lk.cgWhites; o[QStringLiteral("cgBlacks")]=lk.cgBlacks;
        o[QStringLiteral("cgSaturation")]=lk.cgSaturation; o[QStringLiteral("cgVibrance")]=lk.cgVibrance;
        o[QStringLiteral("cgTemperature")]=lk.cgTemperature; o[QStringLiteral("cgTint")]=lk.cgTint;
        o[QStringLiteral("cgFadedFilm")]=lk.cgFadedFilm; o[QStringLiteral("cgSharpen")]=lk.cgSharpen;
        o[QStringLiteral("cgVignette")]=lk.cgVignette; o[QStringLiteral("cgVignetteFeather")]=lk.cgVignetteFeather;
        o[QStringLiteral("cgBlend")]=lk.cgBlend;
        o[QStringLiteral("cgLutPath")]=lk.cgLutPath; o[QStringLiteral("cgLutStrength")]=lk.cgLutStrength;
        QFile file(QDir(looksDir()).filePath(lk.id + QStringLiteral(".json")));
        if (file.open(QIODevice::WriteOnly)) file.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    }
}

ColorDock::ColorLook ColorDock::lookFromClip(const Clip& c, const QString& name, bool builtIn) const {
    ColorLook lk;
    lk.name = name; lk.builtIn = builtIn;
    lk.liftR=c.liftR; lk.liftG=c.liftG; lk.liftB=c.liftB;
    lk.gammaR=c.gammaR; lk.gammaG=c.gammaG; lk.gammaB=c.gammaB;
    lk.gainR=c.gainR; lk.gainG=c.gainG; lk.gainB=c.gainB;
    lk.cgExposure=c.cgExposure; lk.cgContrast=c.cgContrast;
    lk.cgHighlights=c.cgHighlights; lk.cgShadows=c.cgShadows;
    lk.cgWhites=c.cgWhites; lk.cgBlacks=c.cgBlacks;
    lk.cgSaturation=c.cgSaturation; lk.cgVibrance=c.cgVibrance;
    lk.cgTemperature=c.cgTemperature; lk.cgTint=c.cgTint;
    lk.cgFadedFilm=c.cgFadedFilm; lk.cgSharpen=c.cgSharpen;
    lk.cgVignette=c.cgVignette; lk.cgVignetteFeather=c.cgVignetteFeather;
    lk.cgBlend=c.cgBlend;
    lk.cgLutPath=c.cgLutPath; lk.cgLutStrength=c.cgLutStrength;
    lk.cgMasterCurve=c.cgMasterCurve; lk.cgRCurve=c.cgRCurve; lk.cgGCurve=c.cgGCurve; lk.cgBCurve=c.cgBCurve;
    return lk;
}

Clip ColorDock::clipFromLook(const ColorDock::ColorLook& look) const {
    Clip c = m_work;
    c.liftR=look.liftR; c.liftG=look.liftG; c.liftB=look.liftB;
    c.gammaR=look.gammaR; c.gammaG=look.gammaG; c.gammaB=look.gammaB;
    c.gainR=look.gainR; c.gainG=look.gainG; c.gainB=look.gainB;
    c.cgExposure=look.cgExposure; c.cgContrast=look.cgContrast;
    c.cgHighlights=look.cgHighlights; c.cgShadows=look.cgShadows;
    c.cgWhites=look.cgWhites; c.cgBlacks=look.cgBlacks;
    c.cgSaturation=look.cgSaturation; c.cgVibrance=look.cgVibrance;
    c.cgTemperature=look.cgTemperature; c.cgTint=look.cgTint;
    c.cgFadedFilm=look.cgFadedFilm; c.cgSharpen=look.cgSharpen;
    c.cgVignette=look.cgVignette; c.cgVignetteFeather=look.cgVignetteFeather;
    c.cgBlend=look.cgBlend;
    if (!look.cgLutPath.isEmpty()) { c.cgLutPath = look.cgLutPath; c.cgLutStrength = look.cgLutStrength; }
    c.cgMasterCurve=look.cgMasterCurve; c.cgRCurve=look.cgRCurve; c.cgGCurve=look.cgGCurve; c.cgBCurve=look.cgBCurve;
    return c;
}

void ColorDock::applyLook(const ColorDock::ColorLook& look) {
    if (!m_clip) return;
    pushUndo();
    m_work = clipFromLook(look);
    readWheelsFromWork();
    applyLive();
    if (m_tabs) m_tabs->setCurrentIndex(0);
    m_status->setText(tr("Look aplicado: %1").arg(look.name));
}

void ColorDock::refreshLooksGrid() {
    if (!m_looksGrid) return;
    while (QLayoutItem* it = m_looksGrid->takeAt(0)) {
        if (it->widget()) { QWidget* w = it->widget(); m_looksGrid->removeWidget(w); w->deleteLater(); }
        delete it;
    }
    QVector<ColorDock::ColorLook> all;
    for (const auto& lk : m_builtInLooks) all.append(lk);
    for (const auto& lk : m_looks) if (!lk.builtIn) all.append(lk);
    int col = 0, row = 0;
    const int cols = 2;
    for (const auto& lk : all) {
        auto* btn = new QPushButton(lk.name, m_looksGridHost);
        btn->setMinimumHeight(36);
        btn->setToolTip(tr("Aplicar look ao clipe selecionado"));
        connect(btn, &QPushButton::clicked, this, [this, lk]() { applyLook(lk); });
        m_looksGrid->addWidget(btn, row, col);
        if (++col >= cols) { col = 0; ++row; }
    }
    m_looksGrid->addItem(new QSpacerItem(10,10,QSizePolicy::Expanding,QSizePolicy::Expanding), row, 0, 1, cols);
}
