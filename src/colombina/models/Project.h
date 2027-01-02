// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>
#include <QHash>
#include <QUuid>
#include <QJsonObject>
#include <QJsonArray>
#include <QColor>
#include <QPointF>
#include <QVariant>
#include <algorithm>
#include <cmath>

#include "colombina/render/Transition.h"

// ── Estruturas de plugins OFX ────────────────────────────────────────────

// Metadados de um efeito OFX (preenchidos durante o scan do plugin).
struct OfxPluginInfo {
    QString id;                 // identificador único (ex.: "org.openfx.invert")
    QString name;               // nome legível ("Invert")
    QString grouping;           // categoria/grouping do efeito
    QString description;        // curta descrição
    QString pluginPath;         // caminho para o bundle .ofx no disco
    QString iconPath;           // caminho ABSOLUTO do ícone (kOfxPropIcon do plugin)
    int versionMajor = 1;
    int versionMinor = 0;
};

// Parâmetro serializado de um efeito OFX (chave → valor).
struct OfxParam {
    QString key;
    QVariant value;
};

// Uma instância de efeito OFX aplicada a um clipe.
struct OfxPluginInstance {
    QString pluginId;           // referência a OfxPluginInfo::id
    bool enabled = true;
    QVector<OfxParam> params;
};

// ── frei0r (padrão Kdenlive/Shotcut/MLT) ─────────────────────────────────
// Efeito frei0r serializado no clipe. `values` paralelo aos parâmetros do
// plugin (BOOL/DOUBLE = 1 slot; POSITION = 2 slots x,y). `colors` paralelo
// aos COLOR params. `pluginName` = nome oficial f0r (ex.: "vignette").
struct Frei0rEffect {
    QString pluginName;
    bool enabled = true;
    QVector<double> values;
    QVector<QColor> colors;
};

struct MediaItem {
    QString id;
    QString filePath;
    QString name;
    double duration = 0.0;
    int width = 0;
    int height = 0;
    double fps = 0.0;           // fps do stream de vídeo (0 = desconhecido)
    bool hasVideo = false;
    bool hasAudio = false;
    int audioStreams = 0;
    // Canais por stream de áudio (índice = stream; usado p/ exibir e validar).
    QVector<int> audioChannels;
    // Mídia gerada (sem arquivo): gerador estilo Vegas. Quando true,
    // filePath fica vazio e o clipe é renderizado/exportado como um quadro
    // gerado por `generatorFrame()`.
    bool isSolid = false;
    QColor solidColor{Qt::black};
    // Malha 3D (.obj) importada como mídia de timeline/clipe.
    bool isMesh = false;
    // Tipo do gerador quando isSolid: "" = cor sólida, "gradient" (gradiente
    // linear vertical sólida→solidColor2), "checkerboard" (tabuleiro com
    // genCells células por lado), "noise" (grão aleatório entre as cores) ou
    // "shape" (forma geométrica sólida — motion graphics; ver solidColor/
    // solidColor2 como fill/stroke e os campos shape* abaixo).
    QString generator;
    QColor solidColor2{Qt::white};
    int genCells = 8;

    // ── Forma geométrica (generator == "shape") ──────────────────────────
    // Formas sólidas estilo shape layer: retângulo ou elipse com fill e stroke,
    // centradas no quadro. `shapeW/shapeH` são frações do tamanho do quadro
    // (1.0 = largura/altura cheia). O clipe é animado pelas propriedades
    // normais (transform/opacidade/keyframes); não há motor de curvas próprio.
    QString shapeType{QStringLiteral("rect")}; // "rect" | "ellipse"
    double shapeW = 0.5;
    double shapeH = 0.5;
    double shapeRoundness = 0.0; // raio dos cantos do retângulo, fração do menor lado
    double shapeStrokeWidth = 0.0; // opacidade/largura do stroke em px (0 = sem stroke)
};

struct Marker {
    QString id;
    double time = 0.0;
    QString name;
    // Default = amarelo da paleta escolhível de marcador (vermelho/azul/
    // amarelo/roxo — TimelineWidget). Serializado como #rrggbb.
    QColor color{QColor(QStringLiteral("#FDD835"))};
};

// Modos de interpolação de keyframe.
enum KfInterp {
    KfLinear  = 0, // segmento reto
    KfSmooth  = 1, // Auto Bezier (curva suave automática, Catmull-Rom)
    KfStep    = 2, // segura o valor até o próximo keyframe
    KfBezier  = 3, // Bezier manual (handles de entrada e saída independentes)
    KfElastic = 4, // elástico out (overshoot com oscilação amortecida)
    KfBounce  = 5, // quique out (salto amortecido até o alvo)
    KfBack    = 6  // back out (passa do alvo e volta — overshoot simples)
};

struct Keyframe {
    double time = 0.0;
    double value = 0.0;
    int interp = KfLinear; // interpolação do segmento que SAI deste keyframe
    // Bezier manual, estilo Premiere: cada keyframe tem handle de SAÍDA
    // (afeta o segmento à direita) e de ENTRADA (afeta o segmento à esquerda).
    //   Handle de saída:   ponto = (time + ox, value + oy)
    //   Handle de entrada: ponto = (time - ix, value + iy)
    double ox = 0.0;
    double oy = 0.0;
    double ix = 0.0;
    double iy = 0.0;
};

// Bezier cúbico: A e B são pontos, c1/c2 handles.
inline double cubicBezier(double a, double c1, double c2, double b, double f) {
    const double u = 1.0 - f;
    return u * u * u * a + 3.0 * u * u * f * c1
         + 3.0 * u * f * f * c2 + f * f * f * b;
}

// Easings out (penetração/ease-out) usados pelos keyframes KfElastic,
// KfBounce e KfBack — f normalizado em [0,1] dentro do segmento.
inline double easeOutBack(double f) {
    const double c1 = 1.70158;
    const double c3 = c1 + 1.0;
    const double u = f - 1.0;
    return 1.0 + c3 * u * u * u + c1 * u * u;
}

inline double easeOutElastic(double f) {
    if (f <= 0.0) return 0.0;
    if (f >= 1.0) return 1.0;
    const double c4 = 2.0 * 3.14159265358979323846 / 3.0;
    return std::pow(2.0, -10.0 * f) * std::sin((f * 10.0 - 0.75) * c4) + 1.0;
}

inline double easeOutBounce(double f) {
    const double n1 = 7.5625;
    const double d1 = 2.75;
    if (f < 1.0 / d1) return n1 * f * f;
    if (f < 2.0 / d1) { f -= 1.5 / d1; return n1 * f * f + 0.75; }
    if (f < 2.5 / d1) { f -= 2.25 / d1; return n1 * f * f + 0.9375; }
    f -= 2.625 / d1;
    return n1 * f * f + 0.984375;
}

// Interpola os keyframes no instante `t` (timeline, em segundos), respeitando
// o modo de interpolação de cada segmento. Sem keyframes, retorna o valor base.
inline double kfValue(const QVector<Keyframe>& keys, double base, double t) {
    if (keys.isEmpty()) return base;
    if (t < keys.first().time) return base;
    if (t >= keys.last().time) return keys.last().value;
    int lo = 0, hi = (int)keys.size() - 1;
    while (lo + 1 < hi) {
        const int mid = (lo + hi) / 2;
        if (t < keys[mid].time) hi = mid;
        else lo = mid;
    }
    const Keyframe& a = keys[lo];
    const Keyframe& b = keys[lo + 1];
    const double span = b.time - a.time;
    if (span <= 1e-9) return b.value;
    const double f = (t - a.time) / span;
    switch (a.interp) {
        case KfStep:
            return a.value;
        case KfSmooth: {
            const Keyframe& p0 = (lo > 0) ? keys[lo - 1] : a;
            const Keyframe& p3 = (lo + 2 < (int)keys.size()) ? keys[lo + 2] : b;
            const double dt0 = (lo > 0) ? (b.time - p0.time) : span;
            const double m0 = (dt0 > 1e-9) ? (b.value - p0.value) / dt0 : 0.0;
            const double dt3 = (lo + 2 < (int)keys.size()) ? (p3.time - a.time) : span;
            const double m3 = (dt3 > 1e-9) ? (p3.value - a.value) / dt3 : 0.0;
            // Par isolado (só 2 keys): secante/2 em vez de cheia — dá um S
            // suave (ease) em vez de reta crua. Composto: Catmull-Rom padrão.
            // Controle em span/3 (Hermite→Bezier): a fórmula antiga usava
            // span cheio e deixava a tangente 3× íngreme (S exagerado com
            // overshoot além dos keyframes).
            const double iso = ((lo == 0) && (lo + 2 >= (int)keys.size()))
                                   ? 0.5 : 1.0;
            return cubicBezier(a.value, a.value + m0 * span * iso / 3.0,
                               b.value - m3 * span * iso / 3.0, b.value, f);
        }
        case KfBezier: {
            // Bezier paramétrico real (como o Premiere): os handles têm
            // posição própria no tempo (ox, ix) e no valor (oy, iy).
            // Resolve Bx(u)=t por Newton e avalia By(u).
            const double p1x = a.time + a.ox;
            const double p2x = b.time - b.ix;
            const double p1y = a.value + a.oy;
            const double p2y = b.value + b.iy;
            double u = f;
            for (int it = 0; it < 10; ++it) {
                const double w0 = (1.0 - u) * (1.0 - u) * (1.0 - u);
                const double w1 = 3.0 * (1.0 - u) * (1.0 - u) * u;
                const double w2 = 3.0 * (1.0 - u) * u * u;
                const double w3 = u * u * u;
                const double bx = w0 * a.time + w1 * p1x + w2 * p2x + w3 * b.time;
                const double dxdu = 3.0 * (1.0 - u) * (1.0 - u) * (p1x - a.time)
                                  + 6.0 * (1.0 - u) * u * (p2x - p1x)
                                  + 3.0 * u * u * (b.time - p2x);
                const double err = bx - t;
                if (std::fabs(err) < 1e-10) break;
                if (std::fabs(dxdu) < 1e-12) break;
                u -= err / dxdu;
                u = std::clamp(u, 0.0, 1.0);
            }
            const double w0 = (1.0 - u) * (1.0 - u) * (1.0 - u);
            const double w1 = 3.0 * (1.0 - u) * (1.0 - u) * u;
            const double w2 = 3.0 * (1.0 - u) * u * u;
            const double w3 = u * u * u;
            return w0 * a.value + w1 * p1y + w2 * p2y + w3 * b.value;
        }
        case KfElastic:
            return a.value + (b.value - a.value) * easeOutElastic(f);
        case KfBounce:
            return a.value + (b.value - a.value) * easeOutBounce(f);
        case KfBack:
            return a.value + (b.value - a.value) * easeOutBack(f);
        case KfLinear:
        default:
            return a.value + (b.value - a.value) * f;
    }
}

// Insere (ou atualiza) um keyframe no instante `time`, mantendo o vetor
// ORDENADO por tempo — kfValue usa busca binária e exige a ordem. Inserir sem
// ordenar (append) deixava a animação errada até reabrir o projeto.
inline void upsertKeyframe(QVector<Keyframe>& keys, double time, double value,
                           int interp = KfLinear) {
    for (Keyframe& k : keys)
        if (qFuzzyIsNull(k.time - time)) { k.value = value; return; }
    Keyframe k;
    k.time = time;
    k.value = value;
    k.interp = interp;
    auto it = std::lower_bound(keys.begin(), keys.end(), time,
        [](const Keyframe& kf, double t) { return kf.time < t; });
    keys.insert(it, k);
}

// Estilo do texto/título sobreposto de um clipe (usado no preview e na
// exportação). Também é o conteúdo de um TextResource compartilhado.
struct TextStyle {
    QString text;
    QString fontFamily;            // vazio = fonte padrão (DejaVu Sans)
    double textSize = 0.0;         // fração da altura do quadro (0 = padrão ~ h/18)
    bool textBold = true;
    QColor textColor{255, 255, 255};
    double textOutline = 0.0;      // largura do contorno (fração da altura; 0 = sem)
    QColor textOutlineColor{0, 0, 0};
    bool textBackground = false;   // caixa sob o texto (default: sem fundo)
    QColor textBackgroundColor{0, 0, 0, 150};
    double textX = 0.5;            // posição do texto (0..1 no quadro; 0.5 = centro)
    double textY = 0.5;
    int textAlign = 0;             // 0 = centro, 1 = esquerda, 2 = direita
    bool isEmpty() const { return text.trimmed().isEmpty(); }
};

// ── Animador de texto (estilo After Effects / Motion) ─────────────────────
// Uma propriedade aplicada a uma janela do texto, medida em caracteres,
// palavras ou linhas. É o análogo do "Text Animator + Range Selector" do AE:
// `offset` é o que os presets animam (o "Offset" do AE) — ele corre a
// janela pelo texto; `rangeIn/rangeOut` definem a faixa; `amount` a
// magnitude da propriedade.
enum TextAnimProperty {
    TextAnimOpacity = 0, // opacidade por glifo → máquina de escrever
    TextAnimPositionY,   // deslocamento vertical → cascata, fly in
    TextAnimScale,       // escala por glifo → pop palavra a palavra
    TextAnimTracking     // espaçamento entre glifos → tracking in/out
};
enum TextAnimBase {
    TextAnimChars = 0,   // caractere a caractere
    TextAnimWords,       // palavra a palavra
    TextAnimLines        // linha a linha
};

struct TextAnimator {
    bool on = false;
    int property = TextAnimOpacity;
    int basedOn = TextAnimChars;
    double amount = 1.0;    // magnitude da propriedade (unidade livre)
    double rangeIn = 0.0;   // início da janela (0..1 ao longo do texto)
    double rangeOut = 1.0;  // fim da janela (0..1 ao longo do texto)
    double offset = 0.0;    // deslocamento da janela (animável)
    bool randomize = false; // embaralha a ordem dos glifos
};

// Recurso de texto compartilhado entre clipes (cópias "unificadas" do Vegas):
// clipes que referenciam o mesmo recurso mostram/exportam o mesmo texto e
// estilo; editar um atualiza todos.
struct TextResource {
    QString id;
    TextStyle text;
};

struct MesaComposition {
    QString id;
    QString name;
    int canvasW = 1920;        // largura do canvas
    int canvasH = 1080;        // altura do canvas

    // Tracks que compõem esta Mesa (ordem = ordem de renderização, fundo → topo).
    // Cada track referencia suas props de canvas (mesaX/Y etc.) na própria Track.
    QVector<QString> trackIds;

    // ── Modo 3D (AE Classic 2010–2018) ──────────────────────────────────
    // Quando false (default), o renderer usa o caminho 2D atual — zero
    // regressão. Quando true, a Fase 1 passa a usar FOV/Z/depth.
    bool mesa3d = false;
    double camZ = 0.0;          // distância da câmera (px no espaço da cena)
    double camFov = 50.0;       // campo de visão em graus
    double camPitch = 0.0;      // inclinação (graus)
    double camYaw = 0.0;        // guinada (graus)
    double camRoll = 0.0;       // roll extra (além de camRotation 2D)
    double camPoiX = 0.0;       // point of interest (px no canvas; default centro)
    double camPoiY = 0.0;
    double camPoiZ = 0.0;
    QVector<Keyframe> kfCamZ;
    QVector<Keyframe> kfCamFov;
    QVector<Keyframe> kfCamPitch;
    QVector<Keyframe> kfCamYaw;
    QVector<Keyframe> kfCamPoiX;
    QVector<Keyframe> kfCamPoiY;
    QVector<Keyframe> kfCamPoiZ;

    // Câmera (estilo After Effects: define o enquadramento pro output).
    // A posição (camX, camY) é ABSOLUTA em px da composição (origem topo-
    // esquerda); padrão = centro da comp (canvasW/2, canvasH/2).
    double camX = 0.0;         // posição X da câmera (px absolutos no canvas)
    double camY = 0.0;         // posição Y da câmera
    double camZoom = 1.0;      // zoom (1.0 = comp inteira no output)
    double camRotation = 0.0;  // rotação da câmera em graus
    QVector<Keyframe> kfCamX;
    QVector<Keyframe> kfCamY;
    QVector<Keyframe> kfCamZoom;
    QVector<Keyframe> kfCamRotation;

    // ── Motion blur por amostragem temporal (estilo AE) ─────────────────
    // Quando ligado, o quadro é integrado por `motionBlurSamples`
    // sub-passadas distribuídas em volta do tempo atual, cobrindo
    // `motionBlurShutter` fração de quadro (1.0 = "obturador de 360°").
    // No canvas cada camada rastra o próprio transform; no preview/export a
    // câmera também rastra (redefine o enquadramento por amostra).
    bool motionBlur = false;
    int motionBlurSamples = 8;
    double motionBlurShutter = 0.5;
};

// Transições de saída: o clipe carrega um TransitionSpec (tipo, duração,
// easing, direção e intensidade) aplicado quando ele se sobrepõe ao próximo
// clipe da mesma faixa. A duração efetiva é a sobreposição (ou um valor menor
// em `duration`), limitada à duração dos dois clipes.
//  vazio/"dissolve" = crossfade; "slide" + direction = o próximo entra
//  deslizando; "zoom"/"spin"/"blur" = movimentos; os wipes legados
//  ("wipeleft", "wipetl", ...) continuam válidos para abrir .Blanc antigos.
inline bool isTransition(const QString& type) {
    return !type.isEmpty();
}

// ── Máscara (recorte de forma, animável por clipe) ────────────────────────
// Recorta a região visível do clipe em formas (retângulo/elipse/polígono),
// com feather (borda suave) e opção de inverter a seleção. Centro, tamanho e
// rotação podem ser animados por keyframes no tempo RELATIVO do clipe,
// seguindo o mesmo modelo dos keyframes de transform/crop. As coordenadas são
// NORMALIZADAS (0..1) em relação ao quadro do clipe, para o mesmo clipe se
// comportar igual em qualquer resolução (preview e export usa o mesmo espaço).
// Vários Masks no Clip::masks são aplicados em união (aditivo), como no Vegas.
struct Mask {
    QString type;               // "" | "rect" | "ellipse" | "poly"
    bool enabled = true;
    double cx = 0.5;            // centro X (normalizado 0..1)
    double cy = 0.5;            // centro Y (normalizado 0..1)
    double rx = 0.4;            // meia-largura / raio X (normalizado)
    double ry = 0.4;            // meia-altura / raio Y (normalizado)
    double rotation = 0.0;      // graus ao redor do centro
    double feather = 0.0;       // 0..0.25 (fração do quadro — faixa de borda suave)
    bool invert = false;
    QVector<QPointF> poly;      // vértices do polígono (normalizados) p/ type=="poly"

    QVector<Keyframe> kfCx;
    QVector<Keyframe> kfCy;
    QVector<Keyframe> kfRx;
    QVector<Keyframe> kfRy;
    QVector<Keyframe> kfRotation;
    QVector<Keyframe> kfFeather;

    bool hasMask() const { return !type.isEmpty() && enabled; }

    double cxAt(double rel) const { return kfValue(kfCx, cx, rel); }
    double cyAt(double rel) const { return kfValue(kfCy, cy, rel); }
    double rxAt(double rel) const { return kfValue(kfRx, std::max(0.001, rx), rel); }
    double ryAt(double rel) const { return kfValue(kfRy, std::max(0.001, ry), rel); }
    double rotAt(double rel) const { return kfValue(kfRotation, rotation, rel); }
    double featherAt(double rel) const { return kfValue(kfFeather, std::clamp(feather, 0.0, 0.25), rel); }
};

struct Clip {
    QString id;
    QString mediaId;
    QString groupId; // mesmo grupo => vídeo e áudio vinculados
    double pos = 0.0;
    double in = 0.0;
    double dur = 0.0;
    QString name;
    TransitionSpec transition; // transição de saída (tipo vazio = dissolve ao sobrepor)
    // Stream de áudio que este clipe usa (0 = primeiro). Só importa para
    // clipes de áudio de arquivos com múltiplos streams (ex.: OBS/câmera).
    int audioStreamIndex = 0;
    // Clipe independente de texto (sem mídia): desenhado/exportado como texto
    // sobre o quadro. Animável pelas propriedades normais do clipe
    // (transform, opacidade, fades, keyframes).
    bool isText = false;
    // Texto/título. textResourceId vazio => usa `text` (próprio); preenchido =>
    // usa o TextResource compartilhado (cópia unificada).
    TextStyle text;
    QString textResourceId;
    double volume = 1.0;
    double opacity = 1.0;
    double fadeIn = 0.0;
    double fadeOut = 0.0;
    double speed = 1.0;
    double brightness = 0.0;
    double contrast = 1.0;
    double saturation = 1.0;
    double blur = 0.0;
    bool grayscale = false;
    bool chromaKey = false;
    QColor chromaKeyColor{Qt::green};
    double chromaKeySimilarity = 0.15;
    double chromaKeySoftness = 0.10;    // suavidade da borda (0=dura, 1=muito suave)
    double chromaKeySpillSuppress = 0.5; // supressão de spill (0=nenhuma, 1=máxima)

    // ── Grão de filme (estética de película 16/35mm) ─────────────────────
    // Ruído monocromático animado por quadro, aplicado por cima de tudo
    // (assim como o grão real da película fica na emulsão).
    bool   filmGrain = false;
    double filmGrainAmount = 0.5; // intensidade (0..1)
    int    filmGrainSize = 1;     // tamanho do grão em pixels (1..4)

    // ── PSX (estética retrô PlayStation 1) ────────────────────────────────
    // Granulado = dithering ordenado (padrão Bayer 4x4) + quantização de cor
    // para profundidade baixa (5 bits/canal = RGB555, como o PS1).
    bool   psxEnabled = false;
    double psxDither  = 1.0;   // intensidade do granulado (0..1)
    int    psxBits    = 5;     // bits por canal (3..8; 5 = visual do PS1)

    // ── Correção de cor (estilo vegas: Lift/Gamma/Gain) ─────────────────
    // Lift: afeta os PRETOS (escala com 255 - pixel). Gamma: curva de poder
    // nos meios (1.0 = neutro). Gain: afeta os BRANCOS (escala com o pixel).
    // Faixas típicas: lift/gain em [-1, 1], gamma em [0.1, 4].
    double liftR = 0.0;
    double liftG = 0.0;
    double liftB = 0.0;
    double gammaR = 1.0;
    double gammaG = 1.0;
    double gammaB = 1.0;
    double gainR = 0.0;
    double gainG = 0.0;
    double gainB = 0.0;

    // ── Color grade estilo Lumetri (Premiere) ──────────────────────────
    // Campos numéricos na mesma escala do Lumetri (0 = neutro / default).
    double cgExposure = 0.0;       // -5..+5 EV
    double cgContrast = 0.0;       // -100..100
    double cgHighlights = 0.0;     // -100..100
    double cgShadows = 0.0;        // -100..100
    double cgWhites = 0.0;         // -100..100
    double cgBlacks = 0.0;         // -100..100
    double cgSaturation = 0.0;     // -100..100 (0 = neutro)
    double cgVibrance = 0.0;       // -100..100
    double cgTemperature = 0.0;    // -100..100 (azul↔laranja)
    double cgTint = 0.0;           // -100..100 (verde↔magenta)
    double cgFadedFilm = 0.0;      // 0..100
    double cgSharpen = 0.0;        // 0..100
    double cgVignette = 0.0;       // -100..100 (<0 escurece bordas)
    double cgVignetteFeather = 50.0; // 0..100
    double cgBlend = 1.0;          // 0..1 mix com o original
    double cgLutStrength = 1.0;    // 0..1
    QString cgLutPath;             // caminho do .cube (vazio = sem LUT)
    // Curvas RGB: pontos 0..1 ordenados por x (vazio = reta).
    QVector<QPointF> cgMasterCurve;
    QVector<QPointF> cgRCurve;
    QVector<QPointF> cgGCurve;
    QVector<QPointF> cgBCurve;

    bool hasColorGrade() const {
        return liftR != 0.0 || liftG != 0.0 || liftB != 0.0
            || gammaR != 1.0 || gammaG != 1.0 || gammaB != 1.0
            || gainR != 0.0 || gainG != 0.0 || gainB != 0.0
            || cgExposure != 0.0 || cgContrast != 0.0
            || cgHighlights != 0.0 || cgShadows != 0.0
            || cgWhites != 0.0 || cgBlacks != 0.0
            || cgSaturation != 0.0 || cgVibrance != 0.0
            || cgTemperature != 0.0 || cgTint != 0.0
            || cgFadedFilm != 0.0 || cgSharpen != 0.0
            || cgVignette != 0.0 || cgBlend != 1.0
            || !cgLutPath.isEmpty()
            || !cgMasterCurve.isEmpty() || !cgRCurve.isEmpty()
            || !cgGCurve.isEmpty() || !cgBCurve.isEmpty();
    }
    bool cgHasVignette() const { return cgVignette != 0.0; }
    bool cgHasCurves() const {
        return !cgMasterCurve.isEmpty() || !cgRCurve.isEmpty()
            || !cgGCurve.isEmpty() || !cgBCurve.isEmpty();
    }

    // ── Efeito Pierrot: LAINKA (stop motion) ─────────────────────────────
    bool lainkaEnabled = false;
    int lainkaSkip = 2;         // frame step (pulo de frame)
    double lainkaJitterPos = 0.0;  // tremida de posição (0..100)
    double lainkaJitterRot = 0.0;  // tremida de rotação (0..100)
    double lainkaJitterScale = 0.0;// tremida de escala (0..100)
    double lainkaFlicker = 0.0;    // variação de brilho (0..100)
    double lainkaFlickerSpeed = 50.0; // velocidade do flicker (0..100)
    double lainkaWarpAmount = 0.0; // distorção por grid (0..100)
    double lainkaWarpSpeed = 50.0; // velocidade do warp (0..100)
    int lainkaWarpGrid = 8;        // resolução do grid warp (4..64)
    double lainkaOnionSkin = 0.0;  // ghosting/overlay (0..100)
    double lainkaDustAmount = 0.0; // pó e sujeira (0..100)
    double lainkaScratchAmount = 0.0; // arranhões (0..100)
    int lainkaTargetFps = 8;       // FPS alvo do stop motion
    double lainkaMotionBlur = 0.0; // motion blur (0..100)
    double lainkaOpacity = 100.0;  // opacidade global (0..100)
    int lainkaAntialias = 1;       // 0=off, 1=on, 2=high quality
    int lainkaHold = 0;           // manter frame por N repetições (0..6)
    double lainkaStutter = 0.0;   // stutter aleatório (0..100)
    int lainkaPosterize = 0;      // posterização (0 off, 2..8)
    double lainkaColorShift = 0.0;// shift de cor/hue (0..100)
    double lainkaGate = 0.0;      // gate/flash (0..100)

    // ── Efeitos Pierrot: biblioteca de vídeo NATIVA (2026-12-09) ──────
    // Padrão LAINKA: função C++ pura sobre QImage, tempo alinhado a frame e
    // PRNG por id do clipe → preview e bake idênticos (paridade por
    // construção). "Loop" = animação contínua determinística (não depende
    // de estado entre frames). frei0r segue como camada extra (não descartado).

    // Wave — distorção senoidal (estilo Vegas "Wave")
    bool waveEnabled = false;
    double waveAmplitude = 30.0;   // 0..100
    double waveWavelength = 80.0;  // 10..400 px
    double waveSpeed = 50.0;       // 0..100 (velocidade do deslocamento)
    double waveVertical = 50.0;    // 0 = horizontal, 100 = vertical

    // TV Simulator — look analógico
    bool tvEnabled = false;
    double tvScanlines = 50.0;     // 0..100
    double tvRoll = 0.0;           // 0..100 (0 = sem rolagem)
    double tvJitter = 30.0;        // tremida horizontal0..100
    double tvNoise = 40.0;         // granulado0..100
    double tvAberration = 30.0;    // deslocamento RGB0..100
    double tvFlicker = 30.0;       // pulso de brilho em loop0..100

    // VHS — fita doméstica anos80/90 (Ideia #24)
    bool vhsEnabled = false;
    double vhsTracking = 50.0;     // banda de ruído que desce0..100
    double vhsDropout = 30.0;      // falhas brancas0..100
    double vhsBleed = 50.0;        // vazamento cromático horizontal0..100
    double vhsWow = 30.0;          // wow&flutter (tremida lenta)0..100
    bool vhsHeadSwitch = true;     // faixa distorcida no rodapé
    bool vhsOsd = false;           // PLAY ▶ + contador no canto

    // Game Boy — handheld4 tons (Ideia #33)
    bool gbEnabled = false;
    int gbPalette = 0;             //0=DMG (verde),1..4=variantes GBC
    double gbAmount = 100.0;       // mistura retrô0..100

    // Fantasma de fósforo — persistência do tubo (Ideia #36)
    bool ghostEnabled = false;
    double ghostStrength = 55.0;   // quanto o quadro anterior vaza0..100
    double ghostThreshold = 40.0;  // só áreas claras persistem0..100

    // Interlacing480i — campos alternados (Ideia #32, Dreamcast)
    bool interlaceEnabled = false;
    double interlaceAmount = 100.0; // força do campo anterior0..100

    // Resolução baixa + upscale nearest — look PS1 (Ideia #30)
    bool lowResEnabled = false;
    int lowResWidth = 320;          // largura alvo em px (160..640)

    // Glow — brilho suave (halo nas áreas claras)
    bool glowEnabled = false;
    double glowRadius = 30.0;      // 0..100
    double glowStrength = 50.0;    // 0..100
    double glowThreshold = 60.0;   // corte p/ área clara0..100

    // Flicker em loop — pulso tipo projetor/vinho (contínuo)
    bool flickerEnabled = false;
    double flickerAmount = 40.0;   // 0..100
    double flickerSpeed = 50.0;    // 0..100

    // Partículas para movimento — determinísticas (hash do clipe + tempo)
    bool particlesEnabled = false;
    int particlesType = 0;         // 0 = poeira, 1 = faíscas, 2 = chuva
    double particlesAmount = 50.0; // 0..100
    double particlesSpeed = 50.0;  // 0..100
    double particlesSize = 30.0;   // 0..100
    double particlesDirection = 0.0; // graus

    // Peaky — color grading sombrio (estilo Peaky Blinders): exposição
    // baixa, contraste em torno do cinza médio, dessaturação, sombras
    // frias (teal) + altas-luzes quentes (âmbar), vinheta e grão de filme.
    // Escala: exposição em stops, contraste como multiplicador, o resto
    // 0..1 (documentação em Arquivos/Relatorios — look "Peaky").
    bool peakyEnabled = false;
    double peakyExposure   = -0.25; // stops (-1..+1)
    double peakyContrast   =  1.25; // multiplicador em torno de 0.5 (0.5..2)
    double peakySaturation =  0.60; // 0 = P&B, 1 = original
    double peakyTeal       =  0.08; // tom frio nas sombras (0..0.5)
    double peakyWarm       =  0.05; // tom âmbar nas altas-luzes (0..0.4)
    double peakyVignette   =  0.35; // escurecimento das bordas (0..1)
    double peakyGrain      =  0.03; // granulação de filme (0..0.2)

    // ── Efeito Pierrot: MotiOn (motion blur) ──────────────────────────
    bool motionEnabled = false;
    double motionAmount = 0.0;     // intensidade do blur (0..100)
    double motionAngle = 0.0;      // direção em graus (0..360)
    int motionSamples = 8;         // amostras de qualidade (1..32)

    // Transform (em pixels no quadro do projeto, graus, escala multiplicativa).
    double tx = 0.0;
    double ty = 0.0;
    double scale = 1.0;
    // Achatamento/esticamento não-uniforme (escala X e Y independentes; 1.0 =
    // neutro, stica/encolhe em cada eixo sem afetar o outro).
    double scaleX = 1.0;
    double scaleY = 1.0;
    double rotation = 0.0;
    // Ponto de ancoragem (relativo ao centro: 0,0 = centro; -1,-1 = canto superior esquerdo).
    double anchorX = 0.0;
    double anchorY = 0.0;

    // Pan/Crop (fração de cada borda removida, 0..1 do quadro original).
    double cropL = 0.0;
    double cropR = 0.0;
    double cropT = 0.0;
    double cropB = 0.0;

    // ── Transform 3D do clipe (dock Pivot) ───────────────────────────────
    // Usado em clipes 3D (malha .obj) e opcional em imagens (2.5D).
    // Preview/export aplicam quando != 0; default 0 = transform 2D atual.
    double clipZ = 0.0;     // profundidade (px no espaço da cena)
    double clipRotX = 0.0;  // rotação em X (graus)
    double clipRotY = 0.0;  // rotação em Y (graus)
    QVector<Keyframe> kfClipZ;
    QVector<Keyframe> kfClipRotX;
    QVector<Keyframe> kfClipRotY;

    // Efeitos de áudio (ganhos em dB; 0 = neutro).
    double eqLow = 0.0;
    double eqMid = 0.0;
    double eqHigh = 0.0;
    bool denoise = false;
    double denoiseAmount = 12.0;
    bool normalize = false;
    bool invertPhase = false;
    // Reverb EX: mistura úmida (0..1) e tamanho de sala (0..1).
    bool reverb = false;
    double reverbMix = 0.35;
    double reverbSize = 0.5;
    // Reverb LS (plate própria) e Pitch Shift granular — estágio LynxDsp.
    bool lsReverb = false;
    double lsReverbMix = 0.30;
    double lsReverbSize = 0.5;
    bool pitch = false;
    double pitchCents = 0.0; // −1200..+1200 (±1 oitava)

    // ── Efeitos OFX (plugins de terceiros) ──────────────────────────────
    QVector<OfxPluginInstance> ofxFx;  // stack de efeitos OFX (ordem = ordem de aplicação)

    // ── Efeitos frei0r (plugins FOSS: Kdenlive/Shotcut/MLT) ─────────────
    QVector<Frei0rEffect> frei0rFx; // stack frei0r (ordem = aplicação)

    // Efeitos copiados da FAIXA DE EFEITOS para este clipe (ids). O efeito é
    // da faixa, não do clipe: quando o clipe sai da faixa, esses efeitos são
    // removidos (o clipe "sai como entrou"). Efeitos adicionados manualmente
    // pelo usuário não entram nesta lista e não são tocados.
    QStringList fromFxTrack;

    // ── Máscaras (recorte de forma animável) ────────────────────────────
    // Uma ou mais máscaras em união (aditivo). Aplicadas após o crop e antes
    // do transform, sobre o quadro do clipe. Serializadas no .Blanc.
    QVector<Mask> masks;

    // True se o clipe tem alguma máscara ativa.
    bool hasMask() const {
        for (const Mask& m : masks)
            if (m.hasMask()) return true;
        return false;
    }

    // ── Malha (warp / espremer) ────────────────────────────────────────
    // Grade de pontos normalizados 0..1 (vértices das células). Cada ponto é
    // a posição de DESTINO do vértice da grade regular; arrastar espreime/
    // estica a região (warp bilinear). Resolução livre (ex.: 2×2, 3×2, 3×3).
    QVector<QPointF> mesh;
    int meshCols = 3;          // pontos por linha (>=2)
    int meshRows = 3;          // pontos por coluna (>=2)

    bool hasMesh() const {
        return meshCols >= 2 && meshRows >= 2 && mesh.size() == meshCols * meshRows;
    }
    // Liga a malha com a grade regular (pontos uniformemente espaçados).
    void enableDefaultMesh(int cols = 3, int rows = 3) {
        meshCols = qMax(2, cols);
        meshRows = qMax(2, rows);
        mesh.clear();
        for (int j = 0; j < meshRows; ++j)
            for (int i = 0; i < meshCols; ++i)
                mesh.append(QPointF(i / double(meshCols - 1),
                                    j / double(meshRows - 1)));
    }

    // Keyframes animados (tempos em segundos da timeline).
    QVector<Keyframe> kfOpacity;
    QVector<Keyframe> kfVolume;
    QVector<Keyframe> kfTx;
    QVector<Keyframe> kfTy;
    QVector<Keyframe> kfScale;
    QVector<Keyframe> kfRotation;
    QVector<Keyframe> kfScaleX;
    QVector<Keyframe> kfScaleY;
    QVector<Keyframe> kfAnchorX;
    QVector<Keyframe> kfAnchorY;
    QVector<Keyframe> kfCropL;
    QVector<Keyframe> kfCropR;
    QVector<Keyframe> kfCropT;
    QVector<Keyframe> kfCropB;
    // ── Animador de texto (TextAnimator) ──────────────────────────────────
    // O `offset` do animador é animado por aqui: os presets de texto gravam
    // keyframes em kfTextOffset e o render avalia a janela em cada glifo.
    TextAnimator textAnim;
    QVector<Keyframe> kfTextOffset;

    // True se há animador de texto ativo com offset animado (ou estático).
    bool hasTextAnim() const {
        return textAnim.on && (!kfTextOffset.isEmpty() || textAnim.offset != 0.0);
    }
    // Offset do animador no tempo RELATIVO do clipe.
    double textAnimOffsetAt(double rel) const {
        return kfValue(kfTextOffset, textAnim.offset, rel);
    }
    // Curva de velocidade (velocity envelope / rampas): multiplicador animado
    // ao longo do tempo RELATIVO do clipe. Vazio = velocidade constante `speed`.
    QVector<Keyframe> kfSpeed;

    // True se o clipe possui qualquer transformação ativa.
    bool hasTransform() const {
        return tx != 0.0 || ty != 0.0 || scale != 1.0 || rotation != 0.0
            || scaleX != 1.0 || scaleY != 1.0
            || anchorX != 0.0 || anchorY != 0.0
            || !kfTx.isEmpty() || !kfTy.isEmpty()
            || !kfScale.isEmpty() || !kfRotation.isEmpty()
            || !kfScaleX.isEmpty() || !kfScaleY.isEmpty()
            || !kfAnchorX.isEmpty() || !kfAnchorY.isEmpty();
    }

    // True se algum pan/crop (estático ou animado) está ativo.
    bool hasCrop() const {
        return cropL > 1e-6 || cropR > 1e-6 || cropT > 1e-6 || cropB > 1e-6
            || !kfCropL.isEmpty() || !kfCropR.isEmpty()
            || !kfCropT.isEmpty() || !kfCropB.isEmpty();
    }

    bool hasAudioFx() const {
        return std::fabs(eqLow) > 0.01 || std::fabs(eqMid) > 0.01
            || std::fabs(eqHigh) > 0.01 || denoise || normalize || invertPhase
            || reverb || lsReverb || pitch;
    }

    // ── Multicâmera ──────────────────────────────────────────────────────
    // Clipe com N fontes (ângulos) sincronizadas. O ângulo ativo muda no
    // tempo via `kfAngle` (value = índice 0-based, KfStep) ou `defaultAngle`.
    // `mediaId` mantém o ângulo 0 como fallback (compat / export legado).
    // `multicamIns[i]` é o ponto de entrada na mídia do ângulo i (paralelo a
    // `multicamSources`). Teclas 1..N na timeline gravam keyframes de ângulo.
    bool isMulticam = false;
    QStringList multicamSources; // mediaIds dos ângulos (ordem = teclas 1..N)
    QVector<double> multicamIns; // in-point de cada ângulo (paralelo)
    int defaultAngle = 0;        // ângulo sem keyframe em `rel`
    QVector<Keyframe> kfAngle;   // cortes de ângulo (KfStep; value = índice)

    bool hasMulticam() const {
        return isMulticam && multicamSources.size() > 1;
    }
    // Índice do ângulo ativo no tempo RELATIVO do clipe (0-based, clampado).
    int angleAt(double rel) const {
        if (!hasMulticam()) return 0;
        const int n = int(multicamSources.size());
        if (kfAngle.isEmpty())
            return std::clamp(defaultAngle, 0, n - 1);
        int ang = defaultAngle;
        for (const Keyframe& k : kfAngle) {
            if (k.time <= rel + 1e-9) ang = (int)std::lround(k.value);
            else break;
        }
        return std::clamp(ang, 0, n - 1);
    }
    // mediaId efetivo no rel (ângulo ativo).
    QString mediaIdAt(double rel) const {
        if (!hasMulticam()) return mediaId;
        return multicamSources.value(angleAt(rel), mediaId);
    }
    // Ponto de entrada efetivo no rel (in do ângulo ativo).
    double multicamInAt(double rel) const {
        if (!hasMulticam()) return in;
        const int a = angleAt(rel);
        if (a >= 0 && a < multicamIns.size()) return multicamIns[a];
        return in;
    }
};

// ── Velocity envelope (velocidade variável / rampas) ────────────────────
// Um clipe pode ter a velocidade animada ao longo do tempo (rampas), além do
// valor base `speed`. `kfSpeed` guarda a curva do multiplicador; a posição na
// MÍDIA (source time) é a integral da velocidade ao longo do tempo relativo do
// clipe (rel = tempo da timeline − pos). Com velocidade constante v, isso
// reduz a srcTime = in + rel·v — o comportamento antigo.

// Multiplicador de velocidade em `rel` (sempre ≥ 0.01, evita divisão/0).
inline double clipSpeedAt(const Clip& c, double rel) {
    return std::max(0.01, kfValue(c.kfSpeed, c.speed, rel));
}

// true se o clipe tem uma rampa de velocidade (curva além do valor base).
inline bool hasVelocityEnvelope(const Clip& c) {
    return !c.kfSpeed.isEmpty();
}

// Posição na mídia (segundos da fonte) correspondente ao tempo relativo `rel`.
// Integra clipSpeedAt por trapézios — exato para rampas lineares e consistente
// com a pré-renderização de velocidade da exportação. Em clipes multicam, o
// ponto de entrada é o do ângulo ativo em `rel` (`multicamInAt`).
inline double clipSrcTime(const Clip& c, double rel) {
    // baseIn ≥ 0: um `in` negativo (mídia antes do início) nunca corresponde a
    // um timestamp real da fonte — o engine derrubava para 0, mas o pedido
    // viajava negativo (t=-1.7 no frameReady). Clamp aqui cobre preview,
    // export e qualquer outro consumidor do mesmo jeito (paridade).
    const double baseIn = std::max(0.0, c.multicamInAt(rel));
    if (rel <= 0.0) return baseIn;
    if (c.kfSpeed.isEmpty())
        return baseIn + rel * std::max(0.01, c.speed);
    const double upper = std::min(rel, c.dur > 0.0 ? c.dur : rel);
    const int N = std::clamp((int)std::ceil(upper * 60.0), 8, 256);
    const double h = upper / N;
    double sum = 0.5 * (clipSpeedAt(c, 0.0) + clipSpeedAt(c, upper));
    for (int i = 1; i < N; ++i)
        sum += clipSpeedAt(c, i * h);
    return baseIn + sum * h;
}

struct TrackGroup {
    QString id;
    QString name;
    bool collapsed = false; // faixas da pasta ocultas na timeline
    QString mesaId;         // vazio = pasta normal; preenchido = grupo Mesa
};

// Escolha de efeito da FAIXA DE EFEITOS (template). Diferente do clip de
// ajuste antigo (sem mídia, aplicado ao acumulado), o efeito da faixa é
// COPIADO para cada clipe que entra na faixa: o clipe renderiza a própria
// mídia com o efeito e segue editável no Express. `enabled` controla se novos
// clipes recebem o efeito.
struct TrackFx {
    QString id;            // id do efeito: pierrot_*, frei0r:<nome>, ou id OFX
    bool enabled = true;
};

// ── Equalizador paramétrico ───────────────────────────────────────────
// Uma banda por ponto na curva. Bell (peaking) usa freq+ganho+Q; Low/High
// Shelf usam freq+ganho (Q ignorado; slope fixo).
enum EqBandType { EqBell = 0, EqLowShelf = 1, EqHighShelf = 2 };

struct ParametricBand {
    bool enabled = true;
    int type = EqBell;
    double freq = 1000.0; // Hz
    double gain = 0.0;    // dB
    double q = 1.0;       // Bell apenas
};

inline constexpr double kParamEqMaxGain = 24.0;
inline constexpr double kParamEqMinFreq = 20.0;
inline constexpr double kParamEqMaxFreq = 20000.0;

// Conjunto padrão sugerido (5 bandas bell) para o botão "Padrão".
inline QVector<ParametricBand> defaultParametricEq() {
    QVector<ParametricBand> v;
    const double f[5] = { 100.0, 300.0, 1000.0, 3000.0, 8000.0 };
    for (double x : f) {
        ParametricBand b;
        b.freq = x;
        v.append(b);
    }
    return v;
}

struct Track {
    QString id;                // id único da track (para referência em MesaComposition)
    QString name;
    bool audio = false;
    // ── Faixa de efeitos (estilo AE/Premiere, azul) ─────────────────────────
    // TRUE = faixa especial que renderiza os clipes nela normalmente. Os
    // efeitos escolhidos no painel (fxEffects) são copiados para cada clipe
    // que ENTRA na faixa: o clipe renderiza a própria mídia já com o efeito e
    // segue editável no Express. A faixa nasce vazia (sem clipe de ajuste).
    bool fxTrack = false;
    // Efeitos escolhidos no painel da faixa de efeitos (apenas se fxTrack).
    // Modelo copiado para cada clipe que entra na faixa.
    QVector<TrackFx> fxEffects;
    QString blendMode = QStringLiteral("normal");
    double volume = 1.0;
    double pan = 0.0; // -1.0 (esquerda) a +1.0 (direita), 0.0 = centro
    QColor color;     // cor da faixa (inválida = paleta automática por índice)
    // FX de áudio por faixa (estilo Vegas: aplicado ao barramento da faixa,
    // depois da soma dos clipes dela e antes da mistura final).
    double eqLow = 0.0;
    double eqMid = 0.0;
    double eqHigh = 0.0;
    // Equalizador gráfico de 10 bandas da faixa (ganhos em dB, -12..+12;
    // vazio = neutro). Frequências em `graphicEqFrequencies()`.
    QVector<double> graphicEq;
    // Equalizador paramétrico da faixa (curva de nós). Vazio = neutro.
    QVector<ParametricBand> parametricEq;
    bool denoise = false;
    double denoiseAmount = 12.0;
    bool invertPhase = false;
    bool reverb = false;
    double reverbMix = 0.35;
    double reverbSize = 0.5;
    // Reverb LS (plate própria) e Pitch Shift granular — estágio LynxDsp.
    bool lsReverb = false;
    double lsReverbMix = 0.30;
    double lsReverbSize = 0.5;
    bool pitch = false;
    double pitchCents = 0.0; // −1200..+1200 (±1 oitava)
    bool hasAudioFx() const {
        return std::fabs(eqLow) > 0.01 || std::fabs(eqMid) > 0.01
            || std::fabs(eqHigh) > 0.01 || denoise || invertPhase || reverb
            || lsReverb || pitch;
    }
    bool hasGraphicEq() const {
        for (double g : graphicEq)
            if (std::fabs(g) > 0.01) return true;
        return false;
    }
    bool hasParametricEq() const {
        for (const ParametricBand& b : parametricEq)
            if (b.enabled && std::fabs(b.gain) > 0.01) return true;
        return false;
    }
    // ── Automação de áudio (mixer) ─────────────────────────────────────
    // Envelopes de áudio por faixa (tempos em segundos da timeline, absolutos).
    // kfVolume: ganho linear 0..2; kfPan: -1..+1 (equal-power).
    QVector<Keyframe> kfVolume;
    QVector<Keyframe> kfPan;
    // TRUE = o mixer está gravando automação desta faixa (modos de escrita).
    // `automationMode` nesta faixa indica o modo atual do strip.
    mutable bool automationArmed = false;
    mutable int automationMode = 0; // 0 = Touch, 1 = Write, 2 = Latch

    // Se a faixa tem qualquer envelope de automação gravado.
    bool hasAutomation() const {
        return !kfVolume.isEmpty() || !kfPan.isEmpty();
    }

    // Valor efetivo de volume em `t` (combina o volume estático com o envelope).
    double automationVolume(double t) const {
        return hasAutomation() ? kfValue(kfVolume, volume, t) : volume;
    }
    double automationPan(double t) const {
        return hasAutomation() ? kfValue(kfPan, pan, t) : pan;
    }
    // Opacidade da faixa de vídeo (0..1, estilo Vegas/FCE): a faixa inteira
    // composta com transparência sobre as de baixo.
    double opacity = 1.0;
    bool muted = false;
    bool solo = false;
    bool locked = false;
    // Toggle de saída (estilo Premiere): olho nas faixas de vídeo, alto-falante
    // nas de áudio. Se desligado, a faixa não entra na composição (vídeo) nem
    // no mix (áudio).
    bool visible = true;
    // Recolhida (seta do cabeçalho estilo Premiere): a faixa ocupa só a altura
    // mínima e o cabeçalho vira uma tira compacta com nome.
    bool collapsed = false;
    QString groupId; // pasta (TrackGroup) a que a faixa pertence; vazio = nenhuma
    int height = 0; // altura da faixa em pixels na timeline; 0 = padrão
    QVector<Clip> clips;

    // ── Propriedades de canvas (Mesa: composição 2D, estilo After Effects) ──
    // Estas propriedades são usadas quando a track pertence a um grupo Mesa.
    // Posição, escala, rotação e opacidade da track no canvas da composição.
    // O espaço da composição tem a ORIGEM no CANTO SUPERIOR ESQUERDO.
    // mesaX/mesaY = posição ABSOLUTA do ponto de âncora em px (padrão = centro
    // da comp). A cadeia de transform é AE: T(pos)·R·S·T(-âncora), onde o
    // âncora é um OFFSET do CENTRO NATURAL da layer em px da própria layer.
    double mesaX = 0.0;          // posição X da âncora no canvas (px absolutos)
    double mesaY = 0.0;          // posição Y da âncora no canvas
    // ── Mesa 3D (AE Classic) — usados só quando MesaComposition::mesa3d ──
    double mesaZ = 0.0;          // profundidade da camada (px no espaço da cena)
    double mesaRotX = 0.0;       // rotação em X (graus)
    double mesaRotY = 0.0;       // rotação em Y (graus)
    bool mesaAcceptsLights = false; // se true, a camada reage às luzes (Fase 2)
    // Malha 3D estática (OBJ) como camada da Mesa — Fase 3 MVP.
    // Vazio = camada 2D normal (clip de mídia/texto).
    QString meshPath;
    double mesaScaleX = 1.0;     // escala horizontal no canvas
    double mesaScaleY = 1.0;     // escala vertical no canvas
    double mesaRotation = 0.0;   // rotação no canvas (graus) — = rot Z
    double mesaOpacity = 1.0;    // opacidade no canvas (0..1)
    double mesaAnchorX = 0.0;    // anchor X: offset do centro natural (px da layer)
    double mesaAnchorY = 0.0;    // anchor Y: offset do centro natural (px da layer)

    // Estado da camada na Mesa (independente do resto da timeline):
    // mesaHidden = não desenhada (olho desligado); mesaLocked = não selecionável
    // nem transformável (cadeado).
    bool mesaHidden = false;
    bool mesaLocked = false;
    // Motion blur desta camada (Vegas: "Allow motion blur" por clipe). O blur
    // global da composição (Ctrl+Shift+B) só borra camadas com este flag ON.
    bool mesaMotionBlur = true;

    // Keyframes das propriedades de canvas (tempos em segundos da timeline).
    QVector<Keyframe> kfMesaX;
    QVector<Keyframe> kfMesaY;
    QVector<Keyframe> kfMesaScaleX;
    QVector<Keyframe> kfMesaScaleY;
    QVector<Keyframe> kfMesaRotation;
    QVector<Keyframe> kfMesaOpacity;
    QVector<Keyframe> kfMesaAnchorX;
    QVector<Keyframe> kfMesaAnchorY;
    // Mesa 3D: keyframes de Z e rotações XYZ.
    QVector<Keyframe> kfMesaZ;
    QVector<Keyframe> kfMesaRotX;
    QVector<Keyframe> kfMesaRotY;
};

inline QString newId() {
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

// Vermelho da seção/faixa de gravação. Definido aqui (e não na timeline) pra
// que o `Track::color` criado no modelo e a pintura da timeline usem o mesmo
// valor.
inline QColor recordingTrackColor() { return QColor(198, 62, 58); }

// Azul da faixa de efeitos. Assim como o vermelho de gravação, fica no modelo
// para timeline e exportação usarem o mesmo valor.
inline QColor fxTrackColor() { return QColor(58, 122, 198); }

// Equalizador gráfico de 10 bandas (master e por faixa de áudio). As
// frequências centrais são compartilhadas pela UI, pelo preview e pelo export.
inline constexpr int kGraphicEqBands = 10;
inline const double* graphicEqFrequencies() {
    static const double f[kGraphicEqBands] = { 31.0,  62.0,   125.0,  250.0,
                                               500.0, 1000.0, 2000.0, 4000.0,
                                               8000.0, 16000.0 };
    return f;
}

class Project {
public:
    QString name;
    int width = 1920;
    int height = 1080;
    int fps = 30;
    double audioRate = 48000.0;
    double masterVolume = 1.0;
    // Equalizador gráfico de 10 bandas do master (ganhos em dB, -12..+12;
    // vazio = neutro). Frequências em `graphicEqFrequencies()`.
    QVector<double> masterGraphicEq;
    // Equalizador paramétrico do master (curva de nós). Vazio = neutro.
    QVector<ParametricBand> masterParametricEq;
    // Preferência do projeto: usar proxies (transcode leve de 2K+) no preview
    // e thumbs. TRUE = editar com proxy (rápido); FALSE = qualidade original
    // cheia no preview. A exportação SEMPRE usa o original, independente disto.
    bool useProxies = true;

    // Revisão do projeto: incrementada a cada edição (MainWindow::setModified)
    // e a cada carregamento (fromJson). Caches de composição (MesaRenderer)
    // usam este contador como parte da chave, invalidando quadros compostos
    // quando o conteúdo muda sem precisar limpar o cache manualmente.
    quint64 revision = 0;
    void touch() { ++revision; }

    QVector<MediaItem> media;

    // Caches de busca por id (O(1) amortizado). São estado derivado e não
    // participam da serialização — podem ser descartados a qualquer momento.
    mutable QHash<QString, int> m_mediaIndex;
    mutable QHash<QString, int> m_mesaIndex;
    mutable QHash<QString, int> m_mesaTrackIndex;
    mutable int m_lastMesaTrackCount = -1;
    QVector<Track> videoTracks;
    QVector<Track> audioTracks;
    // Faixas de gravação: seção própria, pintada de vermelho, abaixo das de
    // áudio. É onde o material capturado cai. Arrastar a faixa pra cima, pra
    // dentro da seção de áudio, promove-a: ela vira uma faixa de áudio comum
    // e sai daqui (ver TimelineWidget::promoteRecordingTrack).
    QVector<Track> recordingTracks;
    QVector<Marker> markers;
    QVector<TrackGroup> trackGroups;
    // Recursos de texto compartilhados (cópias unificadas de texto).
    QVector<TextResource> textResources;
    // Composições 2D (Mesas).
    QVector<MesaComposition> mesas;

    // Estilo de texto efetivo de um clipe: recurso compartilhado se referenciado,
    // senão o próprio. Nunca retorna nulo.
    const TextStyle* textStyleFor(const Clip& c) const {
        if (!c.textResourceId.isEmpty())
            for (const TextResource& r : textResources)
                if (r.id == c.textResourceId) return &r.text;
        return &c.text;
    }
    TextStyle* textStyleFor(Clip& c) {
        if (!c.textResourceId.isEmpty())
            for (TextResource& r : textResources)
                if (r.id == c.textResourceId) return &r.text;
        return &c.text;
    }

    // Cria (ou reutiliza) um recurso de texto para o clipe e o vincula.
    void bindTextResource(Clip& c) {
        if (!c.textResourceId.isEmpty()) return;
        TextResource r;
        r.id = newId();
        r.text = c.text;
        textResources.append(r);
        c.textResourceId = r.id;
        c.text = TextStyle();
    }

    TrackGroup* findGroup(const QString& id) {
        for (auto& g : trackGroups)
            if (g.id == id) return &g;
        return nullptr;
    }

    MesaComposition* findMesa(const QString& id) {
        return const_cast<MesaComposition*>(static_cast<const Project*>(this)->findMesa(id));
    }
    const MesaComposition* findMesa(const QString& id) const {
        // Índice por id (O(1) amortizado). Reconstrói só quando o número de
        // mesas muda ou quando a entrada cacheada não bate mais (remoção +
        // inserção mantendo o mesmo tamanho).
        if (m_mesaIndex.size() != mesas.size()) {
            m_mesaIndex.clear();
            m_mesaIndex.reserve(mesas.size());
            for (int i = 0; i < mesas.size(); ++i)
                m_mesaIndex.insert(mesas[i].id, i);
        }
        auto it = m_mesaIndex.constFind(id);
        if (it == m_mesaIndex.constEnd()) return nullptr;
        const int idx = it.value();
        if (idx < 0 || idx >= mesas.size() || mesas[idx].id != id) {
            m_mesaIndex.clear();
            for (int i = 0; i < mesas.size(); ++i)
                m_mesaIndex.insert(mesas[i].id, i);
            it = m_mesaIndex.constFind(id);
            if (it == m_mesaIndex.constEnd()) return nullptr;
            if (it.value() < 0 || it.value() >= mesas.size() || mesas[it.value()].id != id)
                return nullptr;
            return &mesas[it.value()];
        }
        return &mesas[idx];
    }

    // Mesa que contém a track `trackId` (via mesa.trackIds, a fonte da
    // verdade). Retorna nulo se a track não pertence a nenhuma Mesa. Não usa
    // o vínculo track.groupId→group.mesaId, que pode se perder se a pasta for
    // excluída/desagrupada.
    const MesaComposition* findMesaForTrack(const QString& trackId) const {
        // Índice trackId -> mesa (O(1) amortizado). Mesma estratégia de
        // findMesa: reconstrói quando o número de mesas muda ou quando a
        // entrada cacheada não bate.
        if (m_mesaTrackIndex.size() != m_lastMesaTrackCount) {
            m_mesaTrackIndex.clear();
            m_lastMesaTrackCount = mesas.size();
            for (int i = 0; i < mesas.size(); ++i)
                for (const QString& tid : mesas[i].trackIds)
                    m_mesaTrackIndex.insert(tid, i);
        }
        auto it = m_mesaTrackIndex.constFind(trackId);
        if (it == m_mesaTrackIndex.constEnd()) return nullptr;
        const int idx = it.value();
        if (idx < 0 || idx >= mesas.size()) return nullptr;
        if (!mesas[idx].trackIds.contains(trackId)) {
            // cache stale: reconstrói
            m_mesaTrackIndex.clear();
            m_lastMesaTrackCount = mesas.size();
            for (int i = 0; i < mesas.size(); ++i)
                for (const QString& tid : mesas[i].trackIds)
                    m_mesaTrackIndex.insert(tid, i);
            it = m_mesaTrackIndex.constFind(trackId);
            if (it == m_mesaTrackIndex.constEnd()) return nullptr;
            const int idx2 = it.value();
            if (idx2 < 0 || idx2 >= mesas.size() || !mesas[idx2].trackIds.contains(trackId))
                return nullptr;
            return &mesas[idx2];
        }
        return &mesas[idx];
    }

    void addMarker(const Marker& m) {
        markers.append(m);
        std::sort(markers.begin(), markers.end(),
                  [](const Marker& a, const Marker& b) { return a.time < b.time; });
    }

    void addTrack(bool audio) {
        Track t;
        t.id = newId();
        t.audio = audio;
        t.name = audio
            ? QString("Audio %1").arg(audioTracks.size() + 1)
            : QString("Video %1").arg(videoTracks.size() + 1);
        (audio ? audioTracks : videoTracks).append(t);
    }

    // Cria uma FAIXA DE EFEITOS (azul). Os clipes movidos para ela recebem uma
    // cópia dos efeitos escolhidos no painel da faixa (Track::fxEffects): a
    // faixa não tem clipe de ajuste pré-criado. `atTop` = insere no topo
    // (índice 0, acima de tudo); senão, no fim da pilha de vídeo.
    void addFxTrack(bool atTop = true) {
        Track t;
        t.id = newId();
        t.audio = false;
        t.fxTrack = true;
        t.name = QStringLiteral("Efeitos");
        t.color = fxTrackColor();
        if (atTop) videoTracks.insert(0, t);
        else videoTracks.append(t);
    }

    void removeTrack(bool audio, int index) {
        const QVector<Track>& src = audio ? audioTracks : videoTracks;
        if (index < 0 || index >= src.size()) return;
        const QString tid = src[index].id;
        if (audio) {
            audioTracks.remove(index);
        } else {
            videoTracks.remove(index);
        }
        // Remove a referência da track em qualquer Mesa (evita cantos vazios
        // e "conteúdo" que some ao reabrir o projeto).
        if (!tid.isEmpty())
            for (MesaComposition& m : mesas)
                m.trackIds.removeAll(tid);
    }

    // Cria uma faixa de gravação (seção vermelha). É a última faixa criada,
    // então a numeração usa o total, não o índice.
    void addRecordingTrack() {
        Track t;
        t.id = newId();
        t.audio = true;
        t.name = QString("Gravação %1").arg(recordingTracks.size() + 1);
        t.color = recordingTrackColor();
        recordingTracks.append(t);
    }

    void removeRecordingTrack(int index) {
        if (index < 0 || index >= recordingTracks.size()) return;
        const QString tid = recordingTracks[index].id;
        recordingTracks.remove(index);
        if (!tid.isEmpty())
            for (MesaComposition& m : mesas)
                m.trackIds.removeAll(tid);
    }

    // Promove a faixa de gravação `index` para a seção de áudio, na posição
    // `audioIndex` (ou no fim, se < 0). É o que acontece quando o usuário
    // arrasta a faixa vermelha pra cima: ela deixa de ser de gravação e vira
    // uma faixa de áudio comum, mantendo id, nome, clipes e envelopes.
    void promoteRecordingTrack(int index, int audioIndex = -1) {
        if (index < 0 || index >= recordingTracks.size()) return;
        const Track t = recordingTracks[index];
        recordingTracks.removeAt(index);
        if (audioIndex < 0 || audioIndex > audioTracks.size())
            audioIndex = audioTracks.size();
        audioTracks.insert(audioIndex, t);
    }

    const MediaItem* findMedia(const QString& id) const {
        if (m_mediaIndex.size() != media.size()) {
            m_mediaIndex.clear();
            m_mediaIndex.reserve(media.size());
            for (int i = 0; i < media.size(); ++i)
                m_mediaIndex.insert(media[i].id, i);
        }
        auto it = m_mediaIndex.constFind(id);
        if (it == m_mediaIndex.constEnd()) return nullptr;
        const int idx = it.value();
        if (idx < 0 || idx >= media.size() || media[idx].id != id) {
            m_mediaIndex.clear();
            for (int i = 0; i < media.size(); ++i)
                m_mediaIndex.insert(media[i].id, i);
            it = m_mediaIndex.constFind(id);
            if (it == m_mediaIndex.constEnd()) return nullptr;
            const int idx2 = it.value();
            if (idx2 < 0 || idx2 >= media.size() || media[idx2].id != id)
                return nullptr;
            return &media[idx2];
        }
        return &media[idx];
    }

    double duration() const {
        double d = 0.0;
        for (const auto& t : videoTracks)
            for (const auto& c : t.clips)
                d = std::max(d, c.pos + c.dur);
        for (const auto& t : audioTracks)
            for (const auto& c : t.clips)
                d = std::max(d, c.pos + c.dur);
        for (const auto& t : recordingTracks)
            for (const auto& c : t.clips)
                d = std::max(d, c.pos + c.dur);
        return d;
    }

    // ── Schema do .Blanc versionado ──────────────────────────────────────
    // toJson() carimba `schemaVersion` = kSchemaVersion e `formatGroup` =
    // PIERROT_VERSION_GROUP (grupo legível:0.8, 0.8.1… compartilham o mesmo
    // formato). Arquivos SEM schemaVersion são v0 (legado puro). Cada
    // mudança INCOMPATÍVEL no formato segue o passo:
    //   1. cria a constante kSchema<Nome> = <nova versão>;
    //   2. no fromJson, adiciona `if (ver < kSchema<Nome>) { ...migra... }`
    //      no fim da leitura, em ordem cronológica (NUNCA renumerar nem
    //      remover passos já publicados);
    //   3. sobe kSchemaVersion (e o PIERROT_VERSION_GROUP, se o grupo mudar).
    // Arquivos gravados por um app MAIS NOVO (ver > kSchemaVersion) são
    // RECUSADOS (fromJson devolve false, sem carregar nada): abrir formato
    // desconhecido em binário velho é a receita de corrupção silenciosa.
    // Grupo 0.8+ recusa; o 0.7.1 já distribuído carregava "defensivo".
    static constexpr int kSchemaVersion = 2;
    // v0 → v1: mesaX/mesaY/camX/camY deixaram de ser offsets do centro e
    // passaram a ser px absolutos (marcador legado `mesaPosAbs`, anterior ao
    // schemaVersion — para arquivos v0 ele continua sendo a autoridade).
    static constexpr int kSchemaMesaPosAbs = 1;
    // v1 → v2: carimbo do GRUPO de versão (grupo 0.8, era Laartman v0.4).
    // Nenhum campo muda em relação ao schema 1 — o bump marca a fronteira:
    // arquivos v2+ são recusados em apps de schema < 2 (0.7 e anteriores),
    // e o 0.8+ recusa arquivos de schema mais novo.
    static constexpr int kSchemaFormatGroup = 2;

    // Leitura do carimbo de um objeto .Blanc ANTES de carregar (para a UI
    // decidir aviso de conversão/recusa sem tocar no modelo).
    static int schemaOf(const QJsonObject& o) { return o["schemaVersion"].toInt(0); }
    static QString formatGroupOf(const QJsonObject& o) {
        return o["formatGroup"].toString();
    }

    // ── Mídia ausente em disco (tela de relink, estilo Vegas) ────────────
    // Um MediaItem cujo filePath gravado não existe mais no disco (arquivo
    // movido, renomeado ou apagado).
    struct MissingMedia {
        QString id;   // MediaItem::id
        QString name; // nome de exibição (MediaItem::name)
        QString path; // filePath gravado — o que sumiu
    };

    // Varre a chave "media" do JSON do projeto e devolve os itens cujo
    // filePath NÃO existe em disco. Mídias geradas (isSolid) e caminhos
    // vazios nunca contam — elas não apontam pra arquivo nenhum. É a base
    // da tela de relink; roda ANTES do fromJson pra que cancelar a tela
    // não toque no projeto atual.
    static QVector<MissingMedia> findMissingMedia(const QJsonObject& projectJson);

    // Reconecta em lote: para cada (caminho antigo → caminho novo) do
    // mapa, re-aponta TODO item de "media" cujo filePath casa com o
    // antigo (o mesmo arquivo pode estar importado mais de uma vez).
    // Devolve quantos itens foram alterados.
    static int relinkMedia(QJsonObject& projectJson,
                           const QHash<QString, QString>& relinks);

    // Exclui do JSON as mídias escolhidas (id de MediaItem) e TODOS os
    // clipes que usam elas — sem isso sobrariam clipes órfãos apontando
    // pra arquivo apagado (quebram preview e export). É o mesmo efeito do
    // "Remover" da pool de mídias, só que aplicado ANTES do fromJson: o
    // projeto nasce sem elas e a tela de relink não avisa de novo na
    // próxima abertura. Devolve quantas mídias saíram do pool.
    static int removeMissingMedia(QJsonObject& projectJson,
                                  const QStringList& mediaIds);

    QJsonObject toJson() const;
    // false = RECUSADO (schema mais novo que o suportado); o projeto NÃO é
    // modificado. Arquivos antigos (schema menor) carregam com migração.
    bool fromJson(const QJsonObject& obj);
};
