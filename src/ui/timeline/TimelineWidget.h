// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QWidget>
#include <QString>
#include <QStringList>
#include <QHash>
#include <QSet>
#include <QRect>
#include <QPoint>
#include <QPixmap>
#include "colombina/models/Project.h"
#include "colombina/frei0r/Frei0rPluginManager.h" // Frei0rPluginInfo (catálogo)

#include "laartman/Decoder.h"

class QScrollBar;
class QPainter;
class QMouseEvent;
class QKeyEvent;
class QContextMenuEvent;
class QMenu;
class QVariantAnimation;
class QTimer;
class QLineEdit;

// Constantes de geometria e ferramentas compartilhadas entre TimelinePaint,
// TimelineDrag e TimelineWidget. Viviam triplicadas nos três .cpp — mesmos
// valores, três cópias — e qualquer divergência silenciosa desalinhavam o
// desenho do header do hit-test (ex.: `kHeaderW` separa o cabeçalho do
// conteúdo, então divergir faz o arraste responder no lugar errado).
constexpr int kHeaderW = 224;      // largura do header de faixa (estilo Vegas/referência)
constexpr int kRulerH = 22;        // régua fina, estilo Premiere
constexpr int kZoomW = 64;         // botão de zoom na régua
constexpr int kMinDragH = 40;      // altura mínima p/ um arraste de faixa valer
constexpr int kMaxRowH = 400;      // teto de altura de faixa
constexpr int kResizeHandleH = 5;  // alça de resize na borda do clipe
constexpr int kHeaderBtnH = 18;    // altura dos botões do header
constexpr int kHeaderNameH = 18;   // altura da caixa de nome no header
constexpr int kVideoRowH = 56;
constexpr int kAudioRowH = 56;     // padrão: alto o bastante p/ a barra de volume
constexpr int kMinRowH = 18;       // piso de resize da faixa
constexpr int kCollapsedRowH = 36; // faixa recolhida (estilo Vegas — ~35px do print)
constexpr int kFolderH = 22;
// Painel de efeitos da faixa de efeitos expandida (estilo After Effects):
// barra do grupo "Efeitos" + uma linha por efeito + respiro inferior.
constexpr int kFxGroupH = 20;
constexpr int kFxRowH   = 18;
constexpr int kFxPad    = 8;
constexpr double kMinDur = 0.04;   // duração mínima de um clipe
constexpr double kMinPps = 2.0;
constexpr double kMaxPps = 4000.0;

enum Tool {
    ToolSelect = 0, ToolMove = 1, ToolScissors = 2, ToolEnvelope = 3, ToolZoom = 4,
    ToolRipple = 5, ToolRolling = 6, ToolSlip = 7, ToolSlide = 8, ToolRateStretch = 9
};

// Chave do cache de conteúdo visual dos clipes (onda/thumb + envelope + fades).
// O epoch é bumpado em mudanças estruturais; rolagem/zoom mantêm o epoch e só
// o tamanho muda, permitindo reaproveitar o blit entre repaints. `in`/`dur`
// entram na chave para o trim (que pode manter a mesma largura em px) não
// reaproveitar o pixmap do trecho de mídia anterior.
struct ClipVisKey {
    QString id;
    int w = 0;
    int h = 0;
    quint64 epoch = 0;
    quint32 tint = 0; // cor da faixa (rgba) para redesenhar o waveform
    float in = 0.0f;
    float dur = 0.0f;
    // Fatia horizontal renderizada (fix do SIGABRT de zoom 2026-12-07):
    // 0,0,0 = o clipe inteiro cabe na viewport (comportamento antigo, rolagem
    // continua batendo no cache); senão srcL é a coordenada de tela do início
    // do clipe e visL/visW a fatia visível. Sem estes campos, pan/zoom
    // reutilizaria o pixmap da fatia anterior com tempos trocados.
    int srcL = 0;
    int visL = 0;
    int visW = 0;
    bool operator==(const ClipVisKey& o) const {
        return id == o.id && w == o.w && h == o.h && epoch == o.epoch
            && tint == o.tint && in == o.in && dur == o.dur
            && srcL == o.srcL && visL == o.visL && visW == o.visW;
    }
};

inline uint qHash(const ClipVisKey& k, uint seed = 0) {
    uint h = qHash(k.id, seed);
    h = qHash(k.w, h);
    h = qHash(k.h, h);
    h = qHash(k.epoch, h);
    h = qHash(k.tint, h);
    h = qHash(k.in, h);
    h = qHash(k.dur, h);
    h = qHash(k.srcL, h);
    h = qHash(k.visL, h);
    h = qHash(k.visW, h);
    return h;
}

class TimelineWidget : public QWidget {
    Q_OBJECT
public:
    static inline const char* const kMimeMedia = "application/x-pierrot-media";

    explicit TimelineWidget(QWidget* parent = nullptr);

    void setProject(Project* p);
    Project* project() const { return m_project; }

    double playhead() const { return m_playhead; }
    void setPlayhead(double t);
    // Posição da agulha "ponteiro" branca (=-1 se ainda não posicionada).
    double cursorPos() const { return m_cursorT; }
    // IDs dos clipes selecionados (seleção primária — borda laranja).
    QStringList selectedIds() const { return m_selected; }
    // Localiza um clipe (vídeo ou áudio) pelo id — usado pelo editor de máscara.
    Clip* findClipById(const QString& id);
    // Limpa a seleção primária.
    void clearSelection() { m_selected.clear(); m_secondarySelected.clear(); update(); }
    // Valores do loop.
    double loopIn() const { return m_loopIn; }
    double loopOut() const { return m_loopOut; }
    // Último clipe selecionado (ou vazio se não houver seleção).
    QString lastSelectedId() const {
        return m_selected.isEmpty() ? QString() : m_selected.last();
    }
    // Seleciona um clipe (usado para restaurar a seleção após undo/redo).
    void selectClip(const QString& id) { setSelection(id); }
    // Verifica se um clipe tem seleção secundária.
    bool isSecondarySelected(const QString& id) const;
    // Define a seleção secundária (clipes da direita após corte).
    void setSecondarySelection(const QStringList& ids);
    // Abre o menu de estilos das faixas (minimizada/normal/grande).
    void showTrackPresetMenu();

    void addTrack(bool audio);
    void addRecordingTrack();
    void addFxTrack(); // faixa de efeitos (azul), nasce vazia
    // Catálogo de plugins usado pelo menu "+" do painel de efeitos da faixa.
    void setFxOfxPlugins(const QVector<OfxPluginInfo>& plugins) { m_fxOfxPlugins = plugins; }
    void setFxFrei0rPlugins(const QVector<Frei0rPluginInfo>& plugins) { m_fxFrei0rPlugins = plugins; }
    // Liga/desliga um efeito já presente no clipe (nativo/frei0r/OFX). Usado
    // pela propagação do olho do painel da faixa de efeitos. Retorna true se o
    // estado do clipe realmente mudou.
    bool setFxEffectEnabled(Clip* clip, const QString& effectId, bool enabled);
    void updateScrollRanges();
    void ensureScrollRangeReaches(double tEnd); // leve: só alarga o hbar (arraste)
    void markTrimEdge(double tEdge, bool ripple); // indicador de trim (borda)
    void invalidateScene();
    void invalidateSceneContent(); // leve: sem rebuildClipIndex (para fade/opacity)
    void nudgeSelected(int dir);
public slots:
    void cutAtPlayhead();
    // Corta na posição do playhead e deleta os clipes da direita (S+D juntos).
    void cutAndDelete();
    void deleteSelected();
    void deleteSelection(); // clipes selecionados, ou faixas selecionadas se não houver clipes
    void deleteSelectedLeaveGap();
    void deleteLoopRipple();
    void deleteLoopLeaveGap();
    void deleteClipBeforePlayhead();
    void deleteClipAfterPlayhead();
    void zoomBy(double factor, double centerT);
    void toggleMarker(double t, const QColor& color = QColor());
    int markerAt(int x) const; // índice do marcador perto de x na régua (-1 = nenhum)
    void setTool(int tool);
    void setSnap(bool on);
    void setPlaying(bool p); // sincroniza a agulha branca com a vermelha
    void setGridVisible(bool on);
    void setRulerVisible(bool on);
    void setLoopInAtPlayhead();
    void setLoopOutAtPlayhead();
    void clearLoop();
    void addMediaAtPlayhead(const QString& mediaId);
    // Insert/Overwrite do Source Monitor (fluxo Premiere): `srcIn`/`srcOut`
    // são pontos na mídia; o clipe entra no playhead com in=srcIn e dur=out-in.
    void insertSourceAtPlayhead(const QString& mediaId, double srcIn, double srcOut);
    void overwriteSourceAtPlayhead(const QString& mediaId, double srcIn, double srcOut);
    // Multicâmera: cria um clipe multicam a partir de ≥2 clipes de vídeo
    // selecionados (fontes = mediaIds; cortes via teclas 1..N no playhead).
    void createMulticamFromSelection();
    void unifySelectedClips();
    // Grava keyframe de ângulo multicam no playhead do clipe multicam
    // selecionado (ou sob a agulha). `angle` é 0-based.
    void setMulticamAngleAtPlayhead(int angle);
    // Painel Effects (Premiere): abrir diálogos de cor/texto do clipe.
    void openGradingForClip(const QString& clipId);
    void openTextEditorForClip(const QString& clipId);
    // Cria um clipe independente de texto (animável) numa faixa de vídeo.
    void addTextClipAt(int row, double t);
    // Cria um clipe Mesa (composição 2D) numa faixa de vídeo.
    void criarMesa();
    void addTrackToMesa(const QString& mesaId);
    // Envia uma track EXISTENTE de vídeo para dentro de uma Mesa como camada
    // (exclusivamente: sai de qualquer outra Mesa e passa a compor essa).
    void sendTrackToMesa(const QString& trackId, const QString& mesaId);
    // Cria uma camada de MÍDIA VIRTUAL (sólido/gradiente) dentro de uma Mesa:
    // gera o MediaItem no pool e uma track nova com um clip cobrindo tudo.
    void addSolidToMesa(const QString& mesaId, const QString& generator,
                        const QColor& c1, const QColor& c2);
    // Importa malha .obj como camada da Mesa (Mesa 3D).
    void addMeshToMesa(const QString& mesaId, const QString& objPath);
    // Converte .blend via Blender CLI e importa como malha 3D. Retorna
    // QString() em caso de sucesso, ou a mensagem de erro — o caller precisa
    // disso para não anunciar sucesso quando a conversão falhou.
    QString importBlendAsMesh(const QString& mesaId, const QString& blendPath);
    // Duplica uma track que é camada de Mesa (cópia profunda com ids novos,
    // deslocada +20/+20 no canvas).
    void duplicateMesaTrack(const QString& mesaId, const QString& trackId);
    // Arrasto manual vindo da pool de mídia (não depende do DnD do
    // compositor, que falha em alguns ambientes/Wayland).
    void showDropHover(const QPoint& globalPos);
    void hideDropHover();
    void dropMediaAt(const QStringList& mediaIds, const QPoint& globalPos);
    void moveTrack(bool audio, int from, int to);
    void moveTracksTo(bool audio, const QVector<int>& idxs, int to);
    void finishTrackDrag();
    // Recria o conteúdo dos clipes (ex.: mudou o modo de exibição das
    // miniaturas nas configurações).
    void refreshSettings();
signals:
    void playheadChanged(double t);
    void modified();
    // Mudança LEVE de geometria durante um arraste (mover/trimar clipe, faixa,
    // volume, fade): o clipe se moveu, mas nada ESTRUTURAL mudou. Emitido a
    // cada mouseMove; quem escuta deve só repintar/atualizar o preview — NUNCA
    // reconstruir painéis. O `modified()` de verdade sai no fim do gesto
    // (mouseRelease), evitando o rebuild da UI inteira a cada pixel.
    void clipGeometryChanged();
    void playPauseRequested();
    // Enter (estilo Vegas): tocar a partir da posição da agulha/ponteiro.
    void playFromCursor();
    void editStart();
    // Rótulo da próxima operação (para o painel de histórico undo/redo).
    // Emitido ANTES do editStart correspondente; se vazio, a entrada vira
    // "Edição".
    void undoLabel(const QString& label);
    void toolChanged(int tool);
    void loopChanged(double in, double out);
    void loopEnabledChanged(bool enabled); // "Q" liga/desliga o loop de reprodução
    void mesaOpenRequested(const QString& mesaId);
    void mesaChanged(const QString& mesaId);
    void velocityRequested(const QString& clipId); // abre dock Editor de Velocidade
    void pivotRequested(const QString& clipId); // abre dock Pivot (3D do clipe)
    void selectionChanged(const QString& id);
    void pantaloneRequested(const QString& id);
    void maskRequested(const QString& id);
    void propertiesRequested(const QString& id);
    void mediaImported();
    // Painel de efeitos da faixa de efeitos expandida (estilo AE). O "+" grava
    // uma escolha de efeito NA FAIXA (Track::fxEffects) e a aplica aos clipes
    // dela; o clique numa linha abre o efeito no dock Express (do clipe ativo);
    // o olho liga/desliga a escolha e propaga aos clipes.
    void fxEffectAddRequested(const QString& trackId, const QString& effectId);
    void fxEffectEditRequested(const QString& clipId, const QString& effectId);
    void fxEffectToggleRequested(const QString& trackId, const QString& effectId,
                                 bool enabled);
    // O "×" de uma linha do painel: remover a escolha da faixa (e dos clipes).
    void fxEffectRemoveRequested(const QString& trackId, const QString& effectId);
    // Um clipe acabou de entrar numa faixa de efeitos: aplicar os efeitos
    // habilitados da faixa ao clipe (Track::fxEffects).
    void fxTrackClipAdded(const QString& trackId, const QString& clipId);
    // Um clipe saiu de uma faixa de efeitos (vai para faixa normal): MainWindow
    // remove os efeitos copiados da faixa (o clipe "sai como entrou").
    void fxTrackClipRemoved(const QString& trackId, const QString& clipId);
protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void leaveEvent(QEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    bool eventFilter(QObject*, QEvent*) override;
    void contextMenuEvent(QContextMenuEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dragMoveEvent(QDragMoveEvent*) override;
    void dragLeaveEvent(QDragLeaveEvent*) override;
    void dropEvent(QDropEvent*) override;
private:
    enum DragMode { None, MoveClip, TrimLeft, TrimRight, ResizeSpeed, FadeIn, FadeOut, Razor, RulerLoop, ZoomSelect, Marquee, PlayheadDrag, RulerLoopEdge, ResizeTrack, TrackVol, ClipVol, TrackDrag, TrackEnvVol, TrackHeaderSlider,
        RippleEdit,    // Trim com ripple (desloca subsequentes)
        RollingEdit,   // Ajusta fronteira entre 2 clipes
        SlipEdit,      // Mudar in/out sem mudar posição
        SlideEdit,     // Mover clipe e adjacentes ajustam
        RateStretch    // Mudar velocidade para preencher espaço
    };
    // Qual borda da região de loop está sendo arrastada (RulerLoopEdge).
    enum LoopEdge { LoopEdgeNone = -1, LoopEdgeIn = 0, LoopEdgeOut = 1 };
    struct ClipOrig { double pos = 0.0, in = 0.0, dur = 0.0, speed = 1.0; };
    struct ClipboardEntry { Clip clip; int track = 0; bool audio = false; };
    struct TrackSel {
        int row = 0;
        bool audio = false;
        // TRUE = a faixa está na seção de gravação (vermelha), não na de áudio.
        bool rec = false;
        bool operator==(const TrackSel& o) const {
            return row == o.row && audio == o.audio && rec == o.rec;
        }
    };

    double timeToX(double t) const;
    double xToTime(int x) const;
    int trackH(int idx, bool audio) const;
    void applyTrackPreset(int preset);
    int rowY(int videoIdx, int audioIdx) const;
    bool rowFromY(int y, int& row, bool& audio) const;
    // ── Seção de gravação (vermelha, abaixo das de áudio) ───────────────
    // Endereçada à parte do par (row, audio): gravação tem seção própria e o
    // pipeline normal de clipes não a alcança.
    int recTrackH(int idx) const;
    int recRowY(int idx) const;
    bool recRowFromY(int y, int& row) const;
    bool recTrackVisible(int idx) const;
    bool isRecTrackSelected(int row) const;
    void setRecTrackSel(int row);
    int resizeHandleAt(const QPoint& pos, int& row, bool& audio) const;
    Clip* clipAt(int row, bool audio, double t) const;
    Track* trackOf(Clip* c);
    QVector<Clip*> groupMembers(const QString& gid);
    QStringList expandToGroups(const QStringList& ids);
    double snapTime(double t) const;
    double snapToEdges(double t, const QString& excludeId = QString()) const;
    // Igual, mas ignora um CONJUNTO de clipes. Necessário no ripple: os clipes
    // que acompanham o arraste não podem servir de alvo de snap, senão o alvo se
    // move junto e o encaixe oscila.
    double snapToEdges(double t, const QSet<QString>& excludeIds) const;
    double clampPosToTrack(Clip* c, double newPos, const QSet<QString>& moving) const;
    bool clipTrackIndex(const QString& id, int& row, bool& audio) const;
    bool moveClipToTrack(const QString& id, int row, bool audio);
    bool isSelected(const QString& id) const;
    void setSelection(const QString& id);
    void toggleSelection(const QString& id);
    // Redesenha sem descartar os caches de conteúdo dos clipes (rolagem,
    // zoom e follow do playhead). Só mudanças estruturais bumpam o epoch.
    void refreshView();
    void animateZoomTo(double targetPps, double anchorT);
    void renderScene(QPainter& p);
    void renderOverlays(QPainter& p);
    void ensurePlayheadVisible();
    // COALESCE do playheadChanged durante o arraste da agulha: a posição da
    // agulha é sempre imediata (setPlayhead), mas o sinal que manda o preview
    // decodificar é emitido no máximo ~30x/s. Sem isso, um arrasto rápido
    // dispara dezenas de updateFrame() por segundo na UI thread e a agulha
    // passa a atrasar o mouse (parece "não acompanhar" no movimento rápido).
    // O release do gesto faz o flush final com a posição exata.
    void emitPlayheadThrottled(double t);
    void flushPlayheadThrottled();
    void flushPlayheadNow();
    QTimer* m_playheadThrottle = nullptr;
    double m_pendingPlayhead = 0.0;
    bool m_playheadThrottleArmed = false;
    bool m_playheadThrottleDirty = false;
    // Autoscroll: rola a timeline continuamente enquanto o mouse segura a
    // agulha (ou clipe) perto da borda da view. Retorna a direção (px por tick).
    void startAutoScroll(QMouseEvent* e);
    void stopAutoScroll();
    void autoScrollTick();
    void drawClip(QPainter& p, const QRect& r, const Clip& c, const Track& tr, int trackIndex, bool audio);
    void drawTextClipBody(QPainter& p, const QRect& r, const Clip& c);
    void drawAudioWaveform(QPainter& p, const QRect& r, const Clip& c, const QString& path, const QColor& tint);
    void drawVideoThumbs(QPainter& p, const QRect& r, const Clip& c, const QString& path);
    void drawFadeCorners(QPainter& p, const QRect& r, const Clip& c);
    void drawOpacityHandle(QPainter& p, const QRect& r, const Clip& c);
    void drawTransitionIndicator(QPainter& p, const QRect& r, const QString& type);
    void drawAudioCrossfade(QPainter& p, const QRect& r);
    void drawKeyframeDiamonds(QPainter& p, const QRect& r, const Clip& c, bool audio);
    void drawEnvelope(QPainter& p, const QRect& r, const Clip& c, bool audio);
    void finishDrop(const QStringList& mediaIds, const QPoint& dropPos);
    void splitClipAt(Clip* c, double t, QStringList* newIds = nullptr);
    void duplicateClip(Clip* c);
    void selectInMarquee(bool add);
    void syncMarqueeToView(); // refaz m_marqueeRect da âncora de conteúdo
    void razorSplitAt(double t);
    // Novas ferramentas de edição (Kdenlive + Premiere Pro)
    void rippleTrimLeft(Clip* c, double newIn);
    void rippleTrimRight(Clip* c, double newDur);
    void rollingEdit(double delta);
    void slipEdit(Clip* c, double delta);
    void slideEdit(Clip* c, double delta);
    void rateStretch(Clip* c, double newSpeed);
    QPair<Clip*, Clip*> adjacentClips(Clip* c);
    void envelopePress(Clip* c, double t);
    void trackEnvelopePress(int row, bool audio, double t);
    void applyZoomRect(double t0, double t1);
    void removeClipsByIds(const QStringList& ids);
    void showEffectsDialog(Clip* c);
    void showGradingDialog(Clip* c);
    void showTextEditorDialog(Clip* c);
    void showTransformDialog(Clip* c);
    void showAudioEffectsDialog(Clip* c);
    void drawTrackHeader(QPainter& p, int y, int rowH, const Track& tr, int index, bool selected);
    // ── Faixa de efeitos expandida (painel de efeitos, estilo AE) ────────
    // O painel lista os EFEITOS DA FAIXA (Track::fxEffects): barra "Efeitos"
    // com um botão "+" (adicionar do catálogo) e uma linha por efeito com olho
    // de liga/desliga. O clique numa linha abre o efeito no Express (no clipe
    // ativo da faixa). Cada clipe que entra na faixa recebe uma cópia desses
    // efeitos e renderiza a própria mídia.
    Clip* fxActiveClip(const Track& tr) const;               // clipe no playhead (ou o 1º)
    int fxEffectRows(const Track& tr, QVector<QString>* ids,
                     QVector<QString>* labels, QVector<bool>* enabled) const;
    QString fxEffectLabel(const QString& id) const;          // rótulo do catálogo pelo id
    int fxPanelH(const Track& tr) const;                     // altura do painel dentro da faixa
    QRect fxAddBtnRect(int y, int rowH) const;
    QRect fxRowRect(int y, int rowH, int idx) const;
    QRect fxRowEyeRect(int y, int rowH, int idx) const;
    QRect fxRowDelRect(int y, int rowH, int idx) const;
    // Hit-test do painel. parts: 1=botão +, 2=linha (editar no Express),
    // 3=olho (ligar/desligar), 4=botão × (remover da faixa). Retorna false se o
    // ponto não caiu no painel.
    bool fxPanelHit(const QPoint& pos, Clip*& clip, int& part,
                    QString& effectId, bool& enabled) const;
    void drawFxPanel(QPainter& p, const Track& track, int y, int rowH);
    void buildFxAddMenu(QMenu* menu);
    bool isFxExpanded(const QString& trackId) const { return m_fxExpanded.contains(trackId); }
    void setFxExpanded(const QString& trackId, bool on);
    void drawOutputToggleIcon(QPainter& p, const QRect& r, const Track& tr,
                              const QColor& active, bool hidden);
    int headerBtnAt(const QPoint& pos, int& row, bool& audio) const;
    // Geometria dos controles do cabeçalho (desenho e hit-test usam a mesma):
    // linha superior com os slots fixos (recolher, keyframes ◀◆▶, sync lock,
    // olho/falante, M/S/R), nome e cadeado na linha de baixo, VU meter vertical
    // do áudio na borda direita e o retângulo da tira recolhida. Mantém o
    // desenho e o clique sempre alinhados e posiciona o editor inline de nome.
    QRect headerBtnRect(int y, int slot) const;    // 0=collapse, 5=output, 6=M, 7=S, 9=lock, 10=menu
    QRect headerLockRect(int y) const;
    QRect headerNameRect(int y) const;
    QRect headerSliderRect(int y, bool audio) const; // slider horizontal Opacidade/Volume
    QRect headerPanRect(int y) const;                // slider de Pan (linha3, áudio)
    QRect headerMiniNameRect(int y, int rowH) const;   // tira recolhida/baixa
    QRect headerMiniToggleRect(int y, int rowH) const;
    QRect headerMiniLockRect(int y, int rowH) const;
    QRect headerMiniArrowRect(int y, int rowH) const;  // seta centrada (mini)
    QRect headerMiniMsRect(int y, int rowH, int slot) const; //6=M,7=S
    QRect headerMiniMenuRect(int y, int rowH) const;   // ≡
    QRect headerMeterRect(int y, int rowH) const;  // escala dB / meter (áudio)
    // Renomeio inline da faixa (duplo clique no nome, estilo Premiere).
    void beginTrackRename(int row, bool audio);
    void commitTrackRename();
    void hideTrackRename();
    bool trackLocked(const Clip* c) const;
    int volLineY(int row, bool audio, const Track& tr) const;
    int volRowAt(const QPoint& pos, int& row) const;
    int clipVolLineY(int row, const Clip& c) const;
    Clip* clipVolAt(const QPoint& pos, int& row) const;
    int trackVolLineYAt(int row, double value) const;
    int trackEnvKfAt(const QPoint& p, int& row, bool& audio) const;
    void drawTrackVolEnvelope(QPainter& p, int row, const Track& tr);
    void copySelected();
    void cutSelected();
    void pasteClips();
    void pasteAttributes();
    // Acha uma faixa livre (sem clipe sobrepondo [pos, pos+dur)) na seção de
    // vídeo (`audio=false`) ou áudio (`audio=true`). Prefere `prefer`; senão a
    // faixa livre mais próxima (para cima/baixo); senão cria uma faixa nova.
    // Nunca devolve -1 com projeto válido.
    int findFreeTrackFor(bool audio, double pos, double dur, int prefer);
    // Excluir/cortar fecha o vão automaticamente (ripple) apenas com o ímã
    // ligado E o botão Ripple ativo. Ímã desligado = nunca junta (deixa o vão).
    bool rippleCloseEnabled() const;
    void saveClipPreset();
    void applyClipPreset();
    void duplicateSelected();
    void selectAllClips();
    // Vegas: U separa os clipes selecionados do grupo (groupId limpo);
    // G agrupa os clipes selecionados num grupo novo.
    void ungroupSelected();
    void groupSelected();
    bool isTrackSelected(int row, bool audio) const;
    void setTrackSel(int row, bool audio);
    void toggleTrackSel(int row, bool audio);
    void selectTrackRange(int row, bool audio);
    void selectTrackRightClick(int row, bool audio);
    void clearTrackSelection();
    int folderStripsAboveVideo(int videoIdx) const;
    int folderStripsAboveAudio(int audioIdx) const;
    QRect folderStripRect(const TrackGroup& g) const;
    QRect folderArrowRect(const TrackGroup& g) const;
    bool folderStripAt(int y, QString& gid) const;
    void drawFolderStrip(QPainter& p, const TrackGroup& g);
    bool trackVisible(int row, bool audio) const;
    void toggleGroupCollapsed(const QString& gid);
    void createTrackGroup();
    void renameTrackGroup(const QString& gid);
    void selectGroupTracks(const QString& gid);
    void toggleGroupTracks(const QString& gid);
    void pruneEmptyGroups();

    Project* m_project = nullptr;
    double m_playhead = 0.0;
    // Diagnóstico de perf (overlay com PIERROT_PERF_DEBUG=1).
    qint64 m_perfPlayheadMs = 0;
    qint64 m_perfPaintMs = 0;
    // Agulha "ponteiro" branca (estilo Vegas): posição do cursor na régua,
    // separada e independente do playhead de reprodução (m_playhead). -1 = oculta.
    double m_cursorT = -1.0;
    bool m_playing = false;       // reprodução em andamento
    // Throttle do follow-scroll durante o play: evita re-render completo da
    // cena (renderScene) a cada frame. Último scroll em ms (monotônico).
    qint64 m_lastFollowScrollMs = 0;
    bool m_mouseOnRuler = false;  // mouse parado sobre a régua
    double m_pps = 80.0;
    double m_viewStart = 0.0;
    int m_viewTop = 0;
    QScrollBar* m_hbar = nullptr;
    QScrollBar* m_vbar = nullptr;
    QStringList m_selected;
    QStringList m_secondarySelected; // clipes da direita após corte (seleção fraca)
    QVector<TrackSel> m_selTracks;
    TrackSel m_selAnchor;
    bool m_hasAnchor = false;
    int m_tool = 0;
    // Faixas de efeitos expandidas (por id) — estado de UI, não serializado.
    QSet<QString> m_fxExpanded;
    QVector<OfxPluginInfo> m_fxOfxPlugins;        // catálogo p/ o menu "+"
    QVector<Frei0rPluginInfo> m_fxFrei0rPlugins;  // catálogo p/ o menu "+"
    // Ferramenta anterior salva ao segurar R (corte momentâneo) p/ restaurar.
    int m_tempToolStore = -1;
    bool m_snap = true;
    double m_snapLineX = -1.0; // posição X da guia de alinhamento (-1 = invisível)
    // Indicador de trim (estilo Premiere): linha grossa na borda sob arraste.
    // Amarelo = ripple, vermelho = trim regular e roll — é a mesma convenção de
    // cor do cursor contextual do Premiere. X em -1 = nenhum indicador.
    double m_trimEdgeX = -1.0;
    int    m_trimEdgeRow = -1;
    bool   m_trimEdgeAudio = false;
    bool   m_trimEdgeRipple = false;
    bool m_showGrid = true;
    bool m_showRuler = true;
    bool m_showVolLines = false;   // Shift+V: linha de volume/envelope da faixa
                                   // e do clipe de áudio
    double m_loopIn = -1.0;
    double m_loopOut = -1.0;
    bool m_loopEnabled = false; // região desenhada mas loop só com "Q"
    DragMode m_dragMode = None;
    QString m_dragClip;
    bool m_dragUndoPushed = false;
    // Algum mouseMove emitiu clipGeometryChanged neste gesto: no release,
    // dispara o modified() completo (uma vez) para os painéis se atualizarem.
    bool m_geometryChangedDuringDrag = false;
    QPoint m_dragStart;
    double m_dragOrigPos = 0.0;
    double m_dragOrigIn = 0.0;
    double m_dragOrigDur = 0.0;
    double m_dragOrigFade = 0.0; // valor original de fadeIn/fadeOut ao arrastar
    // Estado para Rolling Edit
    QString m_rollClipA;  // clipe da esquerda
    QString m_rollClipB;  // clipe da direita
    double m_rollOrigDurA = 0.0;
    double m_rollOrigDurB = 0.0;
    // Estado para Slip Edit
    double m_slipOrigIn = 0.0;
    double m_slipOrigOut = 0.0;
    // Estado para Slide Edit
    QString m_slidePrevId;  // clipe anterior
    QString m_slideNextId;  // clipe seguinte
    double m_slideOrigPosA = 0.0;
    double m_slideOrigDurA = 0.0;
    double m_slideOrigPosB = 0.0;
    double m_slideOrigDurB = 0.0;
    double m_slideOrigPosC = 0.0;
    double m_slideOrigDurC = 0.0;
    // Estado para Rate Stretch
    double m_rateOrigSpeed = 1.0;
    double m_rateOrigDur = 0.0;
    double m_loopPressT = 0.0;
    int m_loopEdge = LoopEdgeNone;   // borda da região de loop sendo arrastada
    double m_loopEdgeOther = 0.0;    // borda oposta mantida fixa durante o arraste
    double m_razorT = -1.0;
    QString m_razorClipId; // clipe alvo do corte da tesoura (vazio = todos)
    double m_zoomT0 = 0.0;
    double m_zoomT1 = 0.0;
    QRect m_marqueeRect;
    // Âncora do marquee em coordenadas de CONTEÚDO (tempo + y do conteúdo),
    // não de viewport: assim a caixa acompanha scroll/zoom em vez de "subir"
    // quando o usuário rola pra pegar mais faixas (bug do dono, 27/12).
    double m_marqueeT0 = 0.0;
    int m_marqueeY0 = 0;
    QPoint m_marqueeCursor; // canto livre do marquee (viewport)
    QPoint m_mousePos{-1, -1}; // posição atual do mouse (destaque das alças)
    QString m_hoverCornerClip; // clipe cujo canto de fade está sob o mouse
    int m_hoverCornerSide = 0; // -1 esquerdo, +1 direito, 0 nenhum
    // Clipe sob o mouse (chip de range desenhado no hover, estilo Vegas).
    QString m_hoverClipId;
    int m_hoverClipRow = -1;
    bool m_hoverClipAudio = false;
    QString m_lastVolTip; // texto do último tooltip dB mostrado
    QPixmap m_staticCache;
    bool m_staticDirty = true;
    bool m_sceneInvalidationPending = false;
    QHash<QString, ClipOrig> m_dragOrig;
    QHash<QString, ClipOrig> m_rippleOrig; // faixa inteira no início do ripple
    // Ripple MOVE (ferramenta Ripple, arrasto pelo meio do clipe): os clipes à
    // frente acompanham o movimento. Guarda a posição original dos que seguem.
    bool m_rippleMove = false;
    QHash<QString, double> m_rippleMoveOrig;
    QVector<ClipboardEntry> m_clipboard;
    int m_resizeRow = -1;
    bool m_resizeAudio = false;
    int m_resizeOrigH = 0;
    QVector<int> m_resizeSelOrigH; // alturas originais das faixas selecionadas
    int m_trackPreset = 1; // 0=minimizada, 1=normal, 2=grande
    // Arrasto de faixa (reordenar ou soltar em pasta).
    int m_dragTrackRow = -1;
    bool m_dragTrackAudio = false;
    // Arrasto iniciado numa faixa da seção de gravação. Soltar na seção de
    // áudio promove a faixa (vira áudio comum) em vez de só reordenar.
    bool m_dragTrackRec = false;
    bool m_trackDragActive = false;
    int m_dropRow = -1;
    bool m_dropAudio = false;
    QString m_dropGroup;
    QString m_dragGroupId; // grupo sendo arrastado pela faixa de pasta (vazio = faixa única)
    int m_dragHoverRow = -1;
    bool m_dragHoverAudio = false;
    // Prévia do clipe (estilo Premiere) durante o arrasto de mídia: instante e
    // duração da mídia para desenhar a "fantasma" do tamanho certo na faixa.
    double m_dragHoverT = 0.0;
    double m_dragHoverDur = 0.0;
    QString m_dragHoverName;
    int m_volRow = -1;
    double m_volOrig = 1.0;
    int m_hdrSliderRow = -1;
    bool m_hdrSliderAudio = false;
    bool m_hdrSliderPan = false; // o arraste atual é do Pan (não Vol/Opac)
    QString m_volClip;      // clipe cujo volume está sendo ajustado
    double m_volClipOrig = 1.0;
    int m_volRowOrig = -1;   // faixa de origem ao iniciar ClipVol
    bool m_volPending = false; // press em faixa de áudio; vira volume se drag vertical
    bool m_envPending = false; // press na linha do envelope; clique = ponto, drag = volume
    bool m_ctrlPending = false; // Ctrl+press num clipe aguardando clique/arrasto
    QString m_ctrlClipId;       // clipe do Ctrl pending
    bool m_ctrlCanMove = false; // faixa do clipe não está travada

    // Envelope de volume por faixa (TrackEnvVol): keyframe sendo arrastado.
    int m_envRow = -1;
    bool m_envAudio = false;
    int m_envKf = -1;
    int m_envOrigY = 0;

    // Editor inline do nome da faixa (duplo clique no cabeçalho, estilo
    // Premiere). Cobra a área do nome até Enter/Esc/perda de foco.
    QLineEdit* m_trackRename = nullptr;
    int m_renameRow = -1;
    bool m_renameAudio = false;
    QString m_renameOriginal;

    QHash<ClipVisKey, QPixmap> m_clipPix;
    qint64 m_clipBytes = 0;
    quint64 m_clipEpoch = 0;

    // Cache de probe durante drag-and-drop (evita re-probe a cada mouse move).
    QHash<QString, MediaInfo> m_dragProbeCache;

    // Índice para buscas O(1) por ID de clipe.
    QHash<QString, Clip*> m_clipIndex;
    void rebuildClipIndex();

    // Zoom com easing linear: mantém o pixel-âncora fixo durante a transição.
    // No modo "retângulo" (ferramenta de zoom) anima pps e viewStart juntos
    // para que o trecho selecionado termine preenchendo a view.
    QVariantAnimation* m_zoomAnim = nullptr;
    double m_zoomAnchorT = 0.0;
    double m_zoomAnchorPixel = 0.0;
    bool m_zoomRectMode = false;
    double m_zoomStartPps = 0.0;
    double m_zoomEndPps = 0.0;
    double m_zoomStartView = 0.0;
    double m_zoomEndView = 0.0;
    QTimer* m_autoScroll = nullptr;
    int m_autoScrollDir = 0; // -1 esquerda, +1 direita (px por tick)
    QPoint m_autoScrollMouse;
    int m_lastMax = -1; // último newMax de updateScrollRanges (para log)

    // Throttle do hover: evita rodar clipAt/trackEnvKfAt a cada pixel.
    QPoint m_lastHoverPos{-999, -999};
    QString m_lastHoverClipId;
    int m_lastHoverRow = -1;
    bool m_lastHoverAudio = false;
};
