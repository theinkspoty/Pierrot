// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#ifndef UI_FUNDOSDOCK_H
#define UI_FUNDOSDOCK_H

#include "colombina/render/BackgroundPatterns.h"

#include <QPoint>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QLabel;
class QTimer;
class QShowEvent;
class QHideEvent;
class TimelineWidget;

// Um card da biblioteca: o padrão, o nome já traduzido e a seção em que
// ele aparece. Os parâmetros são os de Backgrounds — a UI não inventa cor
// nem formato, só escolhe a combinação.
struct FundoSpec {
    QString id;    // id em Backgrounds (ex.: "bubbles")
    QString name;  // nome exibido (tr() no construtor do dock)
    QString group; // seção da grade (título traduzido)
    Backgrounds::Params p;
};

// Dock "Fundos" — biblioteca de fundos animados.
//
// Cada card desenha o PRÓPRIO padrão ao vivo na miniatura (função pura de
// BackgroundPatterns, barata no tamanho do card), então não há vídeo
// decodificado aqui. Arrastar um card materializa o fundo: assa um MP4 de
// 5 s em cache (BackgroundBaker) e o registra como MediaItem comum — a
// partir daí é mídia de verdade, igual a qualquer importação, e passa por
// pool, preview e export sem tratamento especial.
//
// O arrasto é MANUAL (mesma técnica da Central de Mídias): acompanha o
// cursor por filtro de eventos globais em vez do DnD do compositor, que
// falha em alguns ambientes/Wayland.
class FundosDock : public QWidget {
    Q_OBJECT
public:
    explicit FundosDock(QWidget* parent = nullptr);
    ~FundosDock() override;

    void setTimeline(TimelineWidget* tl);

    // Timer único das miniaturas animadas (33 ms). Os cards se conectam a
    // ele e só redesenham com o mouse em cima; o dock para/retoma no
    // hide/show para não gastar CPU com painel fechado.
    QTimer* thumbTimer() const;

    int count() const { return m_specs.size(); }
    const FundoSpec& spec(int index) const;

    // Chamadas pelos cards — o card não guarda estado de arrasto, o dock
    // guarda (um arrasto por vez).
    void cardPressed(int index, const QPoint& globalPos);
    void cardMoved(const QPoint& globalPos);
    void cardReleased(int index, const QPoint& globalPos);
    void cardDoubleClicked(int index, const QPoint& globalPos);

signals:
    void dragHover(const QPoint& globalPos);
    void dragHoverCleared();
    void mediaDropped(const QStringList& mediaIds, const QPoint& globalPos);
    void mediaInserted(const QString& mediaId); // clique duplo → no playhead
    void backgroundAdded(const QString& mediaId); // a pool re-renderiza
    void editStart();                             // snapshot de undo

protected:
    void showEvent(QShowEvent* e) override;
    void hideEvent(QHideEvent* e) override;
    bool eventFilter(QObject* obj, QEvent* ev) override;

private:
    void buildSpecs();
    void setStatus(const QString& text);
    // Garante o MP4 em cache (assando em background, sem travar a UI).
    void prefetch(int index);
    // Assa (se preciso) e registra a MediaItem; conclui em background e
    // volta para a thread da UI para emitir o sinal de soltura/inserção.
    void materialize(int index, const QPoint& dropPos, bool insertAtPlayhead);
    QString registerMedia(const QString& path, const QString& name,
                          const QSize& size);
    QSize targetSize() const;
    void showDragIcon(const QPoint& globalPos);
    void moveDragIcon(const QPoint& globalPos);
    void hideDragIcon();
    void finishDrag();

    TimelineWidget* m_timeline = nullptr;
    QTimer* m_timer = nullptr;
    QLabel* m_helpLabel = nullptr;
    QLabel* m_statusLabel = nullptr;
    QVector<FundoSpec> m_specs;

    int m_pressIndex = -1;
    bool m_dragging = false;
    QPoint m_pressPos;
    // Contador de bakes em andamento (não flag): dois fundos materializando
    // ao mesmo tempo só devolvem o cursor quando o ÚLTIMO termina.
    int m_busy = 0;
    QLabel* m_dragIcon = nullptr;
};

#endif // UI_FUNDOSDOCK_H
