// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/dialogs/MissingMediaDialog.h"

#include "ui/core/Theme.h"

#include <QDirIterator>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QSizePolicy>
#include <QVBoxLayout>

namespace {

// Coluna da arte — LADO ESQUERDO, FIXA (mesmo arranjo do AboutDialog).
// A arte do relink é quadrada (1000x1000) e transparente: mantém a
// proporção em qualquer altura e arredonda os cantos no pixmap JÁ
// escalado (senão o raio sairia distorcido).
class ArtColumn : public QWidget {
public:
    explicit ArtColumn(const QPixmap& px, QWidget* parent = nullptr)
        : QWidget(parent), m_pix(px) {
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
    static constexpr int kAlturaAlvo = 360;
    QPixmap m_pix;
};

// Linha da lista: nome em destaque + caminho embaixo (letra menor) — o
// caminho vira o NOVO quando reconectado (com ✓ na frente).
QWidget* makeRow(const QString& name, const QString& path, bool found) {
    auto* w = new QWidget;
    auto* v = new QVBoxLayout(w);
    v->setContentsMargins(8, 5, 8, 5);
    v->setSpacing(1);

    auto* nameLbl = new QLabel(found ? QStringLiteral("✓ %1").arg(name) : name);
    QFont nf = nameLbl->font();
    nf.setPointSizeF(nf.pointSizeF() + 0.5);
    nf.setBold(true);
    nameLbl->setFont(nf);
    v->addWidget(nameLbl);

    auto* pathLbl = new QLabel(path);
    pathLbl->setWordWrap(true);
    QFont pf = pathLbl->font();
    pf.setPointSizeF(pf.pointSizeF() - 1.0);
    pathLbl->setFont(pf);
    v->addWidget(pathLbl);
    return w;
}

} // namespace

MissingMediaDialog::MissingMediaDialog(
    const QVector<Project::MissingMedia>& missing, QWidget* parent)
    : QDialog(parent), m_entries(missing) {
    setWindowTitle(tr("Mídia não encontrada"));
    setMinimumSize(680, 460);
    resize(760, 520);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 12);
    root->setSpacing(12);

    // ── Corpo: arte FIXA à esquerda · lista à direita (só ela rola) ─────
    auto* bodyRow = new QHBoxLayout;
    bodyRow->setSpacing(16);

    const QPixmap mascot(QStringLiteral(":/pierrot_relink.png"));
    auto* art = new ArtColumn(mascot);
    bodyRow->addWidget(art);

    auto* rightCol = new QVBoxLayout;
    rightCol->setSpacing(6);

    auto* title = new QLabel(tr("Mídia não encontrada"));
    QFont titleFont = title->font();
    titleFont.setPixelSize(ThemeFont::xl);
    titleFont.setBold(true);
    title->setFont(titleFont);
    rightCol->addWidget(title);

    auto* hint = new QLabel(
        tr("Estes arquivos fazem parte do projeto, mas não estão mais no "
           "disco. Localize-os para reconectar, selecione os que não quer "
           "mais e remova do projeto, ou abra o projeto mesmo assim — o que "
           "não for reconectado fica ausente."));
    hint->setWordWrap(true);
    rightCol->addWidget(hint);

    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    m_list = new QListWidget;
    m_list->setObjectName(QStringLiteral("missingList"));
    // Várias linhas de uma vez: remover o que não se quer mais sem repetir
    // o clique por item (Shift/clique define o intervalo).
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setFocus();
    for (int i = 0; i < m_entries.size(); ++i) {
        const auto& e = m_entries[i];
        auto* item = new QListWidgetItem(m_list);
        item->setData(Qt::UserRole, i);
        item->setSizeHint(QSize(0, 46));
        m_list->setItemWidget(item, makeRow(e.name, e.path, false));
    }
    connect(m_list, &QListWidget::itemSelectionChanged, this, [this]() {
        const bool temSelecao = !m_list->selectedItems().isEmpty();
        m_locateBtn->setEnabled(m_list->currentRow() >= 0);
        m_removeBtn->setEnabled(temSelecao);
    });
    // Duplo-clique reconecta o item direto (atalho do Vegas).
    connect(m_list, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem*) { locateSelected(); });
    scroll->setWidget(m_list);
    rightCol->addWidget(scroll, 1);

    m_status = new QLabel;
    rightCol->addWidget(m_status);

    bodyRow->addLayout(rightCol, 1);
    root->addLayout(bodyRow, 1);

    // ── Rodapé: fixo, fora do scroll ────────────────────────────────────
    auto* footer = new QHBoxLayout;
    footer->setSpacing(8);

    m_locateBtn = new QPushButton(tr("Localizar…"));
    m_locateBtn->setObjectName(QStringLiteral("secondaryButton"));
    m_locateBtn->setToolTip(
        tr("Escolhe o arquivo novo para o item selecionado — os outros "
           "ausentes da mesma pasta com o mesmo nome são reconectados "
           "também"));
    m_locateBtn->setEnabled(false);
    connect(m_locateBtn, &QPushButton::clicked, this,
            &MissingMediaDialog::locateSelected);
    footer->addWidget(m_locateBtn);

    m_locateAllBtn = new QPushButton(tr("Localizar tudo…"));
    m_locateAllBtn->setObjectName(QStringLiteral("secondaryButton"));
    m_locateAllBtn->setToolTip(
        tr("Escolhe uma pasta e procura todos os arquivos ausentes por "
           "nome, recursivamente"));
    connect(m_locateAllBtn, &QPushButton::clicked, this,
            &MissingMediaDialog::locateAll);
    footer->addWidget(m_locateAllBtn);

    m_removeBtn = new QPushButton(tr("Remover do projeto"));
    m_removeBtn->setObjectName(QStringLiteral("secondaryButton"));
    m_removeBtn->setToolTip(
        tr("Apaga do projeto as mídias selecionadas e os clipes da "
           "timeline que usam elas — o aviso de mídia ausente some nas "
           "próximas aberturas"));
    m_removeBtn->setEnabled(false);
    connect(m_removeBtn, &QPushButton::clicked, this,
            &MissingMediaDialog::removeSelected);
    footer->addWidget(m_removeBtn);

    footer->addStretch();

    auto* cancelBtn = new QPushButton(tr("Cancelar"));
    cancelBtn->setObjectName(QStringLiteral("secondaryButton"));
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    footer->addWidget(cancelBtn);

    m_openBtn = new QPushButton(tr("Abrir mesmo assim"));
    m_openBtn->setObjectName(QStringLiteral("primaryButton"));
    connect(m_openBtn, &QPushButton::clicked, this, &QDialog::accept);
    footer->addWidget(m_openBtn);

    root->addLayout(footer);

    // ── Folha de estilo no molde do WelcomeWindow ───────────────────────
    const ThemeColors& tc = themeColors();
    auto hx = [](const QColor& c) { return c.name(QColor::HexRgb); };
    const QString sheet = QStringLiteral(
        "QDialog{background:%1;}"
        "QLabel{color:%2;}"
        "QLabel#missingStatus{color:%3; font-size:%4px;}"
        "QListWidget#missingList{background:%5; color:%2;"
        " border:1px solid %6; border-radius:4px; outline:none;}"
        "QListWidget#missingList::item{color:%2; border-radius:4px;"
        " margin:2px;}"
        "QListWidget#missingList::item:selected{background:%7; color:%8;}"
        "QPushButton#primaryButton{background:%9; color:%10; border:none;"
        " border-radius:4px; padding:9px 22px; font-weight:600;}"
        "QPushButton#primaryButton:hover{background:%11;}"
        "QPushButton#primaryButton:pressed{background:%12;}"
        "QPushButton#secondaryButton{background:%13; color:%14;"
        " border:1px solid %6; border-radius:4px; padding:8px 16px;}"
        "QPushButton#secondaryButton:hover{background:%15; border-color:%16;}"
        "QPushButton#secondaryButton:pressed{background:%17;}")
        .arg(hx(tc.window))              // %1
        .arg(hx(tc.windowText))          // %2
        .arg(hx(tc.accentGold))          // %3
        .arg(ThemeFont::sm)              // %4
        .arg(hx(tc.base))                // %5
        .arg(hx(tc.inputBorder))         // %6
        .arg(hx(tc.highlight))           // %7
        .arg(hx(tc.highlightedText))     // %8
        .arg(hx(tc.btnPrimary))          // %9
        .arg(hx(tc.btnPrimaryText))      // %10
        .arg(hx(tc.btnPrimary.lighter(118))) // %11
        .arg(hx(tc.btnPrimary.darker(118)))  // %12
        .arg(hx(tc.button))              // %13
        .arg(hx(tc.buttonText))          // %14
        .arg(hx(tc.ctrlHover))           // %15
        .arg(hx(tc.inputFocus))          // %16
        .arg(hx(tc.ctrlPress));          // %17
    setStyleSheet(sheet);
    m_status->setObjectName(QStringLiteral("missingStatus"));

    refreshStatus();
}

// Os excluídos saem da lista (e de m_entries) junto — quem remove fica
// fora da conta dos que "continuam sem arquivo".
int MissingMediaDialog::stillMissing() const {
    int n = 0;
    for (const auto& e : m_entries)
        if (!m_relinks.contains(e.path)) ++n;
    return n;
}

// Reconecta o item selecionado: o usuário escolhe o arquivo novo e, em
// lote, os outros ausentes que moram na MESMA pasta escolhida com o
// MESMO nome também voltam — é o caso clássico de "mova a pasta de
// vídeos e re-aponte uma vez só".
void MissingMediaDialog::locateSelected() {
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_entries.size()) return;

    const QString oldPath = m_entries[row].path;
    const QString startDir = QFileInfo(oldPath).absolutePath();
    const QString chosen = QFileDialog::getOpenFileName(
        this, tr("Localizar %1").arg(m_entries[row].name),
        QDir(startDir).exists() ? startDir : QString());
    if (chosen.isEmpty()) return;

    // O item selecionado primeiro — o usuário apontou pra ele.
    applyRelink(row, chosen);

    // Lote na pasta do escolhido: os outros ausentes que moram na MESMA
    // pasta com o MESMO nome também voltam (caso clássico: moveu a pasta
    // de vídeos e re-aponta uma vez só).
    const QString dir = QFileInfo(chosen).absolutePath();
    QHash<QString, QString> byName; // nome → caminho completo
    QDirIterator it(dir, QDir::Files | QDir::Readable,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString p = it.next();
        byName.insert(QFileInfo(p).fileName(), p);
    }
    for (int i = 0; i < m_entries.size(); ++i) {
        if (i == row || m_relinks.contains(m_entries[i].path)) continue;
        const QString hit =
            byName.value(QFileInfo(m_entries[i].path).fileName());
        if (!hit.isEmpty()) applyRelink(i, hit);
    }
}

// Varredura completa de UMA pasta: reconecta tudo o que bater por nome.
void MissingMediaDialog::locateAll() {
    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("Escolha a pasta onde os arquivos estão"));
    if (dir.isEmpty()) return;

    QHash<QString, QString> byName; // nome → caminho completo (1º vence)
    QDirIterator it(dir, QDir::Files | QDir::Readable,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString p = it.next();
        const QString n = QFileInfo(p).fileName();
        if (!byName.contains(n)) byName.insert(n, p);
    }
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_relinks.contains(m_entries[i].path)) continue;
        const QString hit = byName.value(QFileInfo(m_entries[i].path).fileName());
        if (!hit.isEmpty()) applyRelink(i, hit);
    }
}

// Exclui do projeto as linhas selecionadas: anota os ids (quem chama aplica
// no JSON ANTES do fromJson) e tira as linhas da lista. O widget da linha é
// filho da viewport e a view o apaga sozinha quando a linha sai do modelo
// (releaseEditor → deleteLater) — por isso só o QListWidgetItem é nosso.
//
// Varre DE BAIXO PRA CIMA: m_entries e as linhas da lista andam juntos e
// tirar uma linha de cima deslocaria as de baixo (o índice gravado em cada
// linha passaria a apontar pra outra entrada).
void MissingMediaDialog::removeSelected() {
    for (int row = m_list->count() - 1; row >= 0; --row) {
        QListWidgetItem* item = m_list->item(row);
        if (!item->isSelected()) continue;
        m_removedIds << m_entries[row].id;
        // A reconexão fica só se mais alguém usa o mesmo caminho (o mesmo
        // arquivo importado duas vezes pode ter uma das cópias removida).
        bool outroUsa = false;
        for (int j = 0; j < m_entries.size(); ++j)
            if (j != row && m_entries[j].path == m_entries[row].path) {
                outroUsa = true;
                break;
            }
        if (!outroUsa) m_relinks.remove(m_entries[row].path);
        m_entries.removeAt(row);
        delete m_list->takeItem(row);
    }
    refreshStatus();
}

void MissingMediaDialog::applyRelink(int row, const QString& newPath) {
    if (row < 0 || row >= m_entries.size()) return;
    m_relinks.insert(m_entries[row].path, newPath);
    refreshRow(row);
    refreshStatus();
}

void MissingMediaDialog::refreshRow(int row) {
    QListWidgetItem* item = m_list->item(row);
    if (!item) return;
    const auto& e = m_entries[row];
    const bool found = m_relinks.contains(e.path);
    const QString shown =
        found ? QStringLiteral("→ %1").arg(m_relinks.value(e.path)) : e.path;
    item->setSizeHint(QSize(0, 46));
    m_list->setItemWidget(item, makeRow(e.name, shown, found));
}

void MissingMediaDialog::refreshStatus() {
    const int rem = m_removedIds.size();
    const int total = m_entries.size(); // o que resta na lista
    const int aus = stillMissing();
    const int ok = total - aus;
    if (rem > 0) {
        m_status->setText(
            tr("%1 removida(s) do projeto — %2 reconectado(s) — "
               "%3 ainda ausente(s).").arg(rem).arg(ok).arg(aus));
        return;
    }
    m_status->setText(ok == total
        ? tr("Todos os %1 arquivo(s) reconectado(s).").arg(total)
        : tr("%1 de %2 reconectado(s) — %3 ainda ausente(s).")
              .arg(ok).arg(total).arg(aus));
}
