// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/mesa/PantaloneWidget.h"
#include "ui/core/Theme.h"
#include "ui/monitor/UiDecode.h"
#include "colombina/ffmpeg/ProxyManager.h"
#include "colombina/generators.h"
#include "colombina/render/TextRender.h"

#include <QPainter>
#include <QPainterPath>
#include <QGroupBox>
#include <QPushButton>
#include <QToolButton>
#include <QSlider>
#include <QLabel>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QContextMenuEvent>
#include <QMenu>
#include <QFont>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QShortcut>
#include <QKeySequence>
#include <QScrollArea>
#include <QListWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <functional>
#include <algorithm>
#include <cmath>

#include "ui/mesa/PantalonePriv.h"

namespace {
class ClickableValLabel : public QLabel {
public:
    explicit ClickableValLabel(QWidget* parent = nullptr) : QLabel(parent) {
        setObjectName(QStringLiteral("valBadge"));
        setCursor(Qt::PointingHandCursor);
        setToolTip(QObject::tr("Clique para digitar um valor exato"));
    }
    void bindSlider(QSlider* s) { m_slider = s; }

protected:
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() != Qt::LeftButton || !m_slider) {
            QLabel::mousePressEvent(e);
            return;
        }
        auto* ed = new QLineEdit(parentWidget());
        ed->setObjectName(QStringLiteral("valEdit"));
        ed->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        ed->setGeometry(geometry().adjusted(-4, -1, 2, 1));
        ed->setText(QString::number(m_slider->value()));
        ed->selectAll();
        ed->show();
        ed->setFocus();
        QSlider* sl = m_slider;
        auto finish = [ed, sl](bool accept) {
            if (!ed) return;
            if (accept && sl) {
                QString txt = ed->text().trimmed();
                txt.remove(QLatin1Char('%'));
                txt.remove(QChar(0x00B0));
                bool ok = false;
                const int v = qRound(txt.toDouble(&ok));
                if (ok) sl->setValue(std::clamp(v, sl->minimum(), sl->maximum()));
            }
            ed->deleteLater();
        };
        QObject::connect(ed, &QLineEdit::returnPressed, ed, [finish]() { finish(true); });
        QObject::connect(ed, &QLineEdit::editingFinished, ed, [finish]() { finish(true); });
        e->accept();
    }

private:
    QSlider* m_slider = nullptr;
};
} // namespace

// Cor por propriedade — MESMA paleta do timeline (TimelinePaintClips
// drawKeyframeDiamonds): um só significado pra cada cor em todo o app
// (regra da cor, Aparencia.md §4.1). Âncora não tem keyframe no timeline
// → fica neutra; máscara ainda não existe como keyframe no timeline →
// usa o ciano do gizmo de máscara.
QColor PantaloneWidget::propColor(int prop) {
    switch (prop) {
        case P_CropL: case P_CropR: case P_CropT: case P_CropB:
            return QColor(120, 255, 140);            // Recorte (= kfCrop)
        case P_Scale:     return QColor(90, 200, 255);   // Zoom (= kfScale)
        case P_PanX:      return QColor(255, 200, 90);   // Pan X (= kfTx)
        case P_PanY:      return QColor(255, 160, 90);   // Pan Y (= kfTy)
        case P_Rotation:  return QColor(210, 150, 255);  // Ângulo (= kfRotation)
        case P_ScaleX: case P_ScaleY:
            return QColor(80, 220, 220);             // Flatt (= kfScaleX/Y)
        case P_Opacity:   return QColor(255, 255, 255);  // Opacidade (= kfOpacity)
        case P_MaskCx: case P_MaskCy: case P_MaskRx: case P_MaskRy:
        case P_MaskRot: case P_MaskFeather:
            return QColor(130, 215, 255);            // Máscara (gizmo da Mesa)
        default:          return QColor(180, 180, 180);  // Âncora — neutra
    }
}

PantaloneWidget::PantaloneWidget(QWidget* parent) : QWidget(parent) {
    // Este decoder roda SÍNCRONO no thread da UI, um quadro por chamada. O
    // ganho do VAAPI é nulo nesse uso e o device é compartilhado por processo
    // com os workers de preview — conflito que derrubava o app. Fica em
    // software; a aceleração real acontece no preview/export.
    m_decoder.setHardwareDecodeAllowed(false);
    setMinimumSize(360, 280);
    setObjectName(QStringLiteral("pantaloneRoot"));

    auto makeSlider = [this](int min, int max) {
        auto* s = new DiamondSlider(this); // handle em losango (identidade)
        s->setRange(min, max);
        s->setMinimumWidth(70);
        return s;
    };
    auto makeValLabel = [this]() -> QLabel* {
        auto* l = new ClickableValLabel(this);
        l->setMinimumWidth(42);
        l->setMaximumWidth(58);
        l->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        return l;
    };
    auto makeDiamond = [this](int prop) {
        auto* b = new QPushButton(QStringLiteral("◆"), this);
        b->setFixedSize(24, 24);
        b->setCursor(Qt::PointingHandCursor);
        b->setToolTip(tr("Alternar keyframe no playhead"));
        b->setStyleSheet(QStringLiteral(
            "QPushButton{color:%1; border:none; background:transparent; font-size:%3px;}"
            "QPushButton:hover{color:%2;}")
            .arg(themeColors().iconMuted.name(),
                 themeColors().accent.name())
            .arg(ThemeFont::lg)); // escala da casa (a)
        connect(b, &QPushButton::clicked, this, [this, prop]() { toggleKeyframe(prop); });
        m_kfDiamonds[prop] = b;
        return b;
    };
    auto makeReset = [this](int prop) {
        auto* b = new QToolButton(this);
        b->setText(QStringLiteral("↺"));
        b->setFixedSize(24, 24);
        b->setCursor(Qt::PointingHandCursor);
        b->setToolTip(tr("Redefinir esta propriedade"));
        b->setStyleSheet(QStringLiteral(
            "QToolButton{color:%1; border:none; background:transparent; font-size:%3px;}"
            "QToolButton:hover{color:%2;}")
            .arg(themeColors().iconMuted.name(),
                 themeColors().accent.name())
            .arg(ThemeFont::lg)); // escala da casa (a)
        m_resetBtns[prop] = b;
        return b;
    };

    m_cropL = makeSlider(0, kCropMax);
    m_cropR = makeSlider(0, kCropMax);
    m_cropT = makeSlider(0, kCropMax);
    m_cropB = makeSlider(0, kCropMax);
    m_scale = makeSlider((int)(kMinScale * 100.0), (int)(kMaxScale * 100.0));
    m_scale->setValue(100);
    m_panX = makeSlider(-kPanMax, kPanMax);
    m_panY = makeSlider(-kPanMax, kPanMax);
    m_rotation = makeSlider(-kRotMax, kRotMax);
    m_scaleX = makeSlider(kMinStretch, kMaxStretch);
    m_scaleX->setValue((int)std::lround(kStretchCenter * 100.0));
    m_scaleY = makeSlider(kMinStretch, kMaxStretch);
    m_scaleY->setValue((int)std::lround(kStretchCenter * 100.0));
    m_anchorX = makeSlider(-100, 100);
    m_anchorY = makeSlider(-100, 100);
    m_opacity = makeSlider(0, 100);
    m_opacity->setValue(100);

    m_cropLVal = makeValLabel();
    m_cropRVal = makeValLabel();
    m_cropTVal = makeValLabel();
    m_cropBVal = makeValLabel();
    m_scaleVal = makeValLabel();
    m_panXVal = makeValLabel();
    m_panYVal = makeValLabel();
    m_rotationVal = makeValLabel();
    m_scaleXVal = makeValLabel();
    m_scaleYVal = makeValLabel();
    m_anchorXVal = makeValLabel();
    m_anchorYVal = makeValLabel();
    m_opacityVal = makeValLabel();

    auto addValRow = [&](QGridLayout* g, int r, const QString& label,
                         QSlider* s, QLabel* v, int prop) {
        if (auto* cv = static_cast<ClickableValLabel*>(v))
            cv->bindSlider(s);
        auto* lab = new QLabel(label, this);
        lab->setMinimumWidth(54);
        lab->setMaximumWidth(96);
        lab->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        lab->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        g->addWidget(lab, r, 0);
        g->addWidget(s, r, 1);
        g->addWidget(v, r, 2);
        g->addWidget(makeReset(prop), r, 3);
        g->addWidget(makeDiamond(prop), r, 4);
        // Handle do losango na cor da propriedade (mesma paleta do timeline).
        static_cast<DiamondSlider*>(s)->m_propColor = propColor(prop);
    };

    auto makeSection = [this](const QString& title) {
        CollapsibleSection sec;
        sec.container = new QWidget(this);
        auto* v = new QVBoxLayout(sec.container);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(1);
        sec.header = new QToolButton(sec.container);
        sec.header->setObjectName(QStringLiteral("sectionHeader"));
        sec.header->setText(title);
        sec.header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        sec.header->setArrowType(Qt::DownArrow);
        sec.header->setCheckable(true);
        sec.header->setChecked(true);
        sec.header->setAutoRaise(true);
        sec.header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        sec.body = new QWidget(sec.container);
        sec.grid = new QGridLayout(sec.body);
        sec.grid->setSpacing(4);
        sec.grid->setContentsMargins(14, 4, 14, 8);
        sec.grid->setColumnStretch(1, 1);
        v->addWidget(sec.header);
        v->addWidget(sec.body);
        connect(sec.header, &QToolButton::toggled, this, [sec](bool on) {
            sec.body->setVisible(on);
            sec.header->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
        });
        return sec;
    };

    CollapsibleSection cropSec = makeSection(tr("Recorte"));
    addValRow(cropSec.grid, 0, tr("Esquerda:"), m_cropL, m_cropLVal, P_CropL);
    addValRow(cropSec.grid, 1, tr("Direita:"), m_cropR, m_cropRVal, P_CropR);
    addValRow(cropSec.grid, 2, tr("Topo:"), m_cropT, m_cropTVal, P_CropT);
    addValRow(cropSec.grid, 3, tr("Base:"), m_cropB, m_cropBVal, P_CropB);

    CollapsibleSection moveSec = makeSection(tr("Zoom e Posição"));
    addValRow(moveSec.grid, 0, tr("Zoom:"), m_scale, m_scaleVal, P_Scale);
    addValRow(moveSec.grid, 1, tr("Pan X:"), m_panX, m_panXVal, P_PanX);
    addValRow(moveSec.grid, 2, tr("Pan Y:"), m_panY, m_panYVal, P_PanY);

    CollapsibleSection rotSec = makeSection(tr("Transformação"));
    addValRow(rotSec.grid, 0, tr("Ângulo:"), m_rotation, m_rotationVal, P_Rotation);
    addValRow(rotSec.grid, 1, tr("Flatt X:"), m_scaleX, m_scaleXVal, P_ScaleX);
    addValRow(rotSec.grid, 2, tr("Flatt Y:"), m_scaleY, m_scaleYVal, P_ScaleY);
    addValRow(rotSec.grid, 3, tr("Âncora X:"), m_anchorX, m_anchorXVal, P_AnchorX);
    addValRow(rotSec.grid, 4, tr("Âncora Y:"), m_anchorY, m_anchorYVal, P_AnchorY);
    // Opacidade do clipe (0..100%) — Clip::opacity/kfOpacity; idéia do
    // PR #10 de Gumduckk, reaplicada na árvore atual.
    addValRow(rotSec.grid, 5, tr("Opacidade:"), m_opacity, m_opacityVal, P_Opacity);

    // ── Máscaras (retângulo/elipse) ────────────────────────────────────
    // A máscara fica ancorada ao quadro (0..1) e aparece como gizmo no
    // viewfinder, ao lado do box de recorte — o mesmo modelo Mask/preview.
    CollapsibleSection maskSec = makeSection(tr("Máscaras"));
    m_maskList = new QListWidget(maskSec.body);
    m_maskList->setFixedHeight(64);
    // Viewport da lista: o background via QSS NÃO alcança a viewport do
    // QAbstractScrollArea — ela pinta o QPalette::Base, que sem paleta
    // global escura = branco padrão (a "caixa branca" do dono,19/12).
    // Fix via PALETA (garantido por código); as regras QSS seguem como
    // redundância para o frame/itens.
    {
        QPalette pal = m_maskList->palette();
        pal.setColor(QPalette::Base, themeColors().trackBg);
        pal.setColor(QPalette::AlternateBase, themeColors().trackBg);
        pal.setColor(QPalette::Text, themeColors().iconNormal);
        pal.setColor(QPalette::Highlight, themeColors().accent);
        pal.setColor(QPalette::HighlightedText, QColor(Qt::white));
        m_maskList->setPalette(pal);
        m_maskList->viewport()->setPalette(pal);
        m_maskList->viewport()->setAutoFillBackground(true);
    }
    m_maskList->setToolTip(tr("Máscaras do clipe. A selecionada vira gizmo "
                              "editável no viewfinder."));
    maskSec.grid->addWidget(m_maskList, 0, 0, 1, 5);

    auto* addRectBtn = new QPushButton(tr("+ Retângulo"), maskSec.body);
    auto* addEllBtn = new QPushButton(tr("+ Elipse"), maskSec.body);
    m_maskDelBtn = new QToolButton(maskSec.body);
    m_maskDelBtn->setText(QStringLiteral("Remover"));
    m_maskDelBtn->setToolTip(tr("Remover a máscara selecionada"));
    auto* maskBtns = new QHBoxLayout;
    maskBtns->setSpacing(4);
    maskBtns->addWidget(addRectBtn);
    maskBtns->addWidget(addEllBtn);
    maskBtns->addStretch(1);
    maskBtns->addWidget(m_maskDelBtn);
    maskSec.grid->addLayout(maskBtns, 1, 0, 1, 5);

    m_maskEnabled = new QCheckBox(tr("Habilitada"), maskSec.body);
    m_maskInvert = new QCheckBox(tr("Inverter"), maskSec.body);
    auto* maskFlags = new QHBoxLayout;
    maskFlags->setSpacing(8);
    maskFlags->addWidget(m_maskEnabled);
    maskFlags->addWidget(m_maskInvert);
    maskFlags->addStretch(1);
    maskSec.grid->addLayout(maskFlags, 2, 0, 1, 5);

    auto* feLab = new QLabel(tr("Suavidade:"), maskSec.body);
    feLab->setMinimumWidth(54);
    m_maskFeather = new DiamondSlider(maskSec.body);
    static_cast<DiamondSlider*>(m_maskFeather)->m_propColor = propColor(P_MaskFeather);
    m_maskFeather->setRange(0, 25); // 0..0.25 (fração do quadro)
    m_maskFeather->setMinimumWidth(70);
    m_maskFeatherVal = makeValLabel();
    auto* feRow = new QHBoxLayout;
    feRow->addWidget(feLab);
    feRow->addWidget(m_maskFeather, 1);
    feRow->addWidget(m_maskFeatherVal);
    maskSec.grid->addLayout(feRow, 3, 0, 1, 5);

    // Keyframes da máscara: um losango por propriedade (centro, tamanho,
    // rotação, suavidade), estilo AE/DaVinci. Com "● Auto" ligado, arrastar o
    // gizmo grava sozinho — o losango serve pra ligar/desligar na mão.
    auto* kfMaskRow = new QHBoxLayout;
    kfMaskRow->setSpacing(2);
    kfMaskRow->addWidget(new QLabel(tr("Keyframes:"), maskSec.body));
    auto addMaskKf = [&](int prop, const QString& tip) {
        QPushButton* b = makeDiamond(prop);
        b->setToolTip(tip);
        b->setFixedSize(20, 20);
        kfMaskRow->addWidget(b);
    };
    addMaskKf(P_MaskCx, tr("Keyframe: centro X"));
    addMaskKf(P_MaskCy, tr("Keyframe: centro Y"));
    addMaskKf(P_MaskRx, tr("Keyframe: largura"));
    addMaskKf(P_MaskRy, tr("Keyframe: altura"));
    addMaskKf(P_MaskRot, tr("Keyframe: rotação"));
    addMaskKf(P_MaskFeather, tr("Keyframe: suavidade"));
    kfMaskRow->addStretch(1);
    maskSec.grid->addLayout(kfMaskRow, 4, 0, 1, 5);

    connect(m_maskList, &QListWidget::currentRowChanged, this, [this](int row) {
        m_maskSel = row;
        syncMaskControls();
        m_view->update();
    });
    connect(addRectBtn, &QPushButton::clicked, this,
            [this]() { addMask(QStringLiteral("rect")); });
    connect(addEllBtn, &QPushButton::clicked, this,
            [this]() { addMask(QStringLiteral("ellipse")); });
    connect(m_maskDelBtn, &QToolButton::clicked, this,
            [this]() { removeSelectedMask(); });
    connect(m_maskEnabled, &QCheckBox::toggled, this, [this](bool on) {
        Clip* c = activeClip();
        if (!c || m_maskSel < 0 || m_maskSel >= c->masks.size()) return;
        emitChange();
        c->masks[m_maskSel].enabled = on;
        refreshMaskList();
        m_view->update();
    });
    connect(m_maskInvert, &QCheckBox::toggled, this, [this](bool on) {
        Clip* c = activeClip();
        if (!c || m_maskSel < 0 || m_maskSel >= c->masks.size()) return;
        emitChange();
        c->masks[m_maskSel].invert = on;
        m_view->update();
    });
    connect(m_maskFeather, &QSlider::sliderReleased, this,
            [this]() { m_undoPushed = false; });
    connect(m_maskFeather, &QSlider::valueChanged, this, [this](int v) {
        Clip* c = activeClip();
        if (!c || m_maskSel < 0 || m_maskSel >= c->masks.size()) return;
        emitChange();
        c->masks[m_maskSel].feather = v / 100.0;
        if (m_maskFeatherVal)
            m_maskFeatherVal->setText(QString::number(v / 100.0, 'f', 2));
        if (m_kfAuto && m_kfAuto->isChecked()) {
            writeKeyframe(P_MaskFeather, v / 100.0);
            refreshDiamonds();
        }
        m_view->update();
    });

    // Conecta sliders → commitSlider; os labels de valor são atualizados junto.
    auto connectSlider = [&](QSlider* s, int prop, std::function<double()> toBase) {
        connect(s, &QSlider::sliderReleased, this, [this]() { m_undoPushed = false; });
        connect(s, &QSlider::valueChanged, this, [this, s, prop, toBase]() {
            Clip* c = activeClip();
            if (!c) return;
            commitSlider(prop, toBase());
            updateValueLabels();
            m_view->update();
        });
    };

    connectSlider(m_cropL, P_CropL, [this]() { return m_cropL->value() / 10000.0; });
    connectSlider(m_cropR, P_CropR, [this]() { return m_cropR->value() / 10000.0; });
    connectSlider(m_cropT, P_CropT, [this]() { return m_cropT->value() / 10000.0; });
    connectSlider(m_cropB, P_CropB, [this]() { return m_cropB->value() / 10000.0; });
    connectSlider(m_scale, P_Scale, [this]() { return m_scale->value() / 100.0; });
    connectSlider(m_panX, P_PanX, [this]() {
        const double W = m_project ? m_project->width : 1920.0;
        return m_panX->value() / 100.0 * W;
    });
    connectSlider(m_panY, P_PanY, [this]() {
        const double H = m_project ? m_project->height : 1080.0;
        return m_panY->value() / 100.0 * H;
    });
    connectSlider(m_rotation, P_Rotation, [this]() {
        return (double)m_rotation->value();
    });
    connectSlider(m_scaleX, P_ScaleX, [this]() { return m_scaleX->value() / 100.0; });
    connectSlider(m_scaleY, P_ScaleY, [this]() { return m_scaleY->value() / 100.0; });
    connectSlider(m_anchorX, P_AnchorX, [this]() {
        return m_anchorX->value() / 100.0;
    });
    connectSlider(m_anchorY, P_AnchorY, [this]() {
        return m_anchorY->value() / 100.0;
    });
    connectSlider(m_opacity, P_Opacity, [this]() {
        return m_opacity->value() / 100.0;
    });

    // Conecta botões de reset por propriedade.
    auto connectReset = [this](int prop, QSlider* s, double defVal,
                               std::function<void(Clip*)> resetFn) {
        if (QToolButton* btn = m_resetBtns.value(prop)) {
            connect(btn, &QToolButton::clicked, this, [this, prop, s, defVal, resetFn]() {
                Clip* c = activeClip();
                if (!c) return;
                if (!m_undoPushed) { emit editStart(); m_undoPushed = true; }
                resetFn(c);
                QSignalBlocker bs(s);
                s->setValue((int)std::lround(defVal * 100.0));
                if (m_kfAuto && m_kfAuto->isChecked())
                    writeKeyframe(prop, defVal);
                emit modified();
                refreshDiamonds();
                updateValueLabels();
                m_view->update();
            });
        }
    };
    connectReset(P_CropL, m_cropL, 0.0, [](Clip* c) { c->cropL = 0.0; c->kfCropL.clear(); });
    connectReset(P_CropR, m_cropR, 0.0, [](Clip* c) { c->cropR = 0.0; c->kfCropR.clear(); });
    connectReset(P_CropT, m_cropT, 0.0, [](Clip* c) { c->cropT = 0.0; c->kfCropT.clear(); });
    connectReset(P_CropB, m_cropB, 0.0, [](Clip* c) { c->cropB = 0.0; c->kfCropB.clear(); });
    connectReset(P_Scale, m_scale, 1.0, [](Clip* c) { c->scale = 1.0; c->kfScale.clear(); });
    connectReset(P_PanX, m_panX, 0.0, [](Clip* c) { c->tx = 0.0; c->kfTx.clear(); });
    connectReset(P_PanY, m_panY, 0.0, [](Clip* c) { c->ty = 0.0; c->kfTy.clear(); });
    connectReset(P_Rotation, m_rotation, 0.0, [](Clip* c) { c->rotation = 0.0; c->kfRotation.clear(); });
    connectReset(P_ScaleX, m_scaleX, 1.0, [](Clip* c) { c->scaleX = 1.0; c->kfScaleX.clear(); });
    connectReset(P_ScaleY, m_scaleY, 1.0, [](Clip* c) { c->scaleY = 1.0; c->kfScaleY.clear(); });
    connectReset(P_AnchorX, m_anchorX, 0.0, [](Clip* c) { c->anchorX = 0.0; c->kfAnchorX.clear(); });
    connectReset(P_AnchorY, m_anchorY, 0.0, [](Clip* c) { c->anchorY = 0.0; c->kfAnchorY.clear(); });
    connectReset(P_Opacity, m_opacity, 1.0, [](Clip* c) { c->opacity = 1.0; c->kfOpacity.clear(); });

    auto* resetBtn = new QPushButton(tr("Redefinir Tudo"), this);
    resetBtn->setMinimumHeight(22);
    resetBtn->setToolTip(tr("Zera recorte, zoom, posição, rotação, achatamento, "
                            "âncora e opacidade do clipe"));
    connect(resetBtn, &QPushButton::clicked, this, [this]() {
        QSignalBlocker b1(m_cropL), b2(m_cropR), b3(m_cropT), b4(m_cropB),
                       b5(m_scale), b6(m_panX), b7(m_panY), b8(m_rotation),
                       b9(m_scaleX), b10(m_scaleY), b11(m_anchorX), b12(m_anchorY),
                       b13(m_opacity);
        m_cropL->setValue(0); m_cropR->setValue(0);
        m_cropT->setValue(0); m_cropB->setValue(0);
        m_scale->setValue(100); m_panX->setValue(0); m_panY->setValue(0);
        m_rotation->setValue(0);
        m_scaleX->setValue((int)std::lround(kStretchCenter * 100.0));
        m_scaleY->setValue((int)std::lround(kStretchCenter * 100.0));
        m_anchorX->setValue(0); m_anchorY->setValue(0);
        m_opacity->setValue(100);
        updateValueLabels();
        Clip* c = activeClip();
        if (c) {
            c->kfCropL.clear(); c->kfCropR.clear();
            c->kfCropT.clear(); c->kfCropB.clear();
            c->cropL = c->cropR = c->cropT = c->cropB = 0.0;
            c->kfScale.clear();
            c->scale = 1.0;
            c->kfTx.clear(); c->kfTy.clear();
            c->tx = c->ty = 0.0;
            c->kfRotation.clear();
            c->rotation = 0.0;
            c->kfScaleX.clear(); c->kfScaleY.clear();
            c->scaleX = c->scaleY = 1.0;
            c->kfAnchorX.clear(); c->kfAnchorY.clear();
            c->anchorX = c->anchorY = 0.0;
            c->kfOpacity.clear();
            c->opacity = 1.0;
        }
        m_undoPushed = false;
        if (c && c->isText) loadFrame();
        m_view->update();
        if (c) emitChange();
    });

    auto* kfBar = new QHBoxLayout;
    kfBar->setSpacing(4);
    auto* prevKf = new QPushButton(tr("◀"), this);
    prevKf->setFixedSize(26, 24);
    prevKf->setToolTip(tr("Keyframe anterior"));
    connect(prevKf, &QPushButton::clicked, this, [this]() { gotoKeyframe(-1); });
    auto* nextKf = new QPushButton(tr("▶"), this);
    nextKf->setFixedSize(26, 24);
    nextKf->setToolTip(tr("Próximo keyframe"));
    connect(nextKf, &QPushButton::clicked, this, [this]() { gotoKeyframe(1); });
    m_kfAuto = new QPushButton(tr("● Auto"), this);
    m_kfAuto->setCheckable(true);
    m_kfAuto->setChecked(true);
    m_kfAuto->setToolTip(tr("Auto-keyframe: alterar um valor cria/atualiza o "
                            "keyframe no playhead"));
    kfBar->addWidget(prevKf);
    kfBar->addWidget(nextKf);
    kfBar->addStretch(1);
    kfBar->addWidget(m_kfAuto);

    m_view = new Viewport(this);
    // Piso do viewer (P1): prioridade ao CONTEÚDO — sem isso, com a
    // sidebar no piso de262, uma dock estreita podia espremer o viewport
    // até sumir. Piso de140 +262 sidebar +16 toggle +10 margens = a dock
    // para em ~438 px, com os dois painéis visíveis.
    m_view->setMinimumWidth(140);
    m_strip = new KeyframeStrip(this);
    m_strip->setToolTip(tr("Arraste um keyframe para a esquerda/direita para "
                           "mover sua posição no tempo"));

    // ── Malha (resolução da grade) ─────────────────────────────────────
    CollapsibleSection meshSec = makeSection(tr("Malha"));
    auto* resLab = new QLabel(tr("Grade:"), meshSec.body);
    m_meshRes = new QComboBox(meshSec.body);
    for (const char* r : { "2×2", "3×2", "3×3", "4×4", "5×5" })
        m_meshRes->addItem(QString::fromUtf8(r));
    auto* resRow = new QHBoxLayout;
    resRow->addWidget(resLab);
    resRow->addWidget(m_meshRes, 1);
    meshSec.grid->addLayout(resRow, 0, 0, 1, 5);
    auto* meshReset = new QPushButton(tr("Redefinir malha"), meshSec.body);
    meshSec.grid->addWidget(meshReset, 1, 0, 1, 5);
    connect(m_meshRes, &QComboBox::currentTextChanged, this, [this](const QString& t) {
        Clip* c = activeClip();
        if (!c) return;
        int cols = 3, rows = 3;
        if (t == QLatin1String("2×2")) { cols = 2; rows = 2; }
        else if (t == QLatin1String("3×2")) { cols = 3; rows = 2; }
        else if (t == QLatin1String("3×3")) { cols = 3; rows = 3; }
        else if (t == QLatin1String("4×4")) { cols = 4; rows = 4; }
        else if (t == QLatin1String("5×5")) { cols = 5; rows = 5; }
        emitChange();
        c->enableDefaultMesh(cols, rows);
        m_meshDrag = -1;
        m_view->update();
    });
    connect(meshReset, &QPushButton::clicked, this, [this]() {
        Clip* c = activeClip();
        if (!c) return;
        emitChange();
        c->enableDefaultMesh(c->meshCols, c->meshRows);
        m_meshDrag = -1;
        m_view->update();
    });

    // ── Barra lateral (recortável): ajuste fino numérico ──────────────
    // Fica estreita à direita; o viewer domina. Pode ser recolhida pelo » .
    auto* sidebar = new QWidget(this);
    auto* sbLay = new QVBoxLayout(sidebar);
    sbLay->setContentsMargins(0, 0, 0, 0);
    sbLay->setSpacing(4);
    sbLay->addWidget(cropSec.container);
    sbLay->addWidget(moveSec.container);
    sbLay->addWidget(rotSec.container);
    sbLay->addWidget(meshSec.container);
    sbLay->addWidget(resetBtn);
    sbLay->addStretch(1);

    m_secCrop = cropSec.container;
    m_secMove = moveSec.container;
    m_secRot = rotSec.container;
    m_secMesh = meshSec.container;

    auto* scroll = new QScrollArea(this);
    scroll->setWidget(sidebar);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // P1: piso = largura do PROJETO das seções (o mesmo do teto maxW262) —
    // com min0 a sidebar sumia sozinha em dock estreita (as seções de
    // recorte/mover/girar/malha ficavam invisíveis sem o usuário pedir).
    // O recorte deliberado continua sendo o botão ».
    scroll->setMinimumWidth(262);
    scroll->setMaximumWidth(262);

    auto* sbToggle = new QToolButton(this);
    sbToggle->setText(QStringLiteral("»"));
    sbToggle->setToolTip(tr("Recolher/ampliar painel de propriedades"));
    sbToggle->setCheckable(true);
    sbToggle->setAutoRaise(true);
    sbToggle->setFixedSize(16, 26);
    connect(sbToggle, &QToolButton::toggled, this, [scroll, sbToggle](bool collapsed) {
        scroll->setVisible(!collapsed);
        sbToggle->setText(collapsed ? QStringLiteral("«") : QStringLiteral("»"));
    });

    // Topo: o viewer domina; sidebar estreita à direita.
    auto* top = new QWidget(this);
    auto* topLay = new QHBoxLayout(top);
    topLay->setContentsMargins(0, 0, 0, 0);
    topLay->setSpacing(4);
    topLay->addWidget(m_view, 1);
    topLay->addWidget(sbToggle, 0, Qt::AlignTop);
    topLay->addWidget(scroll, 0);

    // ── Faixa inferior: máscaras (esq) | keyframes/timeline (dir) ─────
    auto* bottom = new QWidget(this);
    auto* botLay = new QHBoxLayout(bottom);
    botLay->setContentsMargins(0, 0, 0, 0);
    botLay->setSpacing(8);
    maskSec.container->setMaximumWidth(230); // máscara compacta; timeline domina
    botLay->addWidget(maskSec.container, 1);
    auto* tlCol = new QVBoxLayout;
    tlCol->setContentsMargins(0, 0, 0, 0);
    tlCol->setSpacing(4);
    tlCol->addLayout(kfBar);
    tlCol->addWidget(m_strip, 1);
    botLay->addLayout(tlCol, 5);

    // ── Barra de modos do viewer ──────────────────────────────────────
    auto* modeWrap = new QFrame(this);
    modeWrap->setObjectName(QStringLiteral("modeBarWrap"));
    auto* modeBar = new QHBoxLayout(modeWrap);
    modeBar->setContentsMargins(3, 3, 3, 3);
    modeBar->setSpacing(4);
    auto makeMode = [&](const QString& label, ViewMode m, const QString& tip) {
        auto* b = new QToolButton(modeWrap);
        b->setText(label);
        b->setCheckable(true);
        b->setToolTip(tip);
        b->setAutoRaise(true);
        b->setObjectName(QStringLiteral("modeBtn"));
        connect(b, &QToolButton::clicked, this, [this, m]() { setViewMode(m); });
        m_modeBtns[(int)m] = b;
        modeBar->addWidget(b);
    };
    makeMode(tr("Recortar"), ModeCrop, tr("Só as alças de recorte"));
    makeMode(tr("Transformar"), ModeTransform,
             tr("Zoom, posição, rotação e âncora"));
    makeMode(tr("Janelas"), ModeMask, tr("Máscaras/janelas do clipe"));
    makeMode(tr("Malha"), ModeMesh, tr("Malha 3×3 para espremer/esticar a mídia"));

    auto* modeRow = new QHBoxLayout;
    modeRow->setContentsMargins(0, 0, 0, 0);
    modeRow->addWidget(modeWrap);
    modeRow->addStretch(1);

    // P3 — zoom rápido: "100%" (pixel nativo) e "Ajustar" (conter no
    // quadro). O zoom deste painel é a ESCALA do clipe (a roda já mexe
    // nela — estilo Vegas Pan/Crop), então os dois botões passam por
    // applyZoomTo: undo, labels e repaint vêm prontos.
    auto* zoom100Btn = new QToolButton(this);
    zoom100Btn->setText(QStringLiteral("100%")); // neutro, sem tr
    zoom100Btn->setAutoRaise(true);
    zoom100Btn->setToolTip(tr("Zoom natural — 100% dos pixels da mídia"));
    connect(zoom100Btn, &QToolButton::clicked, this, [this]() {
        if (m_frame.isNull()) return;
        const int w0 = m_frame.width(), h0 = m_frame.height();
        const double W = m_project ? m_project->width : 1920.0;
        const double H = m_project ? m_project->height : 1080.0;
        const double tx = m_panX->value() / 100.0 * W;
        const double ty = m_panY->value() / 100.0 * H;
        QRectF cropS, outS;
        computeView(m_scale->value() / 100.0, tx, ty, w0, h0, &cropS, &outS);
        // ks atual = W/outS; base k = ks/sNew; alvo ks=1 → sNew = sNew/ks.
        const double ks = W / std::max(1.0, outS.width());
        const double sNew = (m_scale->value() / 100.0) / std::max(1e-9, ks);
        applyZoomTo(std::clamp(sNew, kMinScale, kMaxScale), outS.center());
    });
    auto* fitBtn = new QToolButton(this);
    fitBtn->setText(tr("Ajustar"));
    fitBtn->setAutoRaise(true);
    fitBtn->setToolTip(tr("Ajustar a imagem ao quadro (conter, sem cortar)"));
    connect(fitBtn, &QToolButton::clicked, this, [this]() {
        if (m_frame.isNull()) return;
        const int w0 = m_frame.width(), h0 = m_frame.height();
        const double W = m_project ? m_project->width : 1920.0;
        const double H = m_project ? m_project->height : 1080.0;
        const double tx = m_panX->value() / 100.0 * W;
        const double ty = m_panY->value() / 100.0 * H;
        QRectF cropS, outS;
        computeView(m_scale->value() / 100.0, tx, ty, w0, h0, &cropS, &outS);
        applyZoomTo(1.0, outS.center()); // base k = conter no quadro
    });
    modeRow->addSpacing(8);
    modeRow->addWidget(zoom100Btn);
    modeRow->addWidget(fitBtn);

    // Raiz: vertical [ modos | viewer/sidebar | máscaras/timeline ].
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(8, 8, 8, 8); // respiro da janela (escala4/8)
    lay->setSpacing(8);
    lay->addLayout(modeRow);
    lay->addWidget(top, 1);
    lay->addWidget(bottom, 0);

    // Atalhos de teclado (setas para ajustar valores).
    const auto& tc = themeColors();
    setStyleSheet(QStringLiteral(
        "#pantaloneRoot{background:%1;}"
        "QScrollArea{background:%1; border:none;}"
        "QScrollArea > QWidget{background:%1;}"
        "QScrollArea > QWidget > QWidget{background:%1;}"

        "QFrame#modeBarWrap{background:%11; border:1px solid %2; border-radius:5px;}"
        "QToolButton#modeBtn{padding:3px 11px; border-radius:4px; color:%6; font-weight:bold;}"
        "QToolButton#modeBtn:hover{background:%7; color:%4;}"
        "QToolButton#modeBtn:checked{background:%5; color:%4;}"

        "QToolButton#sectionHeader{background:rgba(255,255,255,8); border:1px solid %2;"
        " border-radius:4px; color:%3; font-weight:bold;"
        " font-size:%12px; padding:5px 8px; text-align:left;}"
        "QToolButton#sectionHeader:hover{color:%4; border-color:%5;}"
        "QToolButton#sectionHeader:checked{color:%4;}"

        "QPushButton{border:1px solid %2; background:%11; color:%6;"
        " border-radius:3px; padding:3px 8px; font-size:%13px;}"
        "QPushButton:hover{background:%7; color:%4; border-color:%5;}"
        "QPushButton:pressed{background:%8;}"
        "QPushButton:checked{background:%5; color:%4; border-color:%5;}"

        "QToolButton{border:none; background:transparent; color:%6;"
        " border-radius:3px; padding:2px 6px; font-size:%13px;}"
        "QToolButton:hover{background:%7; color:%4;}"
        "QToolButton:pressed{background:%8;}"
        "QToolButton:checked{color:%5;}"

        "QListWidget{background:%11; border:1px solid %2; border-radius:4px;}"
        // Viewport do QListWidget: sem esta regra ele fica BRANCO (cai no
        // QPalette::Base) — o mesmo gotcha já coberto para QScrollArea.
        // ATENÇÃO: estas regras também REPÕEM os marcadores %9/%10 que a
        // regra do handle deixou de usar — sem eles, o .arg() encadeado de
        //11 posições desloca e o9º valor (branco) cai em %11 → TODOS os
        // fundos %11 (botões, lista, inputs) viram brancos (bug19/12).
        "QListWidget > QWidget{background:%11;}"
        "QListWidget::item{color:%9; background:transparent;}"
        "QListWidget::item:selected{background:%5; color:%10;}"
        "QLabel#valBadge{color:%3; border-radius:3px; padding:1px 4px;}"
        "QLabel#valBadge:hover{background:%7; color:%4;}"
        "QLineEdit#valEdit{background:%11; color:%4; border:1px solid %5;"
        " border-radius:3px; padding:0px 3px; font-size:%13px;}"

        // Linhas mais fininhas (dono,19/12): groove3→2 px; handle
        // transparente — o losango é pintado pela subclasse DiamondSlider.
        "QSlider::groove:horizontal{height:2px; background:%2; border-radius:1px;}"
        "QSlider::sub-page:horizontal{background:%5; border-radius:1px;}"
        "QSlider::handle:horizontal{width:12px; height:12px; margin:-5px 0;"
        " background:transparent; border:none;}"
        "QLabel{color:%6; font-size:%13px;}")
        .arg(tc.pantaloneBg.name(),       // %1 fundo do painel
             tc.trackBorder.name(),     // %2 divisor / groove
             tc.text.name(),            // %3 título da seção / valor
             QColor(Qt::white).name(),  // %4 hover / ativo
             tc.accent.name(),          // %5 destaque / preenchimento
             tc.iconNormal.name(),      // %6 labels / botões
             tc.btnHover.name(),        // %7 hover de botão
             tc.trackLabelBg.name(),    // %8 pressed
             QColor(Qt::white).name(),  // %9 alça do slider
             tc.spinText.name(),        // %10 alça hover
             tc.trackBg.name())               // %11 fundo escuro de inputs/cards
            .arg(ThemeFont::lg)                // %12 títulos de seção (escala da casa)
            .arg(ThemeFont::md));              // %13 corpo/base

    refreshDiamonds();
    setViewMode(m_mode); // sincroniza o estado dos botões de modo
    m_strip->update();
    m_view->update();
}

