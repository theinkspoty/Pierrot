// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/dialogs/AboutDialog.h"

#include "ui/core/Theme.h"
#include "version.h"

#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QSizePolicy>
#include <QTextBrowser>
#include <QTimer>
#include <QVBoxLayout>
#include <QtGlobal>

namespace {

// Coluna da arte — LADO ESQUERDO, FIXA.
//
// O retrato (1000x1500) não rola: ele fica na coluna da esquerda com
// largura proporcional à altura-alvo e acompanha a altura disponível
// (sizePolicy Expanding). O scroll é SÓ do texto à direita — é o pedido
// do dono: arte estática de um lado, informações rolando do outro.
//
// Mantém a proporção em qualquer tamanho (KeepAspectRatio) e arredonda
// os cantos no pixmap JÁ escalado — senão o raio sairia distorcido.
class ArtColumn : public QWidget {
public:
    explicit ArtColumn(const QPixmap& px, QWidget* parent = nullptr)
        : QWidget(parent), m_pix(px) {
        // Largura proporcional à altura-alvo: assim, com essa altura, o
        // retrato preenche a coluna sem sobra nem corte.
        if (!px.isNull())
            setFixedWidth(qRound(kAlturaAlvo * px.width() / double(px.height())));
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (m_pix.isNull()) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QPixmap fit = m_pix.scaled(size(), Qt::KeepAspectRatio,
                                         Qt::SmoothTransformation);
        const int x = (width() - fit.width()) / 2;
        const int y = (height() - fit.height()) / 2;
        QPainterPath path;
        path.addRoundedRect(QRectF(x, y, fit.width(), fit.height()), 8, 8);
        p.setClipPath(path);
        p.drawPixmap(x, y, fit);
    }

private:
    static constexpr int kAlturaAlvo = 460; // ~307px de largura no retrato
    QPixmap m_pix;
};

} // namespace

AboutDialog::AboutDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Sobre o Pierrot"));
    setMinimumSize(640, 480);
    resize(720, 560);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 12);
    root->setSpacing(12);

    // ── Corpo: arte FIXA à esquerda · texto à direita (só ele rola) ──────
    auto* bodyRow = new QHBoxLayout;
    bodyRow->setSpacing(16);

    const QPixmap mascot(QStringLiteral(":/pierrot_mascote_02.png"));
    auto* art = new ArtColumn(mascot);
    bodyRow->addWidget(art); // altura acompanha; largura é a proporção

    auto* rightCol = new QVBoxLayout;
    rightCol->setSpacing(4);

    auto* title = new QLabel(QStringLiteral("Pierrot"));
    QFont titleFont = title->font();
    titleFont.setPixelSize(ThemeFont::xl);
    titleFont.setBold(true);
    title->setFont(titleFont);
    rightCol->addWidget(title);

    auto* version = new QLabel(
        tr("Versão %1 — alfa · Motores: Colombina v%2 "
           "(kernel) · Laartman v%3 (codecs)")
            .arg(QLatin1String(PIERROT_VERSION),
                 QLatin1String(PIERROT_COLOMBINA_VERSION),
                 QLatin1String(PIERROT_LAARTMAN_VERSION)));
    version->setWordWrap(true);
    rightCol->addWidget(version);

    auto* tagline = new QLabel(
        tr("Editor de vídeo para Linux, inspirado no Sony Vegas e no Final "
           "Cut Express (2003) — escrito do zero, para uso pessoal."));
    tagline->setWordWrap(true);
    rightCol->addWidget(tagline);

    auto* sep = new QFrame;
    sep->setFrameShape(QFrame::HLine);
    sep->setFrameShadow(QFrame::Sunken);
    rightCol->addWidget(sep);

    // Só o conteúdo rola — título e versões ficam fixos.
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    auto* body = new QTextBrowser;
    body->setOpenExternalLinks(true);
    body->setReadOnly(true);
    body->setFrameShape(QFrame::NoFrame);
    body->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    body->setStyleSheet(
        QStringLiteral("QTextBrowser { background: transparent; border: none; }"));
    body->setHtml(
        tr("<b>Recursos</b>"
           "<ul>"
           "<li>Timeline multi-faixa com In/Out, <b>multicâmera</b> e time "
           "remapping</li>"
           "<li><b>Mesa</b> de composição 2D/3D (transform, câmera, malha "
           ".obj)</li>"
           "<li><b>Correção de cor</b> (Lumetri) por clipe + 7 modos de "
           "blend por faixa</li>"
           "<li><b>Efeitos</b> nativos + hosts <b>OFX</b> e <b>frei0r</b> · "
           "<b>LAINKA</b> (stop motion)</li>"
           "<li><b>54 presets de animação</b> e Graph Editor de "
           "keyframes</li>"
           "<li><b>Editor de Velocidade</b> (envelopes bezier) · presets de "
           "clipe</li>"
           "<li><b>Efeitos retrô</b> — VHS, PlayStation 1, Game Boy e "
           "Interlacing 480i</li>"
           "<li>Mixer de áudio com equalizador · Analisadores (scopes) · "
           "workspaces</li>"
           "<li><b>27 fundos animados</b> · Fila de render com "
           "retomada</li>"
           "</ul>"
           "<b>Temas:</b> Escuro, Claro, Ridge Racer e Japan 95.<br>"
           "<b>Licença:</b> GPL-3.0-or-later — código aberto.<br><br>"
           "<b>Agradecimentos:</b> Gumduck, por ajudar a desenvolver o áudio "
           "e features.<br><br>"
           "<b>Inspirações</b> — estudadas para entender como um editor "
           "funciona; nada foi copiado:"
           "<ul>"
           "<li><b>Adobe Premiere Pro</b> — painel de Efeitos, Effect "
           "Controls, Media Pool, Source Monitor e mixer.</li>"
           "<li><b>Adobe After Effects</b> — canvas da Mesa, faixa de "
           "efeitos e Graph Editor.</li>"
           "<li><b>DaVinci Resolve</b> — organização por categorias nas "
           "configurações e visual de cor/timecode.</li>"
           "<li><b>Blender</b> — HUD de transformação da Mesa.</li>"
           "</ul>"
           "<a href='https://github.com/theinkspoty/Pierrot'>"
           "github.com/theinkspoty/Pierrot</a> · "
           "<a href='https://www.youtube.com/@Inkspoty'>"
           "youtube.com/@Inkspoty</a>"));
    scroll->setWidget(body);
    rightCol->addWidget(scroll, 1); // rola quando não couber

    bodyRow->addLayout(rightCol, 1);
    root->addLayout(bodyRow, 1);

    // ── Rodapé: fixo, fora do scroll ────────────────────────────────────
    auto* footer = new QHBoxLayout;
    footer->setSpacing(8);

    m_copyBtn = new QPushButton(tr("Copiar versão"));
    m_copyText = m_copyBtn->text();
    m_copyBtn->setToolTip(
        tr("Copia as versões do app para colar num relato de problema"));
    connect(m_copyBtn, &QPushButton::clicked, this, &AboutDialog::copyVersion);
    footer->addWidget(m_copyBtn);
    footer->addStretch();

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->button(QDialogButtonBox::Close)->setText(tr("Fechar"));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    footer->addWidget(buttons);

    root->addLayout(footer);
}

void AboutDialog::copyVersion() {
    const QString info =
        tr("Pierrot %1 (alfa) · Colombina v%2 · Laartman v%3 · Qt %4")
            .arg(QLatin1String(PIERROT_VERSION),
                 QLatin1String(PIERROT_COLOMBINA_VERSION),
                 QLatin1String(PIERROT_LAARTMAN_VERSION),
                 QLatin1String(qVersion()));
    QApplication::clipboard()->setText(info);
    m_copyBtn->setText(tr("✓ Copiada"));
    QTimer::singleShot(1500, this,
                       [this]() { m_copyBtn->setText(m_copyText); });
}
