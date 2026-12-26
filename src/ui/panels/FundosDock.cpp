// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/panels/FundosDock.h"

#include "colombina/models/Project.h"
#include "colombina/render/BackgroundBaker.h"
#include "laartman/Decoder.h"
#include "ui/core/Theme.h"
#include "ui/timeline/TimelineWidget.h"

#include <QApplication>
#include <QFontMetrics>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrent>

#include <QDebug>

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QEnterEvent>
#endif

namespace {

QColor hx(const char* s) { return QColor(QString::fromLatin1(s)); }

// Card da biblioteca: desenha o PRÓPRIO padrão na miniatura. Como o
// padrão é uma função pura e barata no tamanho do card, animar é só
// incrementar o índice de quadro — nenhum vídeo é decodificado aqui.
class FundosCard : public QWidget {
public:
    FundosCard(FundosDock* dock, int index, const QString& name, QWidget* parent)
        : QWidget(parent), m_dock(dock), m_index(index), m_name(name) {
        setObjectName(QStringLiteral("fundoCard_%1").arg(index));
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        setToolTip(name);
        setMinimumSize(sizeHint());
        if (QTimer* t = dock->thumbTimer())
            connect(t, &QTimer::timeout, this, [this]() { tick(); });
    }

    // Nunca encolhe: com 3 colunas o scroll aparece se faltar espaço.
    QSize sizeHint() const override { return {140, 108}; }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setPen(QPen(m_hover ? themeColors().accent : themeColors().inputBorder,
                      m_hover ? 1.4 : 1.0));
        p.setBrush(m_hover ? themeColors().ctrlHover
                           : themeColors().expressCardBg);
        p.drawRoundedRect(r, 6, 6);

        // ── área da miniatura, cantos arredondados ──
        const QRectF th = r.adjusted(4, 4, -4, -20);
        QPainterPath clip;
        clip.addRoundedRect(th, 4, 4);
        p.save();
        p.setClipPath(clip);
        const FundoSpec& s = m_dock->spec(m_index);
        const QImage bg = Backgrounds::draw(
            s.id, s.p, m_fi / double(Backgrounds::kLoopFps),
            qMax(1, int(th.width())), qMax(1, int(th.height())));
        if (!bg.isNull()) p.drawImage(th, bg);
        else p.fillRect(th, themeColors().monitorBg);
        p.restore();

        p.setPen(QPen(QColor(0, 0, 0, 90), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(th, 4, 4);

        // ── nome ──
        p.setPen(m_hover ? themeColors().text : themeColors().expressDescText);
        QFont f = font();
        f.setPointSizeF(7.6);
        f.setBold(true);
        p.setFont(f);
        const double labelTop = th.bottom() + 4;
        const QRectF lr(r.left() + 5, labelTop, r.width() - 10,
                        r.bottom() - labelTop - 3);
        p.drawText(lr, Qt::AlignCenter | Qt::TextSingleLine,
                   QFontMetrics(f).elidedText(m_name, Qt::ElideRight,
                                              qMax(8, int(lr.width()))));
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    void enterEvent(QEnterEvent*) override { m_hover = true; update(); }
#else
    void enterEvent(QEvent*) override { m_hover = true; update(); }
#endif
    void leaveEvent(QEvent*) override { m_hover = false; update(); }

    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() != Qt::LeftButton) {
            QWidget::mousePressEvent(e);
            return;
        }
        e->accept();
        m_dock->cardPressed(m_index, e->globalPosition().toPoint());
    }

    void mouseMoveEvent(QMouseEvent* e) override {
        if (e->buttons() & Qt::LeftButton)
            m_dock->cardMoved(e->globalPosition().toPoint());
        QWidget::mouseMoveEvent(e);
    }

    void mouseReleaseEvent(QMouseEvent* e) override {
        if (e->button() != Qt::LeftButton) {
            QWidget::mouseReleaseEvent(e);
            return;
        }
        e->accept();
        m_dock->cardReleased(m_index, e->globalPosition().toPoint());
    }

    // O Qt entrega o double-click NO LUGAR do segundo press — por isso o
    // dock precisa do press refeito aqui, senão o estado de arrasto fica
    // vazio se o usuário segurar e arrastar a partir do 2º clique.
    void mouseDoubleClickEvent(QMouseEvent* e) override {
        if (e->button() != Qt::LeftButton) {
            QWidget::mouseDoubleClickEvent(e);
            return;
        }
        e->accept();
        m_dock->cardDoubleClicked(m_index, e->globalPosition().toPoint());
    }

private:
    // As miniaturas animam o tempo todo enquanto o dock está visível (são
    // ~130×80 px: vinte e poucos cards custam menos que um quadro de
    // 1080p). O timer para sozinho no hideEvent do dock.
    void tick() {
        if (!isVisible()) return;
        m_fi = (m_fi + 1) % Backgrounds::kLoopFrames;
        update();
    }

    FundosDock* m_dock = nullptr;
    int m_index = 0;
    QString m_name;
    int m_fi = 0;
    bool m_hover = false;
};

} // namespace

FundosDock::FundosDock(QWidget* parent) : QWidget(parent) {
    // Timer único da miniatura animada (33 ms ≈ 30 fps do padrão).
    m_timer = new QTimer(this);
    m_timer->setInterval(33);
    if (isVisible()) m_timer->start(); // senão o showEvent inicia

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->setSpacing(6);

    m_helpLabel = new QLabel(
        tr("Arraste um fundo para a timeline. Clique duplo insere no "
           "playhead. As miniaturas já animam sozinhas; o primeiro uso de "
           "cada fundo assa um vídeo de 5 s em cache (leva ~1 s) e os "
           "seguintes são instantâneos."),
        this);
    m_helpLabel->setWordWrap(true);
    lay->addWidget(m_helpLabel);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setVisible(false);
    lay->addWidget(m_statusLabel);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* inner = new QWidget;
    auto* v = new QVBoxLayout(inner);
    v->setContentsMargins(0, 0, 6, 0);
    v->setSpacing(8);

    buildSpecs();

    // Seções na ordem em que os specs foram declarados (uma passada só).
    QStringList order;
    for (const FundoSpec& s : m_specs)
        if (!order.contains(s.group)) order.append(s.group);
    for (const QString& g : order) {
        auto* box = new QGroupBox(g, inner);
        auto* grid = new QGridLayout(box);
        grid->setContentsMargins(8, 14, 8, 8);
        grid->setSpacing(6);
        int n = 0;
        for (int i = 0; i < m_specs.size(); ++i) {
            if (m_specs[i].group != g) continue;
            grid->addWidget(new FundosCard(this, i, m_specs[i].name, box),
                            n / 3, n % 3);
            ++n;
        }
        v->addWidget(box);
    }
    v->addStretch(1);

    scroll->setWidget(inner);
    lay->addWidget(scroll, 1);

    // 3 colunas de 140 px + margens + barra de rolagem: abaixo disso o
    // scroll passa a ser horizontal em vez de espremer os cards.
    setMinimumSize(470, 380);
}

FundosDock::~FundosDock() {
    while (m_busy > 0) {
        QGuiApplication::restoreOverrideCursor();
        --m_busy;
    }
}

// ── Catálogo ──────────────────────────────────────────────────────────────
// v1: quatro famílias, ~25 cards. `a` é a base, `b` a cor do movimento e
// `c` a luz. Os nomes são tr() literais de propósito — é assim que o
// extract_strings.py os enxerga e a cobertura EN continua em 100%.
void FundosDock::buildSpecs() {
    auto add = [this](const char* id, const QString& group, const QString& name,
                      const QColor& a, const QColor& b, const QColor& c,
                      double scale) {
        FundoSpec s;
        s.id = QLatin1String(id);
        s.group = group;
        s.name = name;
        s.p.a = a;
        s.p.b = b;
        s.p.c = c;
        s.p.scale = scale;
        m_specs.append(s);
    };

    const QString gCls = tr("Clássicos");
    const QString gRet = tr("Retrô");
    const QString gAer = tr("Aero / Frutiger");
    const QString gAgu = tr("Água");

    // ── Clássicos ──
    add("checker", gCls, tr("Xadres rolando"), hx("#0C1018"), hx("#E8EEF6"),
        hx("#FFFFFF"), 1.0);
    add("checker", gCls, tr("Xadres céu"), hx("#0B2A4A"), hx("#8FCBFF"),
        hx("#FFFFFF"), 1.0);
    add("checker", gCls, tr("Xadres finos"), hx("#101820"), hx("#DCE7F5"),
        hx("#FFFFFF"), 0.55);
    add("stripes", gCls, tr("Listras diagonais"), hx("#101418"), hx("#EEF3FA"),
        hx("#FFFFFF"), 1.0);
    add("stripes", gCls, tr("Listras solares"), hx("#3B1D00"), hx("#FFC93C"),
        hx("#FFF6D8"), 1.0);
    add("gradientFlow", gCls, tr("Gradiente fluindo"), hx("#122A6E"),
        hx("#7FE0FF"), hx("#FFFFFF"), 1.0);
    add("gradientFlow", gCls, tr("Gradiente pôr do sol"), hx("#3A0F52"),
        hx("#FF8A5B"), hx("#FFE9C7"), 1.0);
    add("sunburst", gCls, tr("Raios girando"), hx("#0E2A66"), hx("#BFE3FF"),
        hx("#FFFFFF"), 1.0);
    add("sunburst", gCls, tr("Raios dourados"), hx("#4A2A00"), hx("#FFD34E"),
        hx("#FFF4CC"), 1.0);
    add("plasma", gCls, tr("Plasma suave"), hx("#2A1B6B"), hx("#4ED8E6"),
        hx("#FFFFFF"), 1.0);

    // ── Retrô ──
    add("tvStatic", gRet, tr("TV estático"), hx("#000000"), hx("#FFFFFF"),
        hx("#FFFFFF"), 1.0);
    add("tvStatic", gRet, tr("TV azul"), hx("#001428"), hx("#7FD0FF"),
        hx("#DFF4FF"), 1.0);
    add("scanlines", gRet, tr("Varredura CRT"), hx("#04120A"), hx("#1FE07F"),
        hx("#CFFFEC"), 1.0);
    add("scanlines", gRet, tr("Varredura âmbar"), hx("#170D02"), hx("#FFA733"),
        hx("#FFE9C2"), 1.0);
    add("gridPulse", gRet, tr("Grade neon"), hx("#050B1A"), hx("#46E0FF"),
        hx("#FFFFFF"), 1.0);
    add("gridPulse", gRet, tr("Grade magenta"), hx("#14041C"), hx("#FF5AD8"),
        hx("#FFFFFF"), 1.0);
    add("spotlights", gRet, tr("Holofotes"), hx("#060A18"), hx("#7FB6FF"),
        hx("#EAF4FF"), 1.0);

    // ── Aero / Frutiger ──
    add("bubbles", gAer, tr("Bolhas céu"), hx("#0A63C8"), hx("#9BD8FF"),
        hx("#FFFFFF"), 1.0);
    add("bubbles", gAer, tr("Bolhas verde"), hx("#0B7A46"), hx("#9BF0C8"),
        hx("#F0FFF7"), 1.0);
    add("aeroWaves", gAer, tr("Ondas Aero"), hx("#0A4FA0"), hx("#57B8F0"),
        hx("#FFFFFF"), 1.0);
    add("aeroGlass", gAer, tr("Vidro Aero"), hx("#123C72"), hx("#6FB7F2"),
        hx("#FFFFFF"), 1.0);

    // ── Água ──
    add("waterWaves", gAgu, tr("Ondas senoidais"), hx("#04305E"),
        hx("#2E9BD6"), hx("#EAF9FF"), 1.0);
    add("waterWaves", gAgu, tr("Ondas esmeralda"), hx("#04463C"),
        hx("#27C39A"), hx("#E4FFF6"), 1.0);
    add("waterWaves", gAgu, tr("Ondas curtas"), hx("#053B63"), hx("#3FB0E4"),
        hx("#F0FBFF"), 1.7);
    add("waterMirror", gAgu, tr("Espelho d'água"), hx("#0E4C7A"),
        hx("#3FA8E0"), hx("#FFFFFF"), 1.0);
    add("waterRipple", gAgu, tr("Ripple na superfície"), hx("#073A5E"),
        hx("#39A9E8"), hx("#DFF4FF"), 1.0);
    add("waterRipple", gAgu, tr("Ripple turquesa"), hx("#04424F"),
        hx("#2BC7D8"), hx("#E6FDFF"), 1.0);
}

// ── Acesso da UI ──────────────────────────────────────────────────────────

const FundoSpec& FundosDock::spec(int index) const {
    static const FundoSpec kEmpty;
    if (index < 0 || index >= m_specs.size()) return kEmpty;
    return m_specs.at(index);
}

QTimer* FundosDock::thumbTimer() const { return m_timer; }

void FundosDock::setTimeline(TimelineWidget* tl) { m_timeline = tl; }

void FundosDock::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    if (m_timer) m_timer->start();
}

void FundosDock::hideEvent(QHideEvent* e) {
    QWidget::hideEvent(e);
    if (m_timer) m_timer->stop();
}

void FundosDock::setStatus(const QString& text) {
    if (!m_statusLabel) return;
    m_statusLabel->setText(text);
    m_statusLabel->setVisible(!text.isEmpty());
}

QSize FundosDock::targetSize() const {
    const Project* pr = m_timeline ? m_timeline->project() : nullptr;
    if (!pr) return Backgrounds::bakeSize(0, 0);
    return Backgrounds::bakeSize(pr->width, pr->height);
}

// ── Arrasto manual (mesma técnica da Central de Mídias) ───────────────────

void FundosDock::cardPressed(int index, const QPoint& globalPos) {
    m_pressIndex = index;
    m_pressPos = globalPos;
    m_dragging = false;
}

void FundosDock::cardMoved(const QPoint& globalPos) {
    if (m_pressIndex < 0 || m_dragging) return;
    if ((globalPos - m_pressPos).manhattanLength()
        < QApplication::startDragDistance())
        return;
    m_dragging = true;
    // Filtro global: o cursor sai do card (e do dock) e os eventos continuam
    // chegando. Funciona em Wayland, onde grabMouse do cliente é limitado.
    qApp->installEventFilter(this);
    showDragIcon(globalPos);
    prefetch(m_pressIndex); // começa a assar já, enquanto arrasta
    emit dragHover(globalPos);
}

void FundosDock::cardReleased(int index, const QPoint&) {
    // Com arrasto em andamento o filtro engole o release — isto aqui só
    // acontece num clique simples, que não faz nada (inserção é no duplo).
    if (m_dragging) return;
    if (m_pressIndex != index) return;
    m_pressIndex = -1;
}

void FundosDock::cardDoubleClicked(int index, const QPoint& globalPos) {
    cardPressed(index, globalPos); // o 2º clique não gera press (só double)
    materialize(index, QPoint(), true);
}

bool FundosDock::eventFilter(QObject* obj, QEvent* ev) {
    if (m_dragging) {
        switch (ev->type()) {
        case QEvent::MouseMove: {
            const QPoint g =
                static_cast<QMouseEvent*>(ev)->globalPosition().toPoint();
            moveDragIcon(g);
            emit dragHover(g);
            return false; // o card também pode ver (grab implícito)
        }
        case QEvent::MouseButtonRelease: {
            const auto* me = static_cast<QMouseEvent*>(ev);
            if (me->button() != Qt::LeftButton) return false;
            const QPoint g = me->globalPosition().toPoint();
            const int idx = m_pressIndex;
            finishDrag();
            if (idx >= 0) materialize(idx, g, false);
            return true; // não deixa o card tratar o release
        }
        case QEvent::MouseButtonPress:
            finishDrag(); // clique novo no meio do arrasto: cancela sem soltar
            return true;
        case QEvent::WindowDeactivate:
            finishDrag();
            return false;
        default:
            break;
        }
    }
    Q_UNUSED(obj);
    return QWidget::eventFilter(obj, ev);
}

void FundosDock::finishDrag() {
    if (qApp) qApp->removeEventFilter(this);
    hideDragIcon();
    if (m_dragging) emit dragHoverCleared();
    m_dragging = false;
    m_pressIndex = -1;
}

void FundosDock::showDragIcon(const QPoint& globalPos) {
    if (m_pressIndex < 0) return;
    if (!m_dragIcon) {
        // Miniatura que segue o cursor. Filha da janela principal (fica por
        // cima da timeline) e transparente para o mouse.
        m_dragIcon = new QLabel(window());
        m_dragIcon->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_dragIcon->setAttribute(Qt::WA_ShowWithoutActivating);
        m_dragIcon->setMargin(2);
    }
    const FundoSpec& s = spec(m_pressIndex);
    const QImage img = Backgrounds::draw(s.id, s.p, 0.0, 96, 54);
    if (img.isNull()) return;
    m_dragIcon->setPixmap(QPixmap::fromImage(img));
    m_dragIcon->adjustSize();
    m_dragIcon->move(window()->mapFromGlobal(globalPos + QPoint(8, 8)));
    m_dragIcon->show();
    m_dragIcon->raise();
}

void FundosDock::moveDragIcon(const QPoint& globalPos) {
    if (m_dragIcon && m_dragIcon->isVisible())
        m_dragIcon->move(window()->mapFromGlobal(globalPos + QPoint(8, 8)));
}

void FundosDock::hideDragIcon() {
    if (m_dragIcon) m_dragIcon->hide();
}

// ── Materialização: padrão → MP4 em cache → MediaItem ─────────────────────

void FundosDock::prefetch(int index) {
    const FundoSpec s = spec(index);
    if (s.id.isEmpty() || !m_timeline) return;
    const Project* pr = m_timeline->project();
    if (!pr) return;
    const QSize sz = Backgrounds::bakeSize(pr->width, pr->height);
    if (Backgrounds::bakedExists(s.id, s.p, sz.width(), sz.height())) return;
    // Dispara sem esperar. Se materialize() chegar antes de terminar, ele
    // espera o mesmo mutex e re-encontra o arquivo pronto — os dois
    // caminhos terminam no mesmo MP4, nunca em dois. O QFuture é descartado
    // de propósito: a tarefa roda no pool e termina sozinha (mesmo
    // precedente do warm-ahead do preview).
    const QFuture<void> pending = QtConcurrent::run([s, sz]() {
        QString err;
        Backgrounds::bake(s.id, s.p, sz.width(), sz.height(), &err);
        if (!err.isEmpty())
            qWarning().noquote() << "[fundos] prefetch:" << err;
    });
    Q_UNUSED(pending);
}

void FundosDock::materialize(int index, const QPoint& dropPos,
                             bool insertAtPlayhead) {
    const FundoSpec s = spec(index);
    if (s.id.isEmpty()) return;
    if (!m_timeline || !m_timeline->project()) {
        setStatus(tr("Abra um projeto antes de usar os fundos."));
        return;
    }
    if (!Backgrounds::encoderAvailable()) {
        setStatus(tr("Este build do FFmpeg não tem o encoder libx264 — "
                     "assar fundos não é possível."));
        return;
    }
    const QSize sz = targetSize();

    if (m_busy++ == 0) QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    setStatus(tr("Assando o fundo “%1”… (só na primeira vez)").arg(s.name));

    // O bake roda fora da UI thread; o REGISTRO da mídia volta para cá,
    // porque o Project só pode ser tocado na thread da UI.
    auto* watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this,
            [this, watcher, s, sz, dropPos, insertAtPlayhead]() {
                const QString path = watcher->result();
                watcher->deleteLater();
                if (m_busy > 0 && --m_busy == 0)
                    QGuiApplication::restoreOverrideCursor();
                if (path.isEmpty()) {
                    setStatus(tr("Não foi possível gerar o fundo “%1”.")
                                  .arg(s.name));
                    return;
                }
                const QString mediaId = registerMedia(path, s.name, sz);
                if (mediaId.isEmpty()) {
                    setStatus(tr("O fundo “%1” foi gerado, mas não entrou na "
                                 "Central de Mídias.")
                                  .arg(s.name));
                    return;
                }
                setStatus(QString());
                if (insertAtPlayhead) emit mediaInserted(mediaId);
                else emit mediaDropped(QStringList(mediaId), dropPos);
            });
    watcher->setFuture(QtConcurrent::run([s, sz]() {
        QString err;
        const QString path =
            Backgrounds::bake(s.id, s.p, sz.width(), sz.height(), &err);
        if (path.isEmpty())
            qWarning().noquote() << "[fundos] bake:" << err;
        return path;
    }));
}

QString FundosDock::registerMedia(const QString& path, const QString& name,
                                  const QSize& size) {
    Project* pr = m_timeline ? m_timeline->project() : nullptr;
    if (!pr || path.isEmpty()) return QString();
    // Mesmo fundo = mesmo caminho (hash determinístico): reusa a mídia já
    // registrada em vez de encher a pool de duplicatas.
    for (const MediaItem& m : pr->media)
        if (m.filePath == path) return m.id;

    const MediaInfo info = Decoder::probe(path);
    if (!info.hasVideo) return QString();

    emit editStart(); // snapshot ANTES de mexer no projeto (undo em 2 passos)
    MediaItem m;
    m.id = newId();
    m.filePath = path;
    m.name = name;
    m.duration = info.duration > 0 ? info.duration : Backgrounds::kLoopSeconds;
    m.width = info.width > 0 ? info.width : size.width();
    m.height = info.height > 0 ? info.height : size.height();
    m.fps = info.fps > 0 ? info.fps : Backgrounds::kLoopFps;
    m.hasVideo = true;
    m.hasAudio = false; // fundo é silencioso: não vira clipe de áudio
    pr->media.append(m);
    emit backgroundAdded(m.id);
    return m.id;
}
