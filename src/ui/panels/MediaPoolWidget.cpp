// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/panels/MediaPoolWidget.h"
#include "ui/core/Theme.h"
#include "laartman/Decoder.h"
#include "colombina/ffmpeg/MediaCache.h"
#include "colombina/ffmpeg/ProxyManager.h"
#include "ui/timeline/TimelineWidget.h"
#include "ui/dialogs/SettingsDialog.h"
#include "colombina/generators.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QList>
#include <QPushButton>
#include <QToolButton>
#include <QButtonGroup>
#include <QDebug>
#include <QProgressBar>
#include <QLabel>
#include <QLineEdit>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygonF>
#include <QIcon>
#include <QListView>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QHeaderView>
#include <QStackedWidget>
#include <QApplication>
#include <QMouseEvent>
#include <QRubberBand>
#include <QScrollBar>
#include <QItemSelection>
#include <QItemSelectionModel>
#include <QMimeData>
#include <QUrl>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMenu>
#include <QColorDialog>
#include <QInputDialog>
#include <QCursor>
#include <QMenu>
#include <cmath>
#include <algorithm>

namespace {
QString formatDuration(double s) {
    const int total = (int)std::ceil(s);
    return QString("%1:%2")
        .arg(total / 60, 2, 10, QLatin1Char('0'))
        .arg(total % 60, 2, 10, QLatin1Char('0'));
}

// Timecode de quadro (HH:MM:SS:FF), como o painel Project do Premiere.
QString poolTc(double s, double fps) {
    if (fps <= 0.0) fps = 30.0;
    const qint64 frameLen = qMax<qint64>(1, (qint64)std::llround(fps));
    const qint64 fr = qMax<qint64>(0, (qint64)std::llround(s * fps));
    const qint64 f = fr % frameLen;
    const qint64 total = fr / frameLen;
    const int h = (int)(total / 3600);
    const int m = (int)((total % 3600) / 60);
    const int sec = (int)(total % 60);
    return QString("%1:%2:%3:%4")
        .arg(h, 2, 10, QLatin1Char('0'))
        .arg(m, 2, 10, QLatin1Char('0'))
        .arg(sec, 2, 10, QLatin1Char('0'))
        .arg(f, 2, 10, QLatin1Char('0'));
}

// Fração dos quadros como o Premiere mostra na coluna "Frame Rate".
QString fmtFrameRate(double fps) {
    if (fps <= 0.0) return QString();
    if (fps == std::floor(fps)) return QString::number((int)fps);
    return QString::number(fps, 'f', 2);
}

QString videoInfoLabel(const MediaItem& m) {
    if (!m.hasVideo) return QString();
    if (m.width > 0 && m.height > 0)
        return QString("%1×%2").arg(m.width).arg(m.height);
    return QStringLiteral("Vídeo");
}

QString audioInfoLabel(const MediaItem& m) {
    if (!m.hasAudio) return QString();
    if (m.audioChannels.isEmpty()) return QStringLiteral("Áudio");
    const int ch = m.audioChannels.constFirst();
    if (ch <= 0) return QStringLiteral("Áudio");
    if (ch == 1) return QStringLiteral("Mono");
    if (ch == 2) return QStringLiteral("Estéreo");
    return QStringLiteral("%1 canais").arg(ch);
}

// Miniatura da coluna Nome (lista): centraliza o frame num canvas escuro.
QIcon makeNameIcon(const QImage& src, const QSize& sz) {
    QPixmap pm(sz);
    pm.fill(Qt::transparent);
    if (!src.isNull()) {
        const QImage scaled = src.scaled(sz, Qt::KeepAspectRatio,
                                         Qt::SmoothTransformation);
        QPainter p(&pm);
        p.drawImage(QPoint((sz.width() - scaled.width()) / 2,
                           (sz.height() - scaled.height()) / 2), scaled);
    }
    return QIcon(pm);
}

// Tamanho da miniatura no modo ícones —96×54 (16:9): era128×72 e as
// mídias ficavam "muito grandes" na grade (pedido2026-12-10). O padrão
// é a fonte única: placeholder, badge de duração e o ícone da view.
constexpr QSize kGridThumbSize(96, 54);

// Miniatura grande (grade/ícones) com cantos arredondados e selo de duração.
QIcon makeGridThumb(const QImage& src, double dur, const QSize& sz) {
    QPixmap pm(sz);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, sz.width(), sz.height()), 6, 6);
    p.setClipPath(clip);
    // Fundo do card via tema (era cinza fixo18,20,24 = quebrava em tema
    // claro/paleta externa — polimento §7,2026-12-10).
    p.fillRect(QRect(QPoint(0, 0), sz), themeColors().base);
    if (!src.isNull()) {
        const QImage scaled = src.scaled(sz, Qt::KeepAspectRatio,
                                         Qt::SmoothTransformation);
        p.drawImage(QPoint((sz.width() - scaled.width()) / 2,
                           (sz.height() - scaled.height()) / 2), scaled);
    }
    p.setPen(QPen(QColor(255, 255, 255, 28), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(0.5, 0.5, sz.width() - 1.0, sz.height() - 1.0), 6, 6);
    if (dur > 0.0) {
        const QString txt = formatDuration(dur);
        QFont f = p.font();
        f.setPointSize(ThemeFont::microPt);
        f.setBold(true);
        p.setFont(f);
        const int w = QFontMetrics(f).horizontalAdvance(txt) + 10;
        const QRectF r(pm.width() - w - 4, pm.height() - 17, w, 13);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 185));
        p.drawRoundedRect(r, 3, 3);
        p.setPen(QColor(245, 245, 250));
        p.drawText(r, Qt::AlignCenter, txt);
    }
    return QIcon(pm);
}

// Capa de álbum: quadrada na origem. Recorta ao CENTRO até o aspecto do
// alvo (sem distorcer) — semântica "cover" do coverThumb do WelcomeWindow.
// Sem isto o KeepAspectRatio do makeGridThumb deixaria barras lateriais e a
// capa pareceria um selo no meio do card em vez da arte preenchendo.
QImage coverFill(const QImage& src, const QSize& sz) {
    if (src.isNull() || sz.isEmpty()) return src;
    const double target = double(sz.width()) / sz.height();
    const double have = double(src.width()) / src.height();
    if (have > target) { // mais largo: corta os lados
        const int w = qRound(src.height() * target);
        return src.copy((src.width() - w) / 2, 0, w, src.height());
    }
    if (have < target) { // mais alto (capa quadrada): corta topo/baixo
        const int h = qRound(src.width() / target);
        return src.copy(0, (src.height() - h) / 2, src.width(), h);
    }
    return src;
}

// Miniatura que segue o cursor durante o arrasto (uma ou várias mídias).
QPixmap makePoolDragPixmap(const QPixmap& icon, const QString& text, int count) {
    QPixmap pm = icon;
    if (pm.isNull()) {
        pm = QPixmap(96, 54);
        pm.fill(QColor(40, 42, 48));
        QPainter pp(&pm);
        pp.setPen(QColor(150, 155, 165));
        pp.drawRect(1, 1, pm.width() - 2, pm.height() - 2);
        pp.drawText(pm.rect(), Qt::AlignCenter, text);
    }
    if (count > 1) {
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 190));
        p.drawEllipse(QRectF(pm.width() - 20, pm.height() - 20, 20, 20));
        p.setPen(Qt::white);
        p.drawText(QRect(pm.width() - 20, pm.height() - 20, 20, 20),
                   Qt::AlignCenter, QString::number(count));
    }
    return pm;
}

// Frame representativo do vídeo para a "capa" no pool de mídia.
double poolThumbTime(double duration) {
    return std::clamp(duration * 0.5, 0.2, 2.0);
}

QPixmap makePlaceholderPixmap() {
    QPixmap pm(kGridThumbSize);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient bg(0, 0, 0, kGridThumbSize.height());
    bg.setColorAt(0.0, QColor(32, 35, 42));
    bg.setColorAt(1.0, QColor(20, 22, 27));
    p.setPen(QPen(QColor(70, 74, 86), 1));
    p.setBrush(bg);
    p.drawRoundedRect(QRectF(0.5, 0.5, kGridThumbSize.width() - 1.0,
                             kGridThumbSize.height() - 1.0), 6, 6);
    const QPointF c(kGridThumbSize.width() * 0.5, kGridThumbSize.height() * 0.5);
    QPolygonF tri;
    tri << QPointF(c.x() - 7, c.y() - 10)
        << QPointF(c.x() + 11, c.y())
        << QPointF(c.x() - 7, c.y() + 10);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(170, 180, 196));
    p.drawPolygon(tri);
    return pm;
}

QPixmap makeAudioIconPixmap() {
    QPixmap pm(kGridThumbSize);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient bg(0, 0, 0, kGridThumbSize.height());
    bg.setColorAt(0.0, QColor(26, 36, 34));
    bg.setColorAt(1.0, QColor(17, 23, 22));
    p.setPen(QPen(QColor(60, 88, 80), 1));
    p.setBrush(bg);
    p.drawRoundedRect(QRectF(0.5, 0.5, kGridThumbSize.width() - 1.0,
                             kGridThumbSize.height() - 1.0), 6, 6);
    static const int bars[] = {18, 32, 24, 44, 30, 20, 40, 28, 36, 16, 30, 22};
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(110, 215, 170));
    int x = (kGridThumbSize.width() - 12 * 7) / 2;
    for (int h : bars) {
        const int y = (kGridThumbSize.height() - h) / 2;
        p.drawRoundedRect(QRectF(x, y, 4.0, h), 1.5, 1.5);
        x += 7;
    }
    return pm;
}

struct ProbeResult {
    QString path;
    MediaInfo info;
};

ProbeResult probeFile(const QString& path) {
    ProbeResult r;
    r.path = path;
    r.info = Decoder::probe(path);
    return r;
}
}

PoolList::PoolList(QWidget* parent) : QListWidget(parent) {
    // O arrasto é feito manualmente (ver mouse*Event abaixo) para funcionar
    // mesmo em ambientes onde o DnD do compositor falha (ex.: Wayland).
    setDragEnabled(false);
    setDragDropMode(QAbstractItemView::NoDragDrop);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setUniformItemSizes(true);
    setWordWrap(true);
    setViewMode(QListView::IconMode);
    setIconSize(kGridThumbSize);
    // Célula da grade na proporção da thumb96×54 (era146×108 com128×72).
    setGridSize(QSize(110, 81));
    setResizeMode(QListView::Adjust);
    setMovement(QListView::Static);
    setSpacing(6);
    setTextElideMode(Qt::ElideRight);
    setFrameShape(QFrame::NoFrame);
    // Aceita arquivos arrastados do sistema para importar mídia.
    setAcceptDrops(true);
}

// —── PoolTree: visualização em LISTA estilo painel Project ───────────────
PoolTree::PoolTree(QWidget* parent) : QTreeWidget(parent) {
    setDragEnabled(false);
    setDragDropMode(QAbstractItemView::NoDragDrop);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setUniformRowHeights(true);
    setRootIsDecorated(false);
    setIndentation(0);
    setAllColumnsShowFocus(false);
    setTextElideMode(Qt::ElideRight);
    setIconSize(QSize(44, 25));
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setColumnCount(7);
    setHeaderLabels({tr("Nome"), tr("Frame Rate"), tr("Media Start"),
                     tr("Media End"), tr("Duração"), tr("Vídeo"), tr("Áudio")});
    header()->setStretchLastSection(true);
    header()->setHighlightSections(false);
    // Não decide a seleção aqui: o clique com Ctrl/Shift estende a seleção de
    // linhas como no Premiere. O arrasto de mídia é interceptado no move.
    setAcceptDrops(true);
}

void PoolTree::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
    else
        e->ignore();
}

void PoolTree::dragMoveEvent(QDragMoveEvent* e) {
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
    else
        e->ignore();
}

void PoolTree::dropEvent(QDropEvent* e) {
    QStringList files;
    const QList<QUrl> urls = e->mimeData()->urls();
    for (const QUrl& u : urls)
        if (u.isLocalFile())
            files << u.toLocalFile();
    if (files.isEmpty()) { e->ignore(); return; }
    emit filesDropped(files);
    e->acceptProposedAction();
}

void PoolTree::mousePressEvent(QMouseEvent* e) {
    m_pressPos = e->position().toPoint();
    m_pressItem = itemAt(m_pressPos);
    m_dragging = false;
    m_pressCtrl = (e->modifiers() & Qt::ControlModifier) != 0;
    m_pressShift = (e->modifiers() & Qt::ShiftModifier) != 0;

    // Evita que um estado de seleção deixado pela base (rubber band/arrasto de
    // seleção) continue ativo e estenda a seleção durante o movimento do mouse.
    setState(QAbstractItemView::NoState);

    if (e->button() != Qt::LeftButton || !m_pressItem) {
        QTreeWidget::mousePressEvent(e);
        return;
    }

    const QModelIndex idx = indexFromItem(m_pressItem);
    m_pressWasSelected = selectionModel()->isSelected(idx);
    if (m_pressCtrl) {
        // Ctrl+clique: alterna no release para permitir Ctrl+arrasto do grupo.
        selectionModel()->setCurrentIndex(idx, QItemSelectionModel::NoUpdate);
    } else if (m_pressShift) {
        // Shift+clique: remove da seleção.
        selectionModel()->select(
            idx, QItemSelectionModel::Deselect | QItemSelectionModel::Rows);
        selectionModel()->setCurrentIndex(idx, QItemSelectionModel::NoUpdate);
    } else {
        // Clique comum: reduz a seleção ao item pressionado, garantindo que o
        // arrasto não carregue a seleção anterior ("os de baixo").
        selectionModel()->select(
            idx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        selectionModel()->setCurrentIndex(idx, QItemSelectionModel::NoUpdate);
    }
    e->accept();
}

void PoolTree::mouseDoubleClickEvent(QMouseEvent* e) {
    // A base só emite itemDoubleClicked quando o pressedIndex coincide com o
    // item; como o nosso mousePressEvent não passa pela base, disparamos o
    // sinal à mão.
    if (e->button() == Qt::LeftButton) {
        e->accept();
        if (QTreeWidgetItem* it = itemAt(e->position().toPoint())) {
            const QString id = it->data(0, Qt::UserRole).toString();
            if (!id.isEmpty()) {
                emit mediaActivated(id);
                return;
            }
        }
    }
    QTreeWidget::mouseDoubleClickEvent(e);
}

void PoolTree::mouseMoveEvent(QMouseEvent* e) {
    const QPoint p = e->position().toPoint();
    if ((e->buttons() & Qt::LeftButton) && !m_dragging && m_pressItem
        && (p - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
        const QModelIndex idx = indexFromItem(m_pressItem);
        if (!selectionModel()->isSelected(idx))
            selectionModel()->select(
                idx, (m_pressCtrl ? QItemSelectionModel::Select
                                  : QItemSelectionModel::ClearAndSelect)
                         | QItemSelectionModel::Rows);
        m_dragging = true;
        qApp->installEventFilter(this);
        showDragIcon(e->globalPosition().toPoint());
        emit dragHover(e->globalPosition().toPoint());
        return;
    }
    // Com o botão esquerdo pressionado nós cuidamos de tudo (arrasto de mídia);
    // repassar à base deixaria ela estender a seleção conforme o cursor se move,
    // o que "levava junto" as mídias abaixo do ponto pressionado.
    if (!(e->buttons() & Qt::LeftButton))
        QTreeWidget::mouseMoveEvent(e);
}

bool PoolTree::eventFilter(QObject* obj, QEvent* ev) {
    if (!m_dragging) return QTreeWidget::eventFilter(obj, ev);
    if (ev->type() == QEvent::MouseMove) {
        const QPoint g = static_cast<QMouseEvent*>(ev)->globalPosition().toPoint();
        moveDragIcon(g);
        emit dragHover(g);
        return false;
    }
    if (ev->type() == QEvent::MouseButtonRelease) {
        const auto* me = static_cast<QMouseEvent*>(ev);
        if (me->button() == Qt::LeftButton) {
            const QPoint g = me->globalPosition().toPoint();
            cancelDrag();
            emit mediaDropped(selectedIds(), g);
            return true; // não deixa a base "finalizar" e limpar a seleção
        }
    }
    if (ev->type() == QEvent::MouseButtonPress || ev->type() == QEvent::WindowDeactivate) {
        cancelDrag();
        return true;
    }
    return QTreeWidget::eventFilter(obj, ev);
}

void PoolTree::mouseReleaseEvent(QMouseEvent* e) {
    hideDragIcon();
    if (m_dragging) {
        // O filtro global cuida do release (o cursor pode estar sobre a
        // timeline); aqui só evita o comportamento padrão.
        e->accept();
        return;
    }
    if (e->button() == Qt::LeftButton && m_pressItem) {
        if (m_pressCtrl) {
            // Ctrl+clique sem arrasto: alterna o item.
            const QModelIndex idx = indexFromItem(m_pressItem);
            selectionModel()->select(
                idx, (m_pressWasSelected ? QItemSelectionModel::Deselect
                                         : QItemSelectionModel::Select)
                         | QItemSelectionModel::Rows);
        }
        m_pressItem = nullptr;
        e->accept();
        return;
    }
    m_pressItem = nullptr;
    QTreeWidget::mouseReleaseEvent(e);
}

QStringList PoolTree::selectedIds() const {
    QStringList ids;
    const QList<QTreeWidgetItem*> items = selectedItems();
    for (const QTreeWidgetItem* it : items)
        ids << it->data(0, Qt::UserRole).toString();
    return ids;
}

void PoolTree::cancelDrag() {
    if (qApp) qApp->removeEventFilter(this);
    hideDragIcon();
    m_dragging = false;
    m_pressItem = nullptr;
    emit dragHoverCleared();
}

void PoolTree::showDragIcon(const QPoint& globalPos) {
    if (!m_dragIcon) {
        m_dragIcon = new QLabel(window());
        m_dragIcon->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_dragIcon->setAttribute(Qt::WA_ShowWithoutActivating);
        m_dragIcon->setMargin(2);
    }
    const QList<QTreeWidgetItem*> items = selectedItems();
    if (items.isEmpty()) return;
    QPixmap pm = makePoolDragPixmap(
        items.first()->icon(0).pixmap(96, 54), items.first()->text(0), items.size());
    m_dragIcon->setPixmap(pm);
    m_dragIcon->adjustSize();
    m_dragIcon->move(window()->mapFromGlobal(globalPos + QPoint(8, 8)));
    m_dragIcon->show();
    m_dragIcon->raise();
}

void PoolTree::moveDragIcon(const QPoint& globalPos) {
    if (m_dragIcon && m_dragIcon->isVisible())
        m_dragIcon->move(window()->mapFromGlobal(globalPos + QPoint(8, 8)));
}

void PoolTree::hideDragIcon() {
    if (m_dragIcon) m_dragIcon->hide();
}

void PoolList::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
    else
        e->ignore();
}

void PoolList::dragMoveEvent(QDragMoveEvent* e) {
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
    else
        e->ignore();
}

void PoolList::dropEvent(QDropEvent* e) {
    QStringList files;
    const QList<QUrl> urls = e->mimeData()->urls();
    for (const QUrl& u : urls)
        if (u.isLocalFile())
            files << u.toLocalFile();
    if (files.isEmpty()) { e->ignore(); return; }
    emit filesDropped(files);
    e->acceptProposedAction();
}

void PoolList::mousePressEvent(QMouseEvent* e) {
    m_pressPos = e->position().toPoint();
    m_pressItem = itemAt(m_pressPos);
    m_pressCtrl = (e->modifiers() & Qt::ControlModifier) != 0;
    m_pressShift = (e->modifiers() & Qt::ShiftModifier) != 0;
    m_dragging = false;
    m_bandActive = false;
    m_bandAdd = m_pressCtrl;

    // Nunca deixa o rubber band nativo da base começar: ele apareceria junto
    // com o nosso e o estado ficaria preso em DragSelectingState.
    setState(QAbstractItemView::NoState);

    if (e->button() == Qt::LeftButton) {
        e->accept();
        if (m_pressItem) {
            const QModelIndex idx = indexFromItem(m_pressItem);
            if (m_pressCtrl) {
                // Ctrl+clique: o toggle é aplicado no release (e no início do
                // arrasto, se virar arrasto), para poder arrastar o grupo.
                selectionModel()->setCurrentIndex(idx, QItemSelectionModel::NoUpdate);
            } else if (m_pressShift) {
                // Shift+clique: remove o item da seleção.
                selectionModel()->select(idx, QItemSelectionModel::Deselect);
                selectionModel()->setCurrentIndex(idx, QItemSelectionModel::NoUpdate);
            } else {
                // Clique comum: reduz a seleção ao item pressionado, para que o
                // arrasto não carregue a seleção anterior.
                selectionModel()->select(idx, QItemSelectionModel::ClearAndSelect);
                selectionModel()->setCurrentIndex(idx, QItemSelectionModel::NoUpdate);
            }
        } else {
            // Clique no vazio: seleção em caixa feita à mão (não chama a base,
            // senão o rubber band nativo apareceria junto).
            if (!m_band)
                m_band = new QRubberBand(QRubberBand::Rectangle, viewport());
            m_band->setGeometry(QRect(m_pressPos, QSize(1, 1)));
            m_band->hide();
        }
        return;
    }
    QListWidget::mousePressEvent(e);
}

void PoolList::mouseDoubleClickEvent(QMouseEvent* e) {
    // A base só emite itemDoubleClicked quando o pressedIndex coincide com o
    // item; como o nosso mousePressEvent não passa pela base, disparamos o
    // sinal à mão.
    if (e->button() == Qt::LeftButton) {
        e->accept();
        if (QListWidgetItem* it = itemAt(e->position().toPoint())) {
            const QString id = it->data(Qt::UserRole).toString();
            if (!id.isEmpty()) {
                emit mediaActivated(id);
                return;
            }
        }
    }
    QListWidget::mouseDoubleClickEvent(e);
}

void PoolList::mouseMoveEvent(QMouseEvent* e) {
    const QPoint p = e->position().toPoint();
    // Cruza o limiar de arrasto: passa a acompanhar o cursor globalmente via
    // filtro de eventos (funciona mesmo no Wayland, onde o grabMouse/cliente
    // é limitado). Nada do DnD do compositor é usado.
    if ((e->buttons() & Qt::LeftButton) && !m_dragging && !m_bandActive
        && (p - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
        if (m_pressItem) {
            if (m_pressCtrl) {
                // Um Ctrl+clique que virou arrasto: garante que o item entra na
                // seleção para o arrasto levá-lo junto com os demais.
                const QModelIndex idx = indexFromItem(m_pressItem);
                if (!selectionModel()->isSelected(idx))
                    selectionModel()->select(idx, QItemSelectionModel::Select);
            } else if (!selectionModel()->isSelected(indexFromItem(m_pressItem))) {
                // Garante que o item arrastado está na seleção (senão a soltura
                // viria com a lista vazia e nada seria adicionado).
                selectionModel()->select(indexFromItem(m_pressItem),
                                        QItemSelectionModel::Select);
            }
            m_dragging = true;
            qApp->installEventFilter(this);
            showDragIcon(e->globalPosition().toPoint());
            emit dragHover(e->globalPosition().toPoint());
        } else {
            m_bandActive = true;
            qApp->installEventFilter(this);
            updateBand(e->globalPosition().toPoint());
        }
    }
    // Com o botão esquerdo pressionado nós cuidamos de tudo (arrasto de mídia
    // ou caixa de seleção); repassar à base deixaria o rubber band nativo
    // aparecer junto e/ou mudaria a seleção durante o arrasto.
    if (!(e->buttons() & Qt::LeftButton))
        QListWidget::mouseMoveEvent(e);
}

bool PoolList::eventFilter(QObject* obj, QEvent* ev) {
    if (m_dragging) {
        if (ev->type() == QEvent::MouseMove) {
            const QPoint g = static_cast<QMouseEvent*>(ev)->globalPosition().toPoint();
            moveDragIcon(g);
            emit dragHover(g);
            return false;
        }
        if (ev->type() == QEvent::MouseButtonRelease) {
            const auto* me = static_cast<QMouseEvent*>(ev);
            if (me->button() == Qt::LeftButton) {
                const QPoint g = me->globalPosition().toPoint();
                cancelDrag();
                emit mediaDropped(selectedIds(), g);
                return true; // não deixa a base "finalizar" e limpar a seleção
            }
        }
        if (ev->type() == QEvent::MouseButtonPress || ev->type() == QEvent::WindowDeactivate) {
            // Novo clique (ou perda de foco) durante o arrasto: cancela sem soltar.
            cancelDrag();
            return true;
        }
    } else if (m_bandActive) {
        if (ev->type() == QEvent::MouseMove) {
            updateBand(static_cast<QMouseEvent*>(ev)->globalPosition().toPoint());
            return true;
        }
        if (ev->type() == QEvent::MouseButtonRelease) {
            const auto* me = static_cast<QMouseEvent*>(ev);
            if (me->button() == Qt::LeftButton) {
                finalizeBand();
                return true;
            }
        }
        if (ev->type() == QEvent::MouseButtonPress || ev->type() == QEvent::WindowDeactivate) {
            cancelBand();
            return true;
        }
    }
    return QListWidget::eventFilter(obj, ev);
}

void PoolList::mouseReleaseEvent(QMouseEvent* e) {
    hideDragIcon();
    if (m_dragging || m_bandActive) {
        // O filtro global cuida do release (o cursor pode estar sobre a
        // timeline ou fora da lista); aqui só evita o comportamento padrão.
        e->accept();
        return;
    }
    if (e->button() == Qt::LeftButton) {
        if (!m_pressItem) {
            // Clique simples no vazio (sem arrastar): limpa a seleção (Ctrl mantém).
            if (!(e->modifiers() & Qt::ControlModifier))
                clearSelection();
        } else if (m_pressCtrl) {
            // Ctrl+clique (sem arrasto): alterna o item na seleção, permitindo
            // selecionar várias mídias de uma em uma.
            selectionModel()->select(indexFromItem(m_pressItem),
                                     QItemSelectionModel::Toggle);
        }
        // Clique comum e Shift já foram resolvidos no press.
        e->accept();
        m_pressItem = nullptr;
        return;
    }
    QListWidget::mouseReleaseEvent(e);
}

void PoolList::cancelDrag() {
    if (qApp) qApp->removeEventFilter(this);
    hideDragIcon();
    m_dragging = false;
    m_pressItem = nullptr;
    emit dragHoverCleared();
}

void PoolList::updateBand(const QPoint& globalPos) {
    if (!m_band) return;
    const QPoint vp = viewport()->mapFromGlobal(globalPos);
    const QRect rect = QRect(m_pressPos, vp).normalized();
    m_band->setGeometry(rect);
    m_band->show();

    // Auto-scroll perto das bordas para selecionar listas longas.
    const int edge = 24;
    QScrollBar* sb = verticalScrollBar();
    if (vp.y() < edge)
        sb->setValue(sb->value() - 8);
    else if (vp.y() > viewport()->height() - edge)
        sb->setValue(sb->value() + 8);

    QItemSelection sel;
    for (int i = 0; i < count(); ++i) {
        QListWidgetItem* it = item(i);
        if (visualItemRect(it).intersects(rect)) {
            const QModelIndex idx = indexFromItem(it);
            sel.select(idx, idx);
        }
    }
    const auto flags = m_bandAdd ? QItemSelectionModel::Select
                                 : QItemSelectionModel::ClearAndSelect;
    selectionModel()->select(sel, flags);
}

void PoolList::finalizeBand() {
    if (qApp) qApp->removeEventFilter(this);
    if (m_band) m_band->hide();
    const QRect r = m_band ? m_band->geometry() : QRect(m_pressPos, QSize(0, 0));
    if (r.width() < 4 && r.height() < 4 && !m_bandAdd)
        clearSelection(); // clique simples no vazio: desfaz a seleção (Ctrl mantém)
    m_bandActive = false;
    m_pressItem = nullptr;
}

void PoolList::cancelBand() {
    if (qApp) qApp->removeEventFilter(this);
    if (m_band) m_band->hide();
    m_bandActive = false;
    m_pressItem = nullptr;
}

void PoolList::showDragIcon(const QPoint& globalPos) {
    if (!m_dragIcon) {
        // Miniatura que segue o cursor durante o arrasto. Filha da janela
        // principal (fica por cima da timeline) e transparente para o mouse
        // (não intercepta o clique/arrasto que está em andamento).
        m_dragIcon = new QLabel(window());
        m_dragIcon->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_dragIcon->setAttribute(Qt::WA_ShowWithoutActivating);
        m_dragIcon->setMargin(2);
    }
    const QPixmap pm = makeDragPixmap();
    if (pm.isNull()) return;
    m_dragIcon->setPixmap(pm);
    m_dragIcon->adjustSize();
    m_dragIcon->move(window()->mapFromGlobal(globalPos + QPoint(8, 8)));
    m_dragIcon->show();
    m_dragIcon->raise();
}

void PoolList::moveDragIcon(const QPoint& globalPos) {
    if (m_dragIcon && m_dragIcon->isVisible())
        m_dragIcon->move(window()->mapFromGlobal(globalPos + QPoint(8, 8)));
}

void PoolList::hideDragIcon() {
    if (m_dragIcon) m_dragIcon->hide();
}

QPixmap PoolList::makeDragPixmap() const {
    const QList<QListWidgetItem*> items = selectedItems();
    if (items.isEmpty()) return QPixmap();
    return makePoolDragPixmap(
        items.first()->icon().pixmap(96, 54), items.first()->text(), items.size());
}

QStringList PoolList::selectedIds() const {
    QStringList ids;
    for (const QListWidgetItem* it : selectedItems())
        ids << it->data(Qt::UserRole).toString();
    return ids;
}

MediaPoolWidget::MediaPoolWidget(QWidget* parent) : QWidget(parent) {
    m_list = new PoolList(this);
    m_tree = new PoolTree(this);
    // Repassa o arrasto manual das duas visualizações para a janela principal,
    // que liga ao feedback e à soltura na timeline.
    connect(m_list, &PoolList::dragHover, this, &MediaPoolWidget::dragHover);
    connect(m_list, &PoolList::dragHoverCleared, this, &MediaPoolWidget::dragHoverCleared);
    connect(m_list, &PoolList::mediaDropped, this, &MediaPoolWidget::mediaDropped);
    connect(m_tree, &PoolTree::dragHover, this, &MediaPoolWidget::dragHover);
    connect(m_tree, &PoolTree::dragHoverCleared, this, &MediaPoolWidget::dragHoverCleared);
    connect(m_tree, &PoolTree::mediaDropped, this, &MediaPoolWidget::mediaDropped);
    // Importa arquivos arrastados do sistema para o painel.
    connect(m_list, &PoolList::filesDropped, this, &MediaPoolWidget::importPaths);
    connect(m_tree, &PoolTree::filesDropped, this, &MediaPoolWidget::importPaths);
    setAcceptDrops(true);

    // Pilha de visualizações: ÍCONES (padrão) e LISTA (colunas).
    m_stack = new QStackedWidget(this);
    m_stack->addWidget(m_list);
    m_stack->addWidget(m_tree);
    m_stack->setCurrentWidget(m_list);

    const QColor acc = themeColors().accent;
    m_list->setStyleSheet(QStringLiteral(
        "QListWidget { background:%1; border:1px solid %2; border-radius:4px; padding:4px; }"
        "QListWidget::item { border-radius:6px; padding:4px; color:%3; }"
        "QListWidget::item:hover { background:rgba(255,255,255,14); }"
        "QListWidget::item:selected { background:rgba(%4,%5,%6,85); border:1px solid %7; color:#ffffff; }")
        .arg(themeColors().trackBg.name(), themeColors().inputBorder.name(),
             themeColors().text.name())
        .arg(acc.red()).arg(acc.green()).arg(acc.blue())
        .arg(acc.name()));
    m_tree->setStyleSheet(QStringLiteral(
        "QTreeWidget { background:%1; border:1px solid %2; border-radius:4px; }"
        "QTreeWidget::item { height:28px; }"
        "QTreeWidget::item:selected { background:rgba(%3,%4,%5,90); color:#ffffff; }")
        .arg(themeColors().trackBg.name(), themeColors().inputBorder.name())
        .arg(acc.red()).arg(acc.green()).arg(acc.blue()));

    // Duplo clique em qualquer visualização: abre no Source Monitor (fluxo
    // Premiere — In/Out + Insert/Overwrite). Inserir direto no playhead
    // continua no menu de contexto e no arrasto para a timeline.
    connect(m_list, &PoolList::mediaActivated, this, &MediaPoolWidget::mediaToSource);
    connect(m_tree, &PoolTree::mediaActivated, this, &MediaPoolWidget::mediaToSource);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_list, &QWidget::customContextMenuRequested, this,
            &MediaPoolWidget::showPoolContextMenu);
    connect(m_tree, &QWidget::customContextMenuRequested, this,
            &MediaPoolWidget::showPoolContextMenu);
    connect(&MediaCache::instance(), &MediaCache::thumbnailReady,
            this, &MediaPoolWidget::onThumbReady);
    connect(&MediaCache::instance(), &MediaCache::coverReady,
            this, &MediaPoolWidget::onCoverReady);

    // Barra inferior estilo Premiere: busca à esquerda; ações e o par
    // Lista/Ícones à direita.
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(tr("Buscar mídia…"));
    m_search->setClearButtonEnabled(true);
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString& s) {
        m_filter = s.trimmed();
        refresh();
    });

    auto* addBtn = new QPushButton(tr("Adicionar"), this);
    auto* genBtn = new QPushButton(tr("Gerador"), this);
    m_removeBtn = new QPushButton(tr("Remover"), this);
    addBtn->setToolTip(tr("Importar mídia (Ctrl+I)"));
    m_removeBtn->setToolTip(tr("Remover a mídia selecionada do projeto"));
    genBtn->setToolTip(tr("Criar mídia gerada (cor sólida, como no Vegas)"));
    connect(addBtn, &QPushButton::clicked, this, &MediaPoolWidget::addFiles);
    connect(m_removeBtn, &QPushButton::clicked, this, &MediaPoolWidget::removeSelected);
    connect(genBtn, &QPushButton::clicked, this, &MediaPoolWidget::addGenerator);

    auto* listBtn = new QToolButton(this);
    listBtn->setText(tr("Lista"));
    listBtn->setCheckable(true);
    listBtn->setToolTip(tr("Visualização em lista (colunas, como o Premiere)"));
    auto* iconBtn = new QToolButton(this);
    iconBtn->setText(tr("Ícones"));
    iconBtn->setCheckable(true);
    iconBtn->setChecked(true);
    iconBtn->setToolTip(tr("Visualização em ícones (grade)"));
    m_viewGroup = new QButtonGroup(this);
    m_viewGroup->setExclusive(true);
    m_viewGroup->addButton(listBtn);
    m_viewGroup->addButton(iconBtn);
    connect(listBtn, &QToolButton::clicked, this, [this]() {
        m_stack->setCurrentWidget(m_tree);
        updateStatusLabel();
    });
    connect(iconBtn, &QToolButton::clicked, this, [this]() {
        m_stack->setCurrentWidget(m_list);
        updateStatusLabel();
    });

    m_statusLabel = new QLabel(this);
    m_statusLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    auto* bottom = new QHBoxLayout;
    bottom->setContentsMargins(0, 0, 0, 0);
    bottom->setSpacing(4);
    bottom->addWidget(m_search, 1);
    bottom->addWidget(addBtn);
    bottom->addWidget(genBtn);
    bottom->addWidget(m_removeBtn);
    bottom->addWidget(listBtn);
    bottom->addWidget(iconBtn);
    bottom->addWidget(m_statusLabel);

    m_importBar = new QProgressBar(this);
    m_importBar->setRange(0, 100);
    m_importBar->setValue(0);
    // Mostra "X/N" — em importação de muitos arquivos grandes o usuário vê
    // o probe avançando (o resto — proxy/thumbs/picos — tem os próprios
    // indicadores na statusBar).
    m_importBar->setTextVisible(true);
    m_importBar->setFixedHeight(16);
    m_importBar->setFormat(tr("Importando %v/%m"));
    m_importBar->hide();

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->setSpacing(4);
    lay->addWidget(m_stack, 1);
    lay->addWidget(m_importBar);
    lay->addLayout(bottom);

    // Contador de itens/seleção no rodapé (como o painel Project).
    connect(m_list->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, [this]() { updateStatusLabel(); });
    connect(m_tree->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, [this]() { updateStatusLabel(); });
}

void MediaPoolWidget::setProject(Project* p) {
    m_project = p;
    refresh();
}

void MediaPoolWidget::refreshFromProject() {
    refresh();
}

void MediaPoolWidget::refresh() {
    const QStringList selIds = currentSelection();
    m_list->clear();
    m_tree->clear();
    if (!m_project) { updateStatusLabel(); return; }
    if (m_audioIcon.isNull()) m_audioIcon = makeAudioIconPixmap().toImage();
    if (m_videoPlaceholder.isNull()) m_videoPlaceholder = makePlaceholderPixmap().toImage();
    // Agrupa os pedidos de thumb por arquivo: um único lote por caminho em vez
    // de uma decodificação isolada por item (bem mais rápido ao importar N vídeos).
    QHash<QString, QList<double>> wantByFile;
    QStringList wantCover; // áudios pedindo capa embutida (um por arquivo)
    for (const MediaItem& m : m_project->media) {
        if (!m_filter.isEmpty() && !m.name.contains(m_filter, Qt::CaseInsensitive))
            continue;
        QString tags;
        if (m.hasVideo) tags += QString("Vídeo %1x%2  ·  ").arg(m.width).arg(m.height);
        if (m.hasAudio) {
            if (m.audioStreams > 1)
                tags += QString("Áudio × %1  ·  ").arg(m.audioStreams);
            else
                tags += "Áudio  ·  ";
            if (m.audioChannels.size() == m.audioStreams) {
                QStringList chs;
                for (int c : m.audioChannels) chs << QString::number(c);
                tags += QString("%1 canais/faixa  ·  ").arg(chs.join("/"));
            }
        }
        if (QFileInfo(m.filePath).suffix().compare(QLatin1String("mkv"), Qt::CaseInsensitive) == 0)
            tags += QString("[MKV experimental]  ·  ");
        const QString tooltip = m.isSolid ? tr("Mídia gerada (gerador)") : m.filePath;
        const QString fullText = QString("%1\n%2%3").arg(m.name, tags, formatDuration(m.duration));

        // Miniatura crua (base para as duas visualizações).
        QImage thumb;
        if (m.isSolid) {
            // Gerador de mídia: ícone com o padrão gerado, sem thumb.
            const int iw = qBound(16, m.width > 0 ? m.width : 96, 96);
            const int ih = qBound(9, m.height > 0 ? m.height : 54, 54);
            thumb = generatorFrame(m, iw, ih);
        } else if (m.hasVideo) {
            if (m_thumbs.contains(m.id)) {
                thumb = m_thumbs.value(m.id);
            } else {
                thumb = m_videoPlaceholder;
                const double t = poolThumbTime(m.duration);
                MediaCache& cache = MediaCache::instance();
                const QImage img = cache.thumb(m.filePath, t);
                if (!img.isNull()) {
                    setThumb(m.id, img);
                    thumb = img;
                } else {
                    wantByFile[m.filePath].append(t);
                }
            }
        } else {
            // Áudio: capa embutida (attached pic) quando o arquivo tiver;
            // sem capa cai no ícone genérico de sempre. Mesmo caminho
            // assíncrono das thumbs de vídeo (requestCover → coverReady).
            if (m_thumbs.contains(m.id)) {
                thumb = m_thumbs.value(m.id);
            } else {
                thumb = m_audioIcon;
                MediaCache& cache = MediaCache::instance();
                const QImage cover = cache.cover(m.filePath);
                if (!cover.isNull()) {
                    setThumb(m.id, cover);
                    thumb = cover;
                } else if (!wantCover.contains(m.filePath)) {
                    wantCover.append(m.filePath);
                }
            }
        }
        if (thumb.isNull()) thumb = m_videoPlaceholder;
        // Capa de áudio: recorta ao centro até o aspecto do card antes de
        // emoldurar. Vídeo e gerador já vêm no aspecto certo e não cortam
        // (letterbox de vídeo vertical é intencional).
        const bool cropCover = !m.hasVideo && !m.isSolid;
        const QImage gridSrc = cropCover ? coverFill(thumb, kGridThumbSize) : thumb;
        const QImage nameSrc = cropCover ? coverFill(thumb, QSize(44, 25)) : thumb;

        // Visualização em ÍCONES (grade).
        auto* it = new QListWidgetItem();
        it->setIcon(makeGridThumb(gridSrc, m.duration, kGridThumbSize));
        it->setText(fullText);
        it->setData(Qt::UserRole, m.id);
        it->setToolTip(tooltip);
        m_list->addItem(it);

        // Visualização em LISTA (colunas estilo painel Project do Premiere).
        const double fps = m.fps > 0.0 ? m.fps
                         : (m_project->fps > 0 ? (double)m_project->fps : 30.0);
        auto* tr = new QTreeWidgetItem(m_tree);
        tr->setIcon(0, makeNameIcon(thumb, QSize(44, 25)));
        tr->setText(0, m.name);
        tr->setText(1, m.hasVideo ? fmtFrameRate(m.fps) : QString());
        tr->setText(2, poolTc(0.0, fps));
        tr->setText(3, poolTc(m.duration, fps));
        tr->setText(4, poolTc(m.duration, fps));
        tr->setText(5, videoInfoLabel(m));
        tr->setText(6, audioInfoLabel(m));
        tr->setData(0, Qt::UserRole, m.id);
        tr->setToolTip(0, tooltip);
    }
    restoreSelection(selIds);
    updateStatusLabel();
    for (auto it = wantByFile.constBegin(); it != wantByFile.constEnd(); ++it)
        MediaCache::instance().requestThumbs(it.key(), it.value());
    // Capas embutidas: um pedido por ARQUIVO (vários itens podem apontar
    // para o mesmo mp3). O cache marca falha quando não há capa, então
    // refazer a lista não re-pede o que já sabemos que não existe.
    for (const QString& f : wantCover)
        MediaCache::instance().requestCover(f);
}

void MediaPoolWidget::updateStatusLabel() {
    if (!m_statusLabel) return;
    const int total = m_project ? m_project->media.size() : 0;
    int sel = 0;
    if (m_stack && m_stack->currentWidget() == m_tree)
        sel = m_tree->selectedItems().size();
    else if (m_list)
        sel = m_list->selectedItems().size();
    if (sel > 0)
        m_statusLabel->setText(tr("%1 itens · %2 selecionados").arg(total).arg(sel));
    else
        m_statusLabel->setText(tr("%1 itens").arg(total));
}

QStringList MediaPoolWidget::currentSelection() const {
    QStringList ids;
    if (m_stack && m_stack->currentWidget() == m_tree) {
        const QList<QTreeWidgetItem*> items = m_tree->selectedItems();
        for (const QTreeWidgetItem* it : items)
            ids << it->data(0, Qt::UserRole).toString();
    } else if (m_list) {
        const QList<QListWidgetItem*> items = m_list->selectedItems();
        for (const QListWidgetItem* it : items)
            ids << it->data(Qt::UserRole).toString();
    }
    return ids;
}

void MediaPoolWidget::restoreSelection(const QStringList& ids) {
    if (ids.isEmpty()) return;
    if (m_stack && m_stack->currentWidget() == m_tree) {
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            QTreeWidgetItem* it = m_tree->topLevelItem(i);
            if (ids.contains(it->data(0, Qt::UserRole).toString()))
                it->setSelected(true);
        }
    } else if (m_list) {
        for (int i = 0; i < m_list->count(); ++i) {
            QListWidgetItem* it = m_list->item(i);
            if (ids.contains(it->data(Qt::UserRole).toString()))
                it->setSelected(true);
        }
    }
}

void MediaPoolWidget::onThumbReady(const QString& filePath, double seconds) {
    if (!m_project) return;
    const QImage img = MediaCache::instance().thumb(filePath, seconds);
    if (img.isNull()) return;
    for (const MediaItem& m : m_project->media) {
        if (m.hasVideo && m.filePath == filePath && !m_thumbs.contains(m.id))
            setThumb(m.id, img);
    }
}

// Capa embutida pronta: só nos itens de ÁUDIO do arquivo. Um vídeo com
// capa embutida continua com a thumb de vídeo (o probe já ignora a capa
// lá) — aqui não dá para confundir.
void MediaPoolWidget::onCoverReady(const QString& filePath) {
    if (!m_project) return;
    const QImage img = MediaCache::instance().cover(filePath);
    if (img.isNull()) return; // sem capa: fica o ícone genérico
    for (const MediaItem& m : m_project->media) {
        if (!m.hasVideo && !m.isSolid && m.filePath == filePath
            && !m_thumbs.contains(m.id))
            setThumb(m.id, img);
    }
}

void MediaPoolWidget::setThumb(const QString& mediaId, const QImage& img) {
    if (img.isNull()) return;
    m_thumbs.insert(mediaId, img);
    const MediaItem* mi = nullptr;
    if (m_project)
        for (const MediaItem& m : m_project->media)
            if (m.id == mediaId) { mi = &m; break; }
    const double dur = mi ? mi->duration : 0.0;
    const bool isVideo = mi ? mi->hasVideo : true;
    // Vídeo e capa de áudio usam o MESMO card da grade (arredondado, com
    // duração). A capa é quadrada → recorta ao centro antes de emoldurar,
    // senão o KeepAspectRatio deixaria barras lateriais.
    const QImage gridSrc = isVideo ? img : coverFill(img, kGridThumbSize);
    const QImage nameSrc = isVideo ? img : coverFill(img, QSize(44, 25));
    const QIcon gridIc = makeGridThumb(gridSrc, dur, kGridThumbSize);
    const QIcon nameIc = makeNameIcon(nameSrc, QSize(44, 25));
    for (int i = 0; i < m_list->count(); ++i) {
        QListWidgetItem* it = m_list->item(i);
        if (it && it->data(Qt::UserRole).toString() == mediaId)
            it->setIcon(gridIc);
    }
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* it = m_tree->topLevelItem(i);
        if (it && it->data(0, Qt::UserRole).toString() == mediaId)
            it->setIcon(0, nameIc);
    }
}

void MediaPoolWidget::addFiles() {
    if (!m_project) return;
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Importar mídia"), QString(),
        tr("Vídeo e áudio (*.mp4 *.mov *.mkv *.avi *.webm *.m4v *.ts *.flv *.wmv "
           "*.3gp *.mpg *.mpeg *.ogv *.mts *.m2ts *.vob "
           "*.mp3 *.wav *.aac *.flac *.ogg *.m4a *.opus *.wma *.aiff *.aif *.au "
           "*.ac3 *.amr *.ape *.caf *.dts *.mka *.mid *.midi *.mp2 *.oga *.spx "
           "*.w64 *.wv *.alac *.mp1 *.mpa *.ra *.wpl *.tta *.tak *.shn);;"
           "Imagens (*.jpg *.jpeg *.png *.bmp *.gif *.webp *.tif *.tiff *.svg);;"
           "Todos os arquivos (*)"));
    if (files.isEmpty()) return;
    importPaths(files);
}

// Importa uma lista de arquivos (botão Adicionar ou arrastar do sistema).
// .obj NÃO é mídia: vai para a Mesa como malha 3D (sinal objImportRequested).
void MediaPoolWidget::importPaths(const QStringList& files) {
    if (!m_project || files.isEmpty()) return;

    QStringList mediaFiles;
    QStringList objFiles;
    QStringList blendFiles;
    for (const QString& f : files) {
        if (f.endsWith(QLatin1String(".obj"), Qt::CaseInsensitive))
            objFiles.append(f);
        else if (f.endsWith(QLatin1String(".blend"), Qt::CaseInsensitive))
            blendFiles.append(f);
        else
            mediaFiles.append(f);
    }
    if (!objFiles.isEmpty())
        emit objImportRequested(objFiles);
    if (!blendFiles.isEmpty())
        emit blendImportRequested(blendFiles);
    if (mediaFiles.isEmpty()) {
        emit importFinished(0, 0);
        return;
    }

    emit editStart();

    auto* watcher = new QFutureWatcher<ProbeResult>(this);
    connect(watcher, &QFutureWatcher<ProbeResult>::finished, this, [this, watcher]() {
        const auto results = watcher->future().results();
        int added = 0;
        int invalid = 0;
        int skipped = 0;
        // Dedupe por CAMINHO: uma "atualização da central de mídia"
        // (reimportar a pasta/arquivo que já está no projeto) NÃO cria item
        // novo — mídias já presentes são ignoradas (antes duplicavam a cada
        // reimport). Também protege contra repetições DENTRO do lote.
        QStringList existingPaths;
        for (const MediaItem& em : m_project->media)
            existingPaths.append(em.filePath);
        QStringList imported;
        bool has4k = false;
        for (const ProbeResult& r : results) {
            if (existingPaths.contains(r.path)) {
                ++skipped;
                continue;
            }
            const MediaInfo& info = r.info;
            if (!info.hasVideo && !info.hasAudio) {
                ++invalid;
                // .obj já é tratado à parte; aqui só mídia de verdade.
                QMessageBox::warning(this, tr("Mídia inválida"),
                                     tr("Não foi possível ler o arquivo:\n%1").arg(r.path));
                continue;
            }
            // 4K+ em VÍDEO (fotos grandes são decodificadas uma vez e ficam
            // em cache — não engasgam o preview).
            if (info.hasVideo && info.duration > 0.0
                && qMax(info.width, info.height) >= 3840)
                has4k = true;
            MediaItem m;
            m.id = newId();
            m.filePath = r.path;
            m.name = QFileInfo(r.path).completeBaseName();
            m.duration = info.duration;
            m.width = info.width;
            m.height = info.height;
            m.fps = info.fps;
            m.hasVideo = info.hasVideo;
            m.hasAudio = info.hasAudio;
            m.audioStreams = info.audioStreams;
            m.audioChannels = info.audioChannels;
            m_project->media.append(m);
            existingPaths.append(r.path); // intra-lote também não duplica
            imported.append(r.path);
            // Gera proxy em background para mídia alta (2K+) — o preview passa
            // a decodificar o proxy (rápido) sem travar a UI. Reusa o resultado
            // do probe acima (sem re-probar na UI thread).
            if (m.hasVideo)
                ProxyManager::instance().probeAndQueue(r.path, true, info.width);
            ++added;
        }
        if (skipped > 0)
            QMessageBox::information(
                this, tr("Mídia já presente"),
                tr("%1 arquivo(s) já estavam no projeto e foram ignorados.")
                    .arg(skipped));
        SettingsDialog::warnMkvIfNeeded(this, imported);
        SettingsDialog::warn4kIfNeeded(this, has4k);
        if (added > 0) {
            refresh();
            emit mediaAdded(QString());
        }
        m_importBar->hide();
        emit importFinished(added, invalid);
        watcher->deleteLater();
    });
    connect(watcher, &QFutureWatcher<ProbeResult>::progressValueChanged, this,
            [this, mediaFiles](int v) {
        m_importBar->setValue(v);
        emit importProgress(v);
    });

    emit importStarted();
    m_importBar->setRange(0, mediaFiles.size());
    m_importBar->setValue(0);
    m_importBar->show();
    watcher->setFuture(QtConcurrent::mapped(mediaFiles, probeFile));
}

// Geradores de mídia (estilo Vegas): cria mídia virtual sem arquivo que pode
// ser arrastada para a timeline — cor sólida, gradiente, checkerboard ou
// ruído (grão). Menu com cores rápidas + personalizadas.
void MediaPoolWidget::addGenerator() {
    if (!m_project) return;
    QMenu menu(this);
    struct Quick { QString name; QColor color; };
    const QList<Quick> quicks = {
        {tr("Vermelho"), QColor(255, 0, 0)},
        {tr("Verde"), QColor(0, 180, 0)},
        {tr("Azul"), QColor(0, 90, 255)},
        {tr("Amarelo"), QColor(255, 220, 0)},
        {tr("Branco"), QColor(255, 255, 255)},
        {tr("Preto"), QColor(0, 0, 0)},
        {tr("Laranja"), QColor(255, 130, 0)},
    };
    QMenu* solidMenu = menu.addMenu(tr("Cor sólida"));
    QAction* pick = solidMenu->addAction(tr("Personalizada…"));
    QHash<QAction*, QColor> actions;
    for (const Quick& q : quicks) {
        QAction* a = solidMenu->addAction(q.name);
        actions.insert(a, q.color);
    }
    QAction* gradAct = menu.addAction(tr("Gradiente…"));
    QAction* checkAct = menu.addAction(tr("Checkboard…"));
    QAction* noiseAct = menu.addAction(tr("Ruído (grão)…"));
    QMenu* shapeMenu = menu.addMenu(tr("Forma"));
    QAction* shapeRect = shapeMenu->addAction(tr("Retângulo…"));
    QAction* shapeEllipse = shapeMenu->addAction(tr("Elipse…"));
    QAction* chosen = menu.exec(QCursor::pos());

    MediaItem m;
    auto setupBase = [this, &m]() {
        m.id = newId();
        m.isSolid = true;
        m.hasVideo = true;
        m.width = m_project->width;
        m.height = m_project->height;
        m.duration = m_project->duration() > 0 ? m_project->duration() : 5.0;
    };

    if (chosen == pick || actions.contains(chosen)) {
        QColor color;
        if (chosen == pick) {
            color = QColorDialog::getColor(Qt::black, this, tr("Cor da mídia"));
            if (!color.isValid()) return;
            color.setAlpha(255);
        } else {
            color = actions.value(chosen);
        }
        QString hex = color.name().toUpper();
        m.generator = QString();
        m.solidColor = color;
        m.name = tr("Cor %1").arg(hex.startsWith(QLatin1Char('#')) ? hex.mid(1) : hex);
    } else if (chosen == gradAct) {
        QColor a = QColorDialog::getColor(QColor(255, 255, 255), this, tr("Cor inicial do gradiente"));
        if (!a.isValid()) return;
        QColor b = QColorDialog::getColor(Qt::black, this, tr("Cor final do gradiente"));
        if (!b.isValid()) return;
        m.generator = QStringLiteral("gradient");
        m.solidColor = a;
        m.solidColor2 = b;
        m.name = tr("Gradiente");
    } else if (chosen == checkAct) {
        QColor a = QColorDialog::getColor(Qt::black, this, tr("Cor 1 do checkboard"));
        if (!a.isValid()) return;
        QColor b = QColorDialog::getColor(Qt::white, this, tr("Cor 2 do checkboard"));
        if (!b.isValid()) return;
        bool ok = false;
        const int cells = QInputDialog::getInt(this, tr("Checkboard"),
                                               tr("Células por lado:"), 8, 2, 64, 1, &ok);
        if (!ok) return;
        m.generator = QStringLiteral("checkerboard");
        m.solidColor = a;
        m.solidColor2 = b;
        m.genCells = cells;
        m.name = tr("Checkboard %1×%1").arg(cells);
    } else if (chosen == noiseAct) {
        QColor a = QColorDialog::getColor(Qt::black, this, tr("Cor do ruído"));
        if (!a.isValid()) return;
        QColor b = QColorDialog::getColor(Qt::white, this, tr("Cor do grão"));
        if (!b.isValid()) return;
        m.generator = QStringLiteral("noise");
        m.solidColor = a;
        m.solidColor2 = b;
        m.name = tr("Ruído");
    } else if (chosen == shapeRect || chosen == shapeEllipse) {
        const QColor fill = QColorDialog::getColor(QColor(230, 60, 60), this,
                                                   tr("Cor da forma"));
        if (!fill.isValid()) return;
        m.generator = QStringLiteral("shape");
        m.shapeType = (chosen == shapeEllipse) ? QStringLiteral("ellipse")
                                               : QStringLiteral("rect");
        m.solidColor = fill;
        m.solidColor2 = QColor(255, 255, 255);
        m.shapeW = 0.5;
        m.shapeH = 0.5;
        m.name = (chosen == shapeEllipse) ? tr("Elipse") : tr("Retângulo");
    } else {
        return;
    }

    setupBase();
    emit editStart();
    m_project->media.append(m);
    refresh();
    emit mediaAdded(m.id);
}

// Arrastar arquivos do sistema sobre o painel (fora da lista) também importa.
void MediaPoolWidget::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
    else
        e->ignore();
}

void MediaPoolWidget::dragMoveEvent(QDragMoveEvent* e) {
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
    else
        e->ignore();
}

void MediaPoolWidget::dropEvent(QDropEvent* e) {
    QStringList files;
    const QList<QUrl> urls = e->mimeData()->urls();
    for (const QUrl& u : urls)
        if (u.isLocalFile())
            files << u.toLocalFile();
    if (files.isEmpty()) { e->ignore(); return; }
    importPaths(files);
    e->acceptProposedAction();
}

void MediaPoolWidget::removeSelected() {
    if (!m_project) return;
    QStringList ids;
    const QList<QListWidgetItem*> lItems = m_list->selectedItems();
    for (const QListWidgetItem* it : lItems)
        ids << it->data(Qt::UserRole).toString();
    const QList<QTreeWidgetItem*> tItems = m_tree->selectedItems();
    for (const QTreeWidgetItem* it : tItems)
        ids << it->data(0, Qt::UserRole).toString();
    ids.removeDuplicates();
    if (ids.isEmpty()) return;
    emit editStart();
    for (const QString& id : ids) {
        m_thumbs.remove(id);
        for (int i = 0; i < m_project->media.size(); ++i) {
            if (m_project->media[i].id == id) {
                m_project->media.removeAt(i);
                break;
            }
        }
        const auto removeClip = [id](Track& t) {
            t.clips.erase(std::remove_if(t.clips.begin(), t.clips.end(),
                                         [id](const Clip& c) { return c.mediaId == id; }),
                          t.clips.end());
        };
        for (Track& t : m_project->videoTracks) removeClip(t);
        for (Track& t : m_project->audioTracks) removeClip(t);
    }
    refresh();
    emit mediaChanged();
}

// Menu de contexto da pool: inserir no playhead (comportamento antigo do
// duplo clique) ou abrir no Source Monitor.
void MediaPoolWidget::showPoolContextMenu(const QPoint& globalPos) {
    QWidget* view = qobject_cast<QWidget*>(sender());
    if (!view) return;
    QStringList ids;
    if (auto* list = qobject_cast<QListWidget*>(view)) {
        const QList<QListWidgetItem*> items = list->selectedItems();
        for (const QListWidgetItem* it : items)
            ids << it->data(Qt::UserRole).toString();
        if (ids.isEmpty()) {
            if (auto* hit = list->itemAt(globalPos))
                ids << hit->data(Qt::UserRole).toString();
        }
    } else if (auto* tree = qobject_cast<QTreeWidget*>(view)) {
        const QList<QTreeWidgetItem*> items = tree->selectedItems();
        for (const QTreeWidgetItem* it : items)
            ids << it->data(0, Qt::UserRole).toString();
        if (ids.isEmpty()) {
            if (auto* hit = tree->itemAt(globalPos))
                ids << hit->data(0, Qt::UserRole).toString();
        }
    }
    ids.removeDuplicates();
    if (ids.isEmpty()) return;

    QMenu menu(view);
    if (ids.size() == 1) {
        QAction* srcAct = menu.addAction(tr("Abrir no Source"));
        srcAct->setToolTip(tr("Carrega no Source Monitor para marcar In/Out e inserir"));
        connect(srcAct, &QAction::triggered, this, [this, ids]() {
            emit mediaToSource(ids.first());
        });
    }
    QAction* insAct = menu.addAction(tr("Inserir no playhead"));
    connect(insAct, &QAction::triggered, this, [this, ids]() {
        for (const QString& id : ids) emit mediaToTimeline(id);
    });
    menu.exec(view->mapToGlobal(globalPos));
}
