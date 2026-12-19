// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QWidget>
#include <QString>
#include <QPoint>
#include <QRect>
#include <QVector>
#include <QHash>
#include <QFrame>
#include "colombina/models/Project.h"

class QLabel;
class QToolButton;
class QPushButton;
class QScrollArea;
class QSplitter;
class QTimer;
class QVBoxLayout;
class QGridLayout;
class QResizeEvent;

// Ferramenta ativa do gráfico (como na barra de ferramentas do Premiere).
enum class CanvasTool {
    Select = 0, // selecionar/mover keyframes (padrão)
    Add,        // clicar adiciona keyframe linear
    Curve       // clicar cria ponto suave; arrastar define handles bezier
};

// Propriedades animáveis exibidas no editor de curvas.
enum GraphProp {
    GPropOpacity = 0,
    GPropVolume,
    GPropScale,
    GPropRotation,
    GPropTx,
    GPropTy,
    GPropCropL,
    GPropCropR,
    GPropCropT,
    GPropCropB,
    GPropScaleX,
    GPropScaleY,
    GPropAnchorX,
    GPropAnchorY,
    // Máscara ativa (Pantalone) — curvas de motion da janela/máscara.
    GPropMaskCx,
    GPropMaskCy,
    GPropMaskRx,
    GPropMaskRy,
    GPropMaskRot,
    GPropMaskFeather,
    // Mesa track properties
    GPropMesaX,
    GPropMesaY,
    GPropMesaScaleX,
    GPropMesaScaleY,
    GPropMesaRotation,
    GPropMesaOpacity,
    GPropMesaAnchorX,
    GPropMesaAnchorY,
    // Mesa camera properties
    GPropCamX,
    GPropCamY,
    GPropCamZoom,
    GPropCamRotation
};

// Gráfico da propriedade selecionada: curva, keyframes (com glifos por
// interpolação, como no Premiere), handles bezier, régua de tempo e playhead.
class GraphCanvas : public QWidget {
    Q_OBJECT
public:
    explicit GraphCanvas(QWidget* parent = nullptr);
    void setData(Clip* clip, GraphProp prop, double playhead, double fps);
    void setMesaData(Track* track, GraphProp prop, double playhead, double fps);
    void setCamData(MesaComposition* mc, GraphProp prop, double playhead, double fps);
    // Curva da máscara ativa (Pantalone): lê/escreve kfCx/kfCy/… do Mask.
    void setMaskData(Clip* clip, int maskIndex, GraphProp prop, double playhead, double fps);
    QVector<Keyframe>* keys() const;
    double baseValue() const;
    void valueRange(double* lo, double* hi) const;
    void commitChange();
    void fitValueRange();
    // Cria um keyframe suave (sem duplicar tempo), ajusta o zoom vertical e o
    // deixa selecionado e pronto para arrastar. Retorna o índice criado ou -1.
    int addKeyframe(double time, double value);
    void selectKeyIndex(int idx);
    void selectKeysAtTimes(const QVector<double>& ts);
    void clearSelection();
    // Move apenas no tempo um keyframe (usado pela minifaixa de keyframes).
    void dragStripTime(int idx, double t);
    // Preserva zoom e seleção ao recarregar os dados (refresh/undo).
    QVector<double> selectionTimes() const;
    double zoomT0() const { return m_t0; }
    double zoomT1() const { return m_t1; }
    void setZoom(double t0, double t1);
    void setTool(CanvasTool t) { m_tool = t; emit toolChanged(t); update(); }
    void setPlayhead(double t) { m_playhead = t; update(); }
    bool hasData() const { return m_clip || m_mesaMode || m_camMode; }
public slots:
    void resetZoom();
    void setSnap(bool on);
    // Easy Ease (varinha do After Effects/Premiere): converte os keyframes
    // selecionados para Bezier com handles horizontais (suaviza entrada e/ou
    // saída). mode: 0=ambos, 1=só easy in, 2=só easy out.
    void applyEasyEase(int mode = 0);
signals:
    void editStart();
    void modified();
    void statusMessage(const QString& msg);
    void snapChanged(bool on);
    void toolChanged(CanvasTool t);
    void keyframeJump(double t);
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void contextMenuEvent(QContextMenuEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    bool event(QEvent*) override;
private:
    double xToT(int x) const;
    int tToX(double t) const;
    double yToV(int y) const;
    int vToY(double v) const;
    double snapTime(double t) const;
    double timeStart() const;
    double timeRange() const;
    int keyframeHit(const QPoint& p) const;
    int handleHit(const QPoint& p, int* side) const;
    void sortKeys();
    QRect plotRect() const;
    QRect rulerRect() const;
    QString fmtTime(double t) const;
    QString fmtValue(double v) const;
    void updateHover(const QPoint& p);
    void emitKeyInfo(int idx);
    void moveSelected(double dT, double dV, bool snap);
    void marqueeSelect(const QRect& r, bool add);
    // Cancela um `modified()` pendente (troca de dados / fim de gesto).
    void cancelModified();

    Clip* m_clip = nullptr;
    Track* m_mesaTrack = nullptr;
    MesaComposition* m_mesaCamera = nullptr;
    bool m_mesaMode = false;
    bool m_camMode = false;
    int m_maskIndex = -1;      // índice no clip (evita ponteiro pendurado)
    bool m_maskMode = false;
    GraphProp m_prop = GPropOpacity;
    double m_playhead = 0.0;
    double m_fps = 30.0;
    int m_dragKey = -1;
    int m_dragHandle = -1;
    int m_dragSide = 0; // 0 = handle de saída, 1 = handle de entrada
    int m_hoverKey = -1;
    QPoint m_lastPos;
    bool m_undoPushed = false;
    // Arraste da agulha (playhead) pela régua ou pela linha do playhead.
    bool m_playheadDrag = false;
    // Faixa natural da propriedade (fixa) e faixa visível (auto-fit).
    double m_loProp = 0.0, m_hiProp = 1.0;
    double m_lo = 0.0, m_hi = 1.0;
    // Janela de tempo visível no eixo X (m_t1 < 0 = clipe inteiro).
    double m_t0 = 0.0, m_t1 = -1.0;
    // Seleção múltipla: índices + snapshot no início do arrasto.
    QVector<int> m_selKeys;
    QVector<Keyframe> m_selOrig;
    double m_grabT = 0.0, m_grabV = 0.0;
    bool m_snap = true;
    bool m_marqueeActive = false;
    QPoint m_marqueeStart;
    QRect m_marqueeRect;
    CanvasTool m_tool = CanvasTool::Select;
    bool m_curveNewKey = false;
    // Coalesce o sinal pesado `modified()`: durante o arrasto um evento de
    // mouse por vez dispararia re-render do preview a cada movimento, travando
    // o arraste. O timer agrupa as atualizações em ~30Hz.
    QTimer* m_modifiedTimer = nullptr;
    bool m_modifiedPending = false;
};

// Minifaixa de keyframes de uma propriedade (a linha que abre com o chevron
// de cada parâmetro, como no Effect Controls do Premiere).
class KeyframeStrip : public QWidget {
    Q_OBJECT
public:
    explicit KeyframeStrip(QWidget* parent = nullptr);
    void setData(Clip* clip, GraphProp prop, double fps);
    void setMesaData(Track* track, GraphProp prop, double fps);
    void setCamData(MesaComposition* mc, GraphProp prop, double fps);
    void setMaskData(Clip* clip, int maskIndex, GraphProp prop, double fps);
    void setPlayhead(double t);
    QSize sizeHint() const override;
signals:
    void keyClicked(int idx);
    void dragStart(int idx);
    void dragKey(int idx, double t);
    void addKey(double t);
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
private:
    double xToT(int x) const;
    int tToX(double t) const;
    int hitKey(const QPoint& p) const;
    const QVector<Keyframe>* keys() const; // ciente de máscara

    Clip* m_clip = nullptr;
    Track* m_mesaTrack = nullptr;
    MesaComposition* m_mesaCamera = nullptr;
    bool m_mesaMode = false;
    bool m_camMode = false;
    int m_maskIndex = -1;      // índice no clip (evita ponteiro pendurado)
    bool m_maskMode = false;
    GraphProp m_prop = GPropOpacity;
    double m_playhead = 0.0;
    double m_fps = 30.0;
    int m_dragIdx = -1;
    bool m_moved = false;
    double m_dragT0 = 0.0;
};

// Linha de propriedade do painel (estilo Effect Controls do Premiere):
// chevron de expandir, nome, valor atual, stopwatch de animação e os botões
// de navegação ◀ ◆ ▶ quando a propriedade está animada.
class GraphPropRow : public QFrame {
    Q_OBJECT
public:
    explicit GraphPropRow(GraphProp p, QWidget* parent = nullptr);
    GraphProp prop() const { return m_prop; }
    void setAnimated(bool on);
    void setActive(bool on);
    void setValueText(const QString& s);
    void setStripData(Clip* clip, double fps);
    void setStripMesaData(Track* track, double fps);
    void setStripCamData(MesaComposition* mc, double fps);
    void setStripMaskData(Clip* clip, int maskIndex, double fps);
    void setStripPlayhead(double t);
    void setExpanded(bool on);
    KeyframeStrip* strip() const { return m_strip; }
signals:
    void propertyClicked();
    void stopwatchClicked();
    void prevKeyframe();
    void nextKeyframe();
    void toggleKeyframe();
    void stripKeyClicked(int idx);
    void stripDragStart(int idx);
    void stripDragKey(int idx, double t);
    void stripAddKey(double t);
protected:
    void mousePressEvent(QMouseEvent*) override;
    void resizeEvent(QResizeEvent*) override;
private:
    void updateExpandIcon();
    // Trunca o nome na largura que sobra (nunca cobre valor/stopwatch/nav).
    void updateNameElide();

    GraphProp m_prop;
    QLabel* m_name = nullptr;
    QLabel* m_value = nullptr;
    QToolButton* m_expand = nullptr;
    QToolButton* m_stopwatch = nullptr;
    QWidget* m_navBox = nullptr;
    QToolButton* m_prev = nullptr;
    QToolButton* m_add = nullptr;
    QToolButton* m_next = nullptr;
    KeyframeStrip* m_strip = nullptr;
};

class GraphEditorWidget : public QWidget {
    Q_OBJECT
public:
    explicit GraphEditorWidget(QWidget* parent = nullptr);

    void setProject(Project* p);
    void setClipId(const QString& id);
    void setMesaTrack(Track* track);
    void setMesaCamera(MesaComposition* mc);
    void setPlayhead(double t);
    // Seleciona a curva a exibir (usado também pelo pantalone ao animar).
    void setProperty(GraphProp p);
    // Exibe a curva da máscara ATIVA (Pantalone) — motion da janela.
    void setActiveMask(int maskIndex, GraphProp p);
    QSize sizeHint() const override;
protected:
    // Reflow da grade da toolbar (V6b/V4) — orientação do splitter é fixa
    // (linhas à esquerda, decisão do dono em19/12).
    void resizeEvent(QResizeEvent* e) override;
public slots:
    void refresh();
signals:
    void editStart();
    void modified();
    void keyframeJump(double t);
private:
    void rebuildRows();
    // Grade da toolbar com colunas dinâmicas (V6b): célula uniforme, quebra
    // linha em dock estreito — nenhum botão é cortado.
    void layoutTopBar();
    void syncRowData();
    void syncValueLabels();
    Clip* activeClip() const;
    double propValueAtPlayhead(GraphProp p) const;
    void toggleAnimation(GraphProp p);
    void toggleKeyAtPlayhead(GraphProp p);
    void jumpKeyframe(GraphProp p, int dir);
    // Resolvedor ciente de máscara: keyframes/valor base do clipe OU da
    // máscara em edição (para props GPropMask*), evitando deref de nullptr.
    QVector<Keyframe>* keysForActive(GraphProp p) const;
    double baseForActive(GraphProp p) const;

    Project* m_project = nullptr;
    QString m_clipId;
    Track* m_mesaTrack = nullptr;
    MesaComposition* m_mesaCamera = nullptr;
    bool m_mesaMode = false;
    bool m_camMode = false;
    double m_playhead = 0.0;
    GraphProp m_prop = GPropOpacity;
    int m_activeMaskIndex = -1; // máscara em edição (evita ponteiro pendurado)
    GraphCanvas* m_canvas = nullptr;
    QLabel* m_status = nullptr;
    QLabel* m_noClip = nullptr;
    QScrollArea* m_scroll = nullptr;
    QVBoxLayout* m_rowsLayout = nullptr;
    QSplitter* m_splitter = nullptr;      // linhas × canvas (orientação dinâmica)
    QGridLayout* m_topBar = nullptr;      // grade da toolbar (V6b)
    QVector<QPushButton*> m_topBtns;      // ordem fixa: Snap, Ajustar, Sel, +, Curva, Varinha
    int m_topCols = -1;                   // colunas atuais (evita re-layout à toa)
    QPushButton* m_toolSel = nullptr;
    QPushButton* m_toolAdd = nullptr;
    QPushButton* m_toolCurve = nullptr;
    QPushButton* m_easyEaseBtn = nullptr; // varinha Easy Ease (F9)
    QVector<GraphProp> m_props;
    QHash<int, GraphPropRow*> m_rows;
};
