// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/dialogs/TextEditorDialog.h"

#include "colombina/render/TextRender.h"
#include "ui/core/Theme.h"

#include <QPlainTextEdit>
#include <QFontComboBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QSlider>
#include <QPushButton>
#include <QLabel>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QTabWidget>
#include <QFrame>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QPainter>
#include <QTimer>
#include <QFont>
#include <QEvent>
#include <QSizePolicy>
#include <cmath>
#include <functional>

namespace {

// % da altura do quadro quando o estilo não define tamanho (h/18) — o mesmo
// default de textrender::layout.
constexpr double kDefaultSizePct = 100.0 / 18.0;

// Ordem VISUAL dos botões de alinhamento [Esquerda, Centro, Direita] × o
// valor gravado em TextStyle::textAlign (0 = centro, 1 = esquerda, 2 =
// direita — ordem do MODELO, que não é a da UI).
constexpr int kAlignBtnValue[3] = {1, 0, 2};

// ── Swatch de cor ──────────────────────────────────────────────────────────
// Xadrez por baixo da cor: o ALFA fica visível no próprio swatch (antes ele
// só aparecia no tooltip e o fundo tinha um slider de opacidade paralelo).
// Widget puro (sem Q_OBJECT): o clique e o seletor moram no formulário.
class SwatchButton : public QPushButton {
public:
    explicit SwatchButton(const QColor& c, QWidget* parent = nullptr)
        : QPushButton(parent), m_color(c) {
        setFixedSize(34, 24);
        setCursor(Qt::PointingHandCursor);
        syncTip();
    }
    void setColor(const QColor& c) {
        m_color = c;
        syncTip();
        update();
    }
    QColor color() const { return m_color; }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRect r = rect().adjusted(1, 1, -1, -1);
        const int s = 6;
        p.save();
        p.setClipRect(r);
        for (int y = r.top(); y <= r.bottom(); y += s)
            for (int x = r.left(); x <= r.right(); x += s) {
                const bool light = (((x - r.left()) / s) + ((y - r.top()) / s)) % 2 == 0;
                p.fillRect(QRect(x, y, s, s),
                           light ? QColor(176, 176, 176) : QColor(128, 128, 128));
            }
        p.fillRect(r, m_color);
        p.restore();
        const auto& tc = themeColors();
        p.setPen(hasFocus() ? tc.accent : tc.inputBorder);
        p.drawRoundedRect(r, 3, 3);
    }

private:
    void syncTip() { setToolTip(m_color.name(QColor::HexArgb)); }
    QColor m_color;
};

} // namespace

// ── Prévia do texto sobre o quadro ─────────────────────────────────────────
// Desenha com o MESMO motor do preview/export (textrender) no aspecto do
// projeto (letterbox) — o que se vê aqui é o que sai no frame. Antes a
// prévia tinha paintEvent próprio: wrap diferente, contorno ~2× mais grosso
// e fundo arredondado, tudo divergente do render.
class TextPreview : public QWidget {
public:
    explicit TextPreview(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumHeight(72);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    }

    void setStyle(const TextStyle& s) { m_style = s; update(); }

    void setProjectSize(int w, int h) {
        w = qMax(1, w);
        h = qMax(1, h);
        if (w == m_w && h == m_h) return;
        m_w = w;
        m_h = h;
        updateGeometry();
        update();
    }

    // Altura segue o aspecto do projeto (16:9 etc.) em vez de altura fixa.
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override { return qRound(double(w) * m_h / m_w); }
    QSize sizeHint() const override { return QSize(320, heightForWidth(320)); }

protected:
    void paintEvent(QPaintEvent*) override {
        const auto& tc = themeColors();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::TextAntialiasing, true);

        p.fillRect(rect(), tc.monitorBg);
        const QRectF canvas = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.fillRect(canvas, tc.canvasBg);

        // Grade de terços de referência (leve, só sobre o canvas).
        QColor grid = tc.canvasBorder;
        grid.setAlpha(90);
        p.setPen(grid);
        for (int i = 1; i <= 2; ++i) {
            p.drawLine(QPointF(canvas.left() + canvas.width() * i / 3.0, canvas.top()),
                       QPointF(canvas.left() + canvas.width() * i / 3.0, canvas.bottom()));
            p.drawLine(QPointF(canvas.left(), canvas.top() + canvas.height() * i / 3.0),
                       QPointF(canvas.right(), canvas.top() + canvas.height() * i / 3.0));
        }
        p.setPen(tc.canvasBorder);
        p.drawRect(canvas);

        const bool hasText = !m_style.text.trimmed().isEmpty();
        if (hasText) {
            p.save();
            p.translate(canvas.topLeft());
            const double k = canvas.width() / double(m_w);
            p.scale(k, k);
            const textrender::Layout L = textrender::layout(m_style, m_w, m_h);
            textrender::paint(p, m_style, L,
                              textrender::absoluteBox(m_style, L, m_w, m_h), double(m_h));
            p.restore();
        } else {
            p.setPen(tc.monitorLabel);
            p.drawText(canvas, Qt::AlignCenter,
                       QStringLiteral("Prévia do texto"));
        }
    }

private:
    TextStyle m_style;
    int m_w = 1920;
    int m_h = 1080;
};

namespace {

// ── Cards (cabeçalho + ↺) ──────────────────────────────────────────────────
// Mesmo padrão visual do ColorDock: caixa com borda arredondada, título em
// negrito e botão de reset por grupo.
struct Card {
    QFrame* frame = nullptr;
    QVBoxLayout* body = nullptr;
    QPushButton* reset = nullptr;
};

QString cardStyleSheet() {
    const auto& tc = themeColors();
    return QStringLiteral(
        "QFrame#textCard { background:%1; border:1px solid %2; border-radius:4px; }"
        "QFrame#textCard QLabel, QFrame#textCard QCheckBox {"
        "  border:none; background:transparent; color:%3; font-size:%4px; }")
        .arg(tc.expressCardBg.name(), tc.dockBorder.name(),
             tc.windowText.name(), QString::number(ThemeFont::sm));
}

QString resetButtonStyleSheet() {
    const auto& tc = themeColors();
    return QStringLiteral(
        "QPushButton { background:%1; border:1px solid %2; border-radius:3px;"
        "  color:%3; font-size:%4px; padding:0; }"
        "QPushButton:hover { background:%5; color:%6; }"
        "QPushButton:pressed { background:%7; }")
        .arg(tc.button.name(), tc.inputBorder.name(), tc.buttonText.name(),
             QString::number(ThemeFont::sm), tc.btnHover.name(),
             tc.windowText.name(), tc.btnActive.name());
}

QString alignButtonStyleSheet() {
    const auto& tc = themeColors();
    return QStringLiteral(
        "QPushButton { background:%1; border:1px solid %2; border-radius:3px;"
        "  color:%3; font-size:%4px; padding:3px 2px; }"
        "QPushButton:hover { background:%5; }"
        "QPushButton:checked { background:%6; border-color:%6; color:%7; }")
        .arg(tc.inputBg.name(), tc.inputBorder.name(), tc.text.name(),
             QString::number(ThemeFont::sm), tc.btnHover.name(),
             tc.accent.name(), tc.btnPrimaryText.name());
}

Card makeCard(const QString& title, QWidget* parent) {    Card c;
    c.frame = new QFrame(parent);
    c.frame->setObjectName(QStringLiteral("textCard"));
    auto* lay = new QVBoxLayout(c.frame);
    lay->setContentsMargins(8, 5, 8, 8);
    lay->setSpacing(6);

    auto* hdr = new QHBoxLayout;
    hdr->setSpacing(6);
    auto* t = new QLabel(title, c.frame);
    t->setStyleSheet(QStringLiteral(
        "font-weight:600; font-size:%1px; border:none; background:transparent;")
        .arg(ThemeFont::md));
    hdr->addWidget(t);
    hdr->addStretch(1);
    c.reset = new QPushButton(QStringLiteral("↺"), c.frame);
    c.reset->setObjectName(QStringLiteral("cardReset"));
    c.reset->setFixedSize(24, 20);
    c.reset->setCursor(Qt::PointingHandCursor);
    c.reset->setStyleSheet(resetButtonStyleSheet());
    c.reset->hide(); // aparece só quando o grupo tem reset
    hdr->addWidget(c.reset);
    lay->addLayout(hdr);

    c.body = new QVBoxLayout;
    c.body->setSpacing(5);
    lay->addLayout(c.body);
    return c;
}

QHBoxLayout* row() {
    auto* h = new QHBoxLayout;
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(6);
    return h;
}

} // namespace

// ── Formulário de edição ───────────────────────────────────────────────────

TextEditorWidget::TextEditorWidget(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(8);

    m_preview = new TextPreview(this);
    root->addWidget(m_preview);

    m_emptyHint = new QLabel(this);
    m_emptyHint->setObjectName(QStringLiteral("textEmptyHint"));
    m_emptyHint->setWordWrap(true);
    m_emptyHint->setAlignment(Qt::AlignCenter);
    m_emptyHint->setText(tr("Selecione um clipe de texto na timeline\n"
                            "para editar o título."));
    root->addWidget(m_emptyHint, 1);

    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("textTabs"));

    // ── Aba Texto ───────────────────────────────────────────────────────────
    auto* tabText = new QWidget(m_tabs);
    auto* tabTextLay = new QVBoxLayout(tabText);
    tabTextLay->setContentsMargins(0, 6, 0, 0);
    tabTextLay->setSpacing(8);

    {
        Card c = makeCard(tr("Conteúdo"), tabText);
        m_text = new QPlainTextEdit(c.frame);
        m_text->setPlaceholderText(tr("Digite o texto/título…"));
        m_text->setMinimumHeight(84);
        c.body->addWidget(m_text);
        tabTextLay->addWidget(c.frame);
    }
    {
        Card c = makeCard(tr("Fonte"), tabText);
        c.reset->show();
        c.reset->setToolTip(tr("Restaurar fonte padrão"));
        connect(c.reset, &QPushButton::clicked, this, [this]() {
            m_font->setCurrentFont(QFont());
            m_size->setValue(kDefaultSizePct);
            m_bold->setChecked(true);
        });

        auto* famRow = row();
        auto* famLbl = new QLabel(tr("Família:"), c.frame);
        m_font = new QFontComboBox(c.frame);
        m_font->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        m_font->setMinimumContentsLength(10);
        m_font->setToolTip(tr("Família da fonte do texto"));
        famRow->addWidget(famLbl);
        famRow->addWidget(m_font, 1);
        c.body->addLayout(famRow);

        auto* sizeRow = row();
        auto* sizeLbl = new QLabel(tr("Tamanho:"), c.frame);
        m_size = new QDoubleSpinBox(c.frame);
        m_size->setRange(1.0, 200.0);
        m_size->setDecimals(1);
        m_size->setSingleStep(0.5);
        m_size->setSuffix(QStringLiteral(" %"));
        m_size->setToolTip(tr("% da altura do quadro"));
        m_bold = new QCheckBox(tr("Negrito"), c.frame);
        m_bold->setToolTip(tr("Fonte em negrito"));
        sizeRow->addWidget(sizeLbl);
        sizeRow->addWidget(m_size);
        sizeRow->addWidget(m_bold);
        sizeRow->addStretch(1);
        c.body->addLayout(sizeRow);

        tabTextLay->addWidget(c.frame);
    }
    tabTextLay->addStretch(1);
    m_tabs->addTab(tabText, tr("Texto"));

    // ── Aba Aparência ──────────────────────────────────────────────────────
    auto* tabLook = new QWidget(m_tabs);
    auto* tabLookLay = new QVBoxLayout(tabLook);
    tabLookLay->setContentsMargins(0, 6, 0, 0);
    tabLookLay->setSpacing(8);

    {
        Card c = makeCard(tr("Preenchimento"), tabLook);
        c.reset->show();
        c.reset->setToolTip(tr("Restaurar cor branca"));
        connect(c.reset, &QPushButton::clicked, this, [this]() {
            static_cast<SwatchButton*>(m_fillBtn)->setColor(QColor(255, 255, 255));
            onEdited();
        });
        auto* h = row();
        auto* lbl = new QLabel(tr("Cor do texto:"), c.frame);
        m_fillBtn = makeSwatch(QColor(255, 255, 255), c.frame);
        h->addWidget(lbl);
        h->addWidget(m_fillBtn);
        h->addStretch(1);
        c.body->addLayout(h);
        tabLookLay->addWidget(c.frame);
    }
    {
        Card c = makeCard(tr("Contorno"), tabLook);
        c.reset->show();
        c.reset->setToolTip(tr("Desligar contorno"));
        connect(c.reset, &QPushButton::clicked, this, [this]() {
            m_outlineOn->setChecked(false);
            m_outlineW->setValue(2.0);
            static_cast<SwatchButton*>(m_outlineBtn)->setColor(QColor(0, 0, 0));
            onEdited();
        });
        auto* h = row();
        m_outlineOn = new QCheckBox(tr("Ligar"), c.frame);
        m_outlineW = new QDoubleSpinBox(c.frame);
        m_outlineW->setRange(0.1, 20.0);
        m_outlineW->setDecimals(1);
        m_outlineW->setSingleStep(0.5);
        m_outlineW->setSuffix(QStringLiteral(" %"));
        m_outlineW->setToolTip(tr("Espessura do contorno (% da altura)"));
        m_outlineBtn = makeSwatch(QColor(0, 0, 0), c.frame);
        h->addWidget(m_outlineOn);
        h->addWidget(m_outlineW);
        h->addWidget(m_outlineBtn);
        h->addStretch(1);
        c.body->addLayout(h);
        tabLookLay->addWidget(c.frame);
    }
    {
        Card c = makeCard(tr("Fundo"), tabLook);
        c.reset->show();
        c.reset->setToolTip(tr("Desligar caixa de fundo"));
        connect(c.reset, &QPushButton::clicked, this, [this]() {
            m_bgOn->setChecked(false);
            static_cast<SwatchButton*>(m_bgBtn)->setColor(QColor(0, 0, 0, 150));
            onEdited();
        });
        auto* h = row();
        m_bgOn = new QCheckBox(tr("Caixa atrás do texto"), c.frame);
        m_bgBtn = makeSwatch(QColor(0, 0, 0, 150), c.frame);
        m_bgBtn->setToolTip(tr("Cor da caixa (clique para escolher, com alfa)"));
        h->addWidget(m_bgOn);
        h->addWidget(m_bgBtn);
        h->addStretch(1);
        c.body->addLayout(h);
        tabLookLay->addWidget(c.frame);
    }
    tabLookLay->addStretch(1);
    m_tabs->addTab(tabLook, tr("Aparência"));

    // ── Aba Posição ────────────────────────────────────────────────────────
    auto* tabPos = new QWidget(m_tabs);
    auto* tabPosLay = new QVBoxLayout(tabPos);
    tabPosLay->setContentsMargins(0, 6, 0, 0);
    tabPosLay->setSpacing(8);

    {
        Card c = makeCard(tr("Alinhamento"), tabPos);
        c.reset->show();
        c.reset->setToolTip(tr("Restaurar alinhamento ao centro"));
        connect(c.reset, &QPushButton::clicked, this, [this]() {
            m_alignBtns[0]->setChecked(false);
            m_alignBtns[1]->setChecked(true);
            m_alignBtns[2]->setChecked(false);
        });
        auto* h = row();
        const QString alignTxt[3] = {tr("Esquerda"), tr("Centro"), tr("Direita")};
        const QString alignTip[3] = {
            tr("Texto alinhado à esquerda da posição"),
            tr("Texto centrado na posição"),
            tr("Texto alinhado à direita da posição")};
        for (int i = 0; i < 3; ++i) {
            auto* b = new QPushButton(alignTxt[i], c.frame);
            b->setObjectName(QStringLiteral("alignBtn"));
            b->setCheckable(true);
            b->setToolTip(alignTip[i]);
            b->setStyleSheet(alignButtonStyleSheet());
            b->setFocusPolicy(Qt::NoFocus);
            m_alignBtns[i] = b;
            h->addWidget(b, 1);
            connect(b, &QAbstractButton::toggled, this, [this, i](bool on) {
                if (!on) return;
                // Exclusividade manual: setChecked() programático não passa
                // por QButtonGroup::idClicked, e o reset precisa dele.
                for (int j = 0; j < 3; ++j)
                    if (j != i && m_alignBtns[j]) m_alignBtns[j]->setChecked(false);
                onEdited();
            });
        }
        c.body->addLayout(h);
        tabPosLay->addWidget(c.frame);
    }
    {
        Card c = makeCard(tr("Posição no quadro"), tabPos);
        c.reset->show();
        c.reset->setToolTip(tr("Restaurar centro do quadro"));
        connect(c.reset, &QPushButton::clicked, this, [this]() {
            m_posX->setValue(500);
            m_posY->setValue(500);
        });
        for (int axis = 0; axis < 2; ++axis) {
            auto* h = row();
            auto* lbl = new QLabel(axis == 0 ? tr("X:") : tr("Y:"), c.frame);
            lbl->setMinimumWidth(14);
            auto* sl = new QSlider(Qt::Horizontal, c.frame);
            sl->setRange(0, 1000); // 0,1% de precisão (era 0–100 inteiro)
            sl->setFocusPolicy(Qt::NoFocus);
            auto* val = new QLabel(c.frame);
            val->setObjectName(QStringLiteral("posValue"));
            val->setMinimumWidth(46);
            val->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            val->setStyleSheet(QStringLiteral(
                "color:%1; font-size:%2px; border:none; background:transparent;")
                .arg(themeColors().expressDescText.name(),
                     QString::number(ThemeFont::sm)));
            h->addWidget(lbl);
            h->addWidget(sl, 1);
            h->addWidget(val);
            c.body->addLayout(h);
            if (axis == 0) { m_posX = sl; m_posXVal = val; }
            else           { m_posY = sl; m_posYVal = val; }
        }
        auto* hint = new QLabel(
            tr("Posição em % do quadro (0,0 = topo/esquerda)."), c.frame);
        hint->setObjectName(QStringLiteral("posHint"));
        hint->setStyleSheet(QStringLiteral(
            "color:%1; font-size:%2px; border:none; background:transparent;")
            .arg(themeColors().expressDescText.name(),
                 QString::number(ThemeFont::micro)));
        c.body->addWidget(hint);
        tabPosLay->addWidget(c.frame);
    }
    tabPosLay->addStretch(1);
    m_tabs->addTab(tabPos, tr("Posição"));

    root->addWidget(m_tabs, 1);
    applyStyles();

    // ── Ligações ───────────────────────────────────────────────────────────
    connect(m_text, &QPlainTextEdit::textChanged, this, [this]() { onEdited(); });
    connect(m_font, &QFontComboBox::currentFontChanged, this,
            [this](const QFont&) { onEdited(); });
    connect(m_size, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, [this](double) { onEdited(); });
    connect(m_bold, &QCheckBox::toggled, this, [this](bool) { onEdited(); });
    connect(m_outlineOn, &QCheckBox::toggled, this, [this](bool on) {
        setOutlineEnabled(on);
        onEdited();
    });
    connect(m_outlineW, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, [this](double) { onEdited(); });
    connect(m_bgOn, &QCheckBox::toggled, this, [this](bool on) {
        setBackgroundEnabled(on);
        onEdited();
    });
    connect(m_fillBtn, &QPushButton::clicked, this,
            [this]() { pickColor(m_fillBtn); });
    connect(m_outlineBtn, &QPushButton::clicked, this,
            [this]() { pickColor(m_outlineBtn); });
    connect(m_bgBtn, &QPushButton::clicked, this,
            [this]() { pickColor(m_bgBtn); });
    connect(m_posX, &QSlider::valueChanged, this, [this](int) {
        updateValueLabels();
        onEdited();
    });
    connect(m_posY, &QSlider::valueChanged, this, [this](int) {
        updateValueLabels();
        onEdited();
    });

    // Coalescência do undo: um push por tira de edição, não por tecla.
    m_undoTimer = new QTimer(this);
    m_undoTimer->setSingleShot(true);
    m_undoTimer->setInterval(700);
    connect(m_undoTimer, &QTimer::timeout, this, [this]() {
        if (!m_live || m_clipId.isEmpty()) return;
        emit editStart();
    });

    setContext(nullptr, nullptr);
}

void TextEditorWidget::applyStyles() {
    const auto& tc = themeColors();
    const QString cards = cardStyleSheet();
    for (QFrame* f : findChildren<QFrame*>(QStringLiteral("textCard")))
        f->setStyleSheet(cards);
    // Alinhamento e rótulos de valor guardam cor no stylesheet no momento da
    // construção; na troca de tema do app eles são recoloridos aqui junto.
    const QString align = alignButtonStyleSheet();
    for (QPushButton* b : findChildren<QPushButton*>(QStringLiteral("alignBtn")))
        b->setStyleSheet(align);
    const QString reset = resetButtonStyleSheet();
    for (QPushButton* b : findChildren<QPushButton*>(QStringLiteral("cardReset")))
        b->setStyleSheet(reset);
    const QString val = QStringLiteral(
        "color:%1; font-size:%2px; border:none; background:transparent;")
        .arg(tc.expressDescText.name(), QString::number(ThemeFont::sm));
    for (QLabel* l : findChildren<QLabel*>(QStringLiteral("posValue")))
        l->setStyleSheet(val);
    if (auto* hint = findChild<QLabel*>(QStringLiteral("posHint")))
        hint->setStyleSheet(QStringLiteral(
            "color:%1; font-size:%2px; border:none; background:transparent;")
            .arg(tc.expressDescText.name(), QString::number(ThemeFont::micro)));
    if (m_emptyHint)
        m_emptyHint->setStyleSheet(QStringLiteral(
            "color:%1; font-size:%2px; border:none; background:transparent;")
            .arg(tc.expressDescText.name(), QString::number(ThemeFont::md)));
}

void TextEditorWidget::changeEvent(QEvent* ev) {
    QWidget::changeEvent(ev);
    // Troca de tema do app (setStyleSheet no QApplication) → recarrega as
    // cores guardadas nos stylesheets dos cards.
    if (ev->type() == QEvent::StyleChange) applyStyles();
}

QPushButton* TextEditorWidget::makeSwatch(const QColor& color, QWidget* parent) {
    return new SwatchButton(color, parent);
}

void TextEditorWidget::pickColor(QPushButton* btn) {
    auto* sw = static_cast<SwatchButton*>(btn);
    const QColor c = QColorDialog::getColor(
        sw->color(), this, tr("Escolher cor"), QColorDialog::ShowAlphaChannel);
    if (!c.isValid()) return;
    sw->setColor(c);
    onEdited();
}

Clip* TextEditorWidget::targetClip() const {
    if (!m_project || m_clipId.isEmpty()) return nullptr;
    for (Track& t : m_project->videoTracks)
        for (Clip& c : t.clips)
            if (c.id == m_clipId) return &c;
    for (Track& t : m_project->audioTracks)
        for (Clip& c : t.clips)
            if (c.id == m_clipId) return &c;
    return nullptr;
}

TextStyle* TextEditorWidget::style() const {
    Clip* c = targetClip();
    if (!m_project || !c) return nullptr;
    return m_project->textStyleFor(*c);
}

void TextEditorWidget::setContext(Project* project, Clip* clip) {
    // Fecha a tira de undo aberta antes de trocar de alvo: o snapshot pós-
    // digitação tem que existir mesmo que o usuário clique em outro clipe.
    flushPendingUndo();
    m_project = project;
    m_clipId = clip ? clip->id : QString();
    const bool ok = project && clip;
    setEnabled(ok);
    m_tabs->setVisible(ok);
    m_emptyHint->setVisible(!ok);
    if (!ok) {
        m_preview->setStyle(TextStyle());
        m_preview->setProjectSize(1920, 1080);
        return;
    }
    m_preview->setProjectSize(project->width, project->height);
    syncFromStyle();
}

void TextEditorWidget::resyncFromModel() {
    if (m_clipId.isEmpty()) return;
    // Digitando aqui dentro: o cursor/scroll do edit não podem ser resetados
    // por uma notificação vinda de fora.
    if (m_text && m_text->hasFocus()) return;
    if (!targetClip()) {
        setContext(m_project, nullptr);
        return;
    }
    syncFromStyle();
}

void TextEditorWidget::flushPendingUndo() {
    if (!m_undoTimer || !m_undoTimer->isActive()) return;
    m_undoTimer->stop();
    if (m_live && !m_clipId.isEmpty()) emit editStart();
}

void TextEditorWidget::syncFromStyle() {
    const TextStyle* sp = style();
    if (!sp) return;
    const TextStyle& s = *sp;
    m_updating = true;

    m_text->setPlainText(s.text);
    m_font->setCurrentFont(
        QFont(s.fontFamily.isEmpty() ? QFont().family() : s.fontFamily));
    m_size->setValue(s.textSize > 0.0 ? s.textSize * 100.0 : kDefaultSizePct);
    m_bold->setChecked(s.textBold);
    static_cast<SwatchButton*>(m_fillBtn)->setColor(s.textColor);

    const bool outline = s.textOutline > 0.0;
    m_outlineOn->setChecked(outline);
    m_outlineW->setValue(outline ? s.textOutline * 100.0 : 2.0);
    static_cast<SwatchButton*>(m_outlineBtn)->setColor(s.textOutlineColor);
    setOutlineEnabled(outline);

    m_bgOn->setChecked(s.textBackground);
    static_cast<SwatchButton*>(m_bgBtn)->setColor(s.textBackgroundColor);
    setBackgroundEnabled(s.textBackground);

    const int al = qBound(0, s.textAlign, 2);
    for (int i = 0; i < 3; ++i)
        m_alignBtns[i]->setChecked(kAlignBtnValue[i] == al);

    m_posX->setValue(qRound(s.textX * 1000.0));
    m_posY->setValue(qRound(s.textY * 1000.0));
    updateValueLabels();

    m_updating = false;
    refreshPreview();
}

void TextEditorWidget::setOutlineEnabled(bool on) {
    m_outlineW->setEnabled(on);
    m_outlineBtn->setEnabled(on);
}

void TextEditorWidget::setBackgroundEnabled(bool on) {
    m_bgBtn->setEnabled(on);
}

void TextEditorWidget::updateValueLabels() {
    if (m_posXVal)
        m_posXVal->setText(QStringLiteral("%1%")
                               .arg(m_posX->value() / 10.0, 0, 'f', 1));
    if (m_posYVal)
        m_posYVal->setText(QStringLiteral("%1%")
                               .arg(m_posY->value() / 10.0, 0, 'f', 1));
}

void TextEditorWidget::onEdited() {
    if (m_updating || m_clipId.isEmpty()) return;
    if (m_live) {
        apply();
        // Undo com semântica PÓS da pilha (Relatorio-Undo-2-Acoes.md §5): o
        // snapshot sai no FIM da tira — um Ctrl+Z desfaz a digitação inteira.
        m_undoTimer->start();
    } else {
        refreshPreview();
    }
}

TextStyle TextEditorWidget::currentStyle() const {
    // Parte do estilo atual (campos futuros fora do formulário sobrevivem)
    // e sobrescreve só o que os controles editam.
    const TextStyle* cur = style();
    TextStyle s = cur ? *cur : TextStyle();

    s.text = m_text->toPlainText();
    const QString fam = m_font->currentFont().family();
    s.fontFamily = fam.isEmpty() || fam == QFont().family() ? QString() : fam;
    s.textSize = m_size->value() / 100.0;
    s.textBold = m_bold->isChecked();
    s.textColor = static_cast<SwatchButton*>(m_fillBtn)->color();
    s.textOutline = m_outlineOn->isChecked() ? m_outlineW->value() / 100.0 : 0.0;
    s.textOutlineColor = static_cast<SwatchButton*>(m_outlineBtn)->color();
    s.textBackground = m_bgOn->isChecked();
    s.textBackgroundColor = static_cast<SwatchButton*>(m_bgBtn)->color();
    s.textAlign = 0; // centro (default do modelo)
    for (int i = 0; i < 3; ++i)
        if (m_alignBtns[i] && m_alignBtns[i]->isChecked()) {
            s.textAlign = kAlignBtnValue[i];
            break;
        }
    s.textX = m_posX->value() / 1000.0;
    s.textY = m_posY->value() / 1000.0;
    return s;
}

void TextEditorWidget::apply() {
    TextStyle* s = style();
    if (!s) return;
    *s = currentStyle();
    refreshPreview();
    emit changed();
}

void TextEditorWidget::refreshPreview() {
    if (!style()) {
        m_preview->setStyle(TextStyle());
        return;
    }
    m_preview->setStyle(currentStyle());
}

// ── Diálogo modal ──────────────────────────────────────────────────────────

TextEditorDialog::TextEditorDialog(Project* project, Clip* clip, QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(tr("Texto do clipe"));
    resize(520, 680);

    auto* root = new QVBoxLayout(this);
    m_editor = new TextEditorWidget(this);
    m_editor->setLive(false);
    m_editor->setContext(project, clip);
    root->addWidget(m_editor, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok
                                         | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

void TextEditorDialog::accept() {
    if (m_editor) m_editor->apply();
    QDialog::accept();
}
