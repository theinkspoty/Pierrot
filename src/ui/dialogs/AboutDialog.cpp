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
#include <QTextBrowser>
#include <QTimer>
#include <QVBoxLayout>
#include <QtGlobal>

namespace {

// A mascote (fundo azul opaco) vira um adereço de cantos arredondados;
// sem a máscara, o retângulo azul salta no tema escuro.
QPixmap roundedMascot(int h) {
    const QPixmap px(QStringLiteral(":/pierrot_mascote_02.png"));
    if (px.isNull()) return {};
    const QPixmap fit = px.scaledToHeight(h, Qt::SmoothTransformation);
    QPixmap out(fit.size());
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(QRectF(QPointF(0, 0), QSizeF(out.size())), 8, 8);
    p.setClipPath(path);
    p.drawPixmap(0, 0, fit);
    return out;
}

} // namespace

AboutDialog::AboutDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Sobre o Pierrot"));
    setMinimumSize(520, 420);
    resize(640, 560);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 12);
    root->setSpacing(12);

    // ── Cabeçalho: mascote + título + versões + resumo ──────────────
    auto* header = new QHBoxLayout;
    header->setSpacing(14);

    const QPixmap mascot = roundedMascot(120);
    auto* art = new QLabel;
    if (!mascot.isNull()) {
        art->setPixmap(mascot);
        art->setFixedWidth(mascot.width());
    }
    header->addWidget(art, 0, Qt::AlignTop);

    auto* titleCol = new QVBoxLayout;
    titleCol->setSpacing(2);

    auto* title = new QLabel(QStringLiteral("Pierrot"));
    QFont titleFont = title->font();
    titleFont.setPixelSize(ThemeFont::xl);
    titleFont.setBold(true);
    title->setFont(titleFont);
    titleCol->addWidget(title);

    auto* version = new QLabel(tr("Versão %1 — alfa · Motores: Colombina v%2 "
                                  "(kernel) · Laartman v%3 (codecs)"));
    version->setWordWrap(true);
    titleCol->addWidget(version);

    auto* tagline = new QLabel(
        tr("Editor de vídeo para Linux, inspirado no Sony Vegas e no Final "
           "Cut Express (2003) — escrito do zero, para uso pessoal."));
    tagline->setWordWrap(true);
    titleCol->addWidget(tagline);
    titleCol->addStretch();
    header->addLayout(titleCol, 1);

    root->addLayout(header);

    auto* sep = new QFrame;
    sep->setFrameShape(QFrame::HLine);
    sep->setFrameShadow(QFrame::Sunken);
    root->addWidget(sep);

    // ── Corpo: HTML com links clicáveis e seleção de texto ──────────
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
           "<li><b>Correção de cor</b> (Lumetri) por clipe + 12 modos de "
           "blend por faixa</li>"
           "<li><b>Efeitos</b> nativos + hosts <b>OFX</b> e <b>frei0r</b> · "
           "<b>LAINKA</b> (stop motion)</li>"
           "<li><b>48 presets de animação</b> e Graph Editor de "
           "keyframes</li>"
           "<li><b>Editor de Velocidade</b> (envelopes bezier) · presets de "
           "clipe</li>"
           "<li><b>Efeitos retrô</b> — VHS, PlayStation 1, Game Boy e "
           "Interlacing 480i</li>"
           "<li>Mixer de áudio com equalizador · Analisadores (scopes) · "
           "workspaces</li>"
           "<li><b>25 fundos animados</b> · Fila de render com "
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
    root->addWidget(body, 1);

    // ── Rodapé: copiar versão + fechar ──────────────────────────────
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
