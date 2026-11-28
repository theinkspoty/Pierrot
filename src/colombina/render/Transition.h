// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

// Avaliador único de transições. Card da dock, preview e export chamam
// `evaluate()` com o MESMO spec/progresso — a miniatura não pode divergir do
// render. Regra de ouro do projeto: preview e export reproduzem o mesmo efeito.
//
// O modelo continua simples e compatível com os projetos 0.8:
//   - a transição é uma propriedade do clipe de SAÍDA;
//   - a duração efetiva é a sobreposição entre ele e o próximo clipe (ou um
//     valor menor, se `duration` > 0), limitada à duração dos dois;
//   - `type` vazio = dissolve (comportamento histórico quando há sobreposição).
//
// Só entram aqui efeitos composáveis por alpha + transform + blur fixo. Wipes
// de forma/luma (círculo, relógio, textura) exigem máscara pré-renderizada e
// ficam para uma fase seguinte.

#include <QString>

#include <algorithm>
#include <cmath>

struct TransitionSpec {
    QString type;        // dissolve, slide, zoom, spin, blur, wipeleft...
    double duration = 0.0; // 0 = usa a sobreposição inteira
    int easing = 0;      // 0 linear, 1 smooth, 2 ease-in, 3 ease-out
    int direction = 0;   // 0 esquerda, 1 direita, 2 cima, 3 baixo
    double intensity = 0.5;

    bool isActive() const { return !type.isEmpty(); }
};

namespace transition {

// Mesmos valores gravados no .Blanc / ClipAttrs.
enum Easing {
    EaseLinear = 0,
    EaseSmooth = 1,
    EaseIn = 2,
    EaseOut = 3,
};

enum Direction {
    DirLeft = 0,
    DirRight = 1,
    DirUp = 2,
    DirDown = 3,
};

using Spec = TransitionSpec;

// Estado de uma camada em um instante da transição. Offsets em fração do
// quadro (1.0 = largura/altura inteira), blur em fração da largura.
struct State {
    double aFront = 1.0, aBack = 1.0;
    double sFront = 1.0, sBack = 1.0;
    double rotFront = 0.0, rotBack = 0.0;
    double dxFront = 0.0, dyFront = 0.0;
    double dxBack = 0.0, dyBack = 0.0;
    double blurFront = 0.0, blurBack = 0.0;
};

inline double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }

inline double eased(double p, int easing) {
    p = clamp01(p);
    switch (easing) {
    case EaseSmooth: return p * p * (3.0 - 2.0 * p);
    case EaseIn:     return p * p;
    case EaseOut:    return 1.0 - (1.0 - p) * (1.0 - p);
    default:         return p;
    }
}

// Intensidade 0..1 -> raio do box blur como fração da largura. 1.8% em 1920
// dá ~35 px no máximo; 0.5 (default) ~17 px. O preview usa a mesma fração no
// frame decodificado e o export em W, então o desfoque é resolution-independent.
inline double blurFraction(double intensity) {
    return 0.018 * clamp01(intensity);
}

// Spec padrão ao aplicar um tipo pela UI. Os movimentos ganham easing suave;
// alpha (dissolve/blur) e wipes legados ficam lineares para casar com o
// `fade`/expressão do ffmpeg.
inline Spec defaultSpec(const QString& type, int direction = DirLeft) {
    Spec s;
    s.type = type;
    s.direction = std::clamp(direction, 0, 3);
    if (type == QStringLiteral("slide") || type == QStringLiteral("zoom")
        || type == QStringLiteral("spin"))
        s.easing = EaseSmooth;
    return s;
}

// Duração efetiva: 0 = toda a sobreposição; um valor menor completa antes do
// fim da sobreposição (o clipe da frente fica opaco por cima até o corte).
inline double effectiveDuration(const Spec& s, double overlap) {
    if (overlap <= 0.0) return 0.0;
    if (s.duration > 1e-9) return std::min(s.duration, overlap);
    return overlap;
}

// Progresso 0..1 -> estado das duas camadas.
//   dissolve/blur/zoom/spin: alpha da frente é LINEAR (fade do ffmpeg);
//   transform (dx/dy, escala, rotação) usa o easing escolhido.
inline State evaluate(const Spec& s, double progress) {
    State st;
    const double p = clamp01(progress);
    const double e = eased(p, s.easing);
    const double k = clamp01(s.intensity);
    const double inv = 1.0 - e;

    if (s.type == QStringLiteral("dissolve")) {
        st.aFront = p;
    } else if (s.type == QStringLiteral("blur")) {
        // O clipe de SAÍDA desfoca durante a janela; a frente entra nítida.
        // Blur fixo (não rampa) porque o ffmpeg não anima sigma de forma
        // confiável. Ao fim da janela a camada de trás já está coberta.
        st.aFront = p;
        st.blurBack = blurFraction(k);
    } else if (s.type == QStringLiteral("zoom")) {
        // B começa ampliado e assenta em 1.0 enquanto o alpha sobe.
        st.aFront = p;
        st.sFront = 1.0 + 0.6 * k * inv;
    } else if (s.type == QStringLiteral("spin")) {
        // Giro de até 180° (90° no default) + leve zoom para não abrir quinas.
        st.aFront = p;
        st.sFront = 1.0 + 0.15 * k * inv;
        st.rotFront = 180.0 * k * inv;
    } else if (s.type == QStringLiteral("slide")) {
        // B desliza de fora até o lugar. Sem alpha: cobre A progressivamente.
        if (s.direction == DirRight) st.dxFront = -inv;
        else if (s.direction == DirUp) st.dyFront = inv;
        else if (s.direction == DirDown) st.dyFront = -inv;
        else st.dxFront = inv;
    } else if (s.type == QStringLiteral("wipeleft")) {
        st.dxFront = inv;
    } else if (s.type == QStringLiteral("wiperight")) {
        st.dxFront = -inv;
    } else if (s.type == QStringLiteral("wipeup")) {
        st.dyFront = inv;
    } else if (s.type == QStringLiteral("wipedown")) {
        st.dyFront = -inv;
    } else if (s.type == QStringLiteral("wipetl")) {
        st.dxFront = inv;
        st.dyFront = inv;
    } else if (s.type == QStringLiteral("wipetr")) {
        st.dxFront = -inv;
        st.dyFront = inv;
    } else if (s.type == QStringLiteral("wipebr")) {
        st.dxFront = -inv;
        st.dyFront = -inv;
    } else if (s.type == QStringLiteral("wipebl")) {
        st.dxFront = inv;
        st.dyFront = -inv;
    } else {
        // Tipo desconhecido (arquivo de outra versão): dissolve é o fallback
        // histórico e o que o exporter sempre fez com string vazia.
        st.aFront = p;
    }
    return st;
}

// A mesma curva de `eased()`, mas em expressão ffmpeg com a variável `t`.
// Usada pelo exporter para slide/zoom/spin; o alpha continua linear via
// `fade` (por isso não há curva aqui para ele).
inline QString easingExpr(const QString& progressExpr, int easing) {
    const QString p = QStringLiteral("(%1)").arg(progressExpr);
    switch (easing) {
    case EaseSmooth: return QStringLiteral("(%1*%1*(3-2*%1))").arg(p);
    case EaseIn:     return QStringLiteral("(%1*%1)").arg(p);
    case EaseOut:    return QStringLiteral("(1-(1-%1)*(1-%1))").arg(p);
    default:         return p;
    }
}

} // namespace transition
