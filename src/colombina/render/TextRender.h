// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QRectF>
#include <QStringList>

#include "colombina/models/Project.h"

// Layout e desenho de TextStyle (títulos) compartilhados entre o preview, o
// pantalone de texto e o export. Antes estas três rotinas duplicavam a quebra de
// linha, o dimensionamento da fonte e a geração do QPainterPath.
namespace textrender {

struct Layout {
    QFont font;
    QStringList wrapped;
    double lineHeight = 0.0;
    double ascent = 0.0;
    double pad = 0.0;
    double bw = 0.0;
    double bh = 0.0;
};

inline Layout layout(const TextStyle& st, double W, double H) {
    Layout L;
    const double sizeFrac = st.textSize > 0.0 ? st.textSize : (1.0 / 18.0);
    const int pxSize = qMax(4, (int)qRound(sizeFrac * H));
    if (!st.fontFamily.isEmpty()) L.font.setFamily(st.fontFamily);
    L.font.setPixelSize(pxSize);
    L.font.setBold(st.textBold);
    const QFontMetricsF fm(L.font);

    const double maxW = W * 0.9;
    for (const QString& raw : st.text.split(QLatin1Char('\n'))) {
        if (raw.isEmpty()) { L.wrapped << QString(); continue; }
        QString cur;
        const QStringList words = raw.split(QLatin1Char(' '));
        for (const QString& w : words) {
            const QString trial = cur.isEmpty() ? w : cur + QLatin1Char(' ') + w;
            if (fm.horizontalAdvance(trial) <= maxW || cur.isEmpty())
                cur = trial;
            else { L.wrapped << cur; cur = w; }
        }
        L.wrapped << cur;
    }

    double tw = 0.0;
    for (const QString& l : L.wrapped) tw = qMax(tw, fm.horizontalAdvance(l));
    const double th = L.wrapped.size() * fm.height();
    L.lineHeight = fm.height();
    L.ascent = fm.ascent();
    L.pad = pxSize * 0.25;
    L.bw = tw + 2.0 * L.pad;
    L.bh = th + 2.0 * L.pad;
    return L;
}

// Caixa relativa ao centro do quadro (preview e pantalone aplicam o transform
// do clipe em torno do centro).
inline QRectF centeredBox(const TextStyle& st, const Layout& L, double W, double H) {
    double x;
    if (st.textAlign == 1) x = st.textX * W - W / 2.0;
    else if (st.textAlign == 2) x = st.textX * W - L.bw - W / 2.0;
    else x = st.textX * W - L.bw / 2.0 - W / 2.0;
    const double y = st.textY * H - L.bh / 2.0 - H / 2.0;
    return QRectF(x, y, L.bw, L.bh);
}

// ── Animador de texto (estilo After Effects / Motion) ─────────────────────
// `offset` já vem avaliado no tempo pelo chamador (kfTextOffset). Sem ctx,
// o paint continua desenhando linha a linha, como sempre.
struct AnimCtx {
    const TextAnimator* a = nullptr;
    double offset = 0.0;
};

// Quantidade de unidades que o animator percorre (glifos / palavras /
// linhas) — usada pra normalizar o índice de cada uma em 0..1.
inline int animUnitCount(const Layout& L, const TextAnimator& a) {
    if (a.basedOn == TextAnimLines) return qMax(1, L.wrapped.size());
    int n = 0;
    for (const QString& line : L.wrapped) {
        if (a.basedOn == TextAnimWords)
            n += qMax(1, line.simplified().split(QLatin1Char(' ')).size());
        else
            n += line.size();
    }
    return qMax(1, n);
}

// Quanto a unidade está "em repouso" (1 = estado base, 0 = totalmente
// animada). Modelo de varredura: a janela corre de rangeIn a rangeOut e
// `offset` empurra a borda por ela, com transição suave de `soft`.
// Unidades FORA da janela ficam em 1 — o animador não toca nelas.
inline double animUnitRest(const TextAnimator& a, double progress,
                           double u, int i) {
    if (a.randomize) {
        // Embaralha de forma determinística (hash do índice): mesma
        // entrada, mesma ordem em todo frame.
        const uint h = uint(i) * 2654435761u;
        u = double(h % 1000u) / 1000.0;
    }
    if (u < a.rangeIn || u > a.rangeOut) return 1.0;
    const double span = qMax(1e-6, a.rangeOut - a.rangeIn);
    const double s = std::clamp((u - a.rangeIn) / span, 0.0, 1.0);
    const double soft = 0.35;
    return std::clamp((progress * (1.0 + soft) - s) / soft, 0.0, 1.0);
}

// Desenha o texto unidade por unidade (glifo / palavra / linha), aplicando
// a propriedade do animador em cada uma. O outline é strokeado por unidade
// antes do preenchimento — mesma receita do paint simples.
inline void paintAnimated(QPainter& p, const TextStyle& st, const Layout& L,
                          const QRectF& box, double H, const AnimCtx& ctx) {
    if (st.textBackground) p.fillRect(box, st.textBackgroundColor);
    const TextAnimator& a = *ctx.a;
    const QFontMetricsF fm(L.font);
    const double baseline0 = box.top() + L.pad + L.ascent;
    const int total = animUnitCount(L, a);
    const bool perLine = (a.basedOn == TextAnimLines);

    p.setFont(L.font);
    int global = 0;
    for (int li = 0; li < L.wrapped.size(); ++li) {
        const QString& line = L.wrapped[li];
        const double baseline = baseline0 + li * L.lineHeight;

        // Unidades desta linha.
        QStringList units;
        if (perLine) {
            units << line;
        } else if (a.basedOn == TextAnimWords) {
            units = line.simplified().split(QLatin1Char(' '));
        } else {
            for (const QChar c : line) units << QString(c);
        }
        if (units.isEmpty()) continue;

        double x = box.left() + L.pad;
        double extraAdv = 0.0; // acumulado do Tracking (em px)
        for (int u = 0; u < units.size(); ++u, ++global) {
            const QString& t = units[u];
            if (t.isEmpty()) continue;
            const double adv = fm.horizontalAdvance(t);

            const double un = (total > 1) ? double(global) / double(total - 1)
                                          : 0.0;
            const double k = animUnitRest(a, ctx.offset, un, global);
            const double inv = 1.0 - k; // quanto está animado

            double dy = 0.0, sc = 1.0, alpha = 1.0;
            switch (a.property) {
            case TextAnimOpacity:  alpha = k; break;
            case TextAnimPositionY: dy = inv * a.amount * H; break;
            case TextAnimScale:    sc = 1.0 - inv * a.amount; break;
            case TextAnimTracking: extraAdv = inv * a.amount * L.lineHeight; break;
            }

            const double dx = extraAdv;
            const double cx = x + adv / 2.0;
            const double cy = baseline - fm.ascent() / 2.0;

            p.save();
            p.setOpacity(std::clamp(alpha, 0.0, 1.0));
            if (sc != 1.0 || dy != 0.0) {
                p.translate(cx, cy + dy);
                p.scale(sc, sc);
                p.translate(-cx, -cy);
            }
            p.translate(dx, 0.0);
            if (st.textOutline > 0.0) {
                QPainterPath path;
                path.addText(QPointF(x, baseline), L.font, t);
                QPen pen(st.textOutlineColor,
                         qMax(1.0, st.textOutline * H),
                         Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
                p.strokePath(path, pen);
            }
            p.setPen(st.textColor);
            p.drawText(QPointF(x, baseline), t);
            p.restore();

            x += adv;
        }
    }
    Q_UNUSED(H);
}

// Caixa em coordenadas absolutas do quadro (export aplica o transform adiante).
inline QRectF absoluteBox(const TextStyle& st, const Layout& L, double W, double H) {
    double x;
    if (st.textAlign == 1) x = st.textX * W;
    else if (st.textAlign == 2) x = st.textX * W - L.bw;
    else x = st.textX * W - L.bw / 2.0;
    const double y = st.textY * H - L.bh / 2.0;
    return QRectF(x, y, L.bw, L.bh);
}

inline void paint(QPainter& p, const TextStyle& st, const Layout& L,
                  const QRectF& box, double H, const AnimCtx* anim = nullptr) {
    // Com animador ativo: desenha unidade por unidade (glifo / palavra /
    // linha) e aplica a propriedade da janela em cada uma.
    if (anim && anim->a && anim->a->on) {
        paintAnimated(p, st, L, box, H, *anim);
        return;
    }
    if (st.textBackground) p.fillRect(box, st.textBackgroundColor);
    const double baseline = box.top() + L.pad + L.ascent;
    if (st.textOutline > 0.0) {
        QPainterPath path;
        for (int i = 0; i < L.wrapped.size(); ++i)
            path.addText(QPointF(box.left() + L.pad, baseline + i * L.lineHeight),
                         L.font, L.wrapped[i]);
        QPen pen(st.textOutlineColor, qMax(1.0, st.textOutline * H),
                 Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.strokePath(path, pen);
    }
    // Preenchimento via drawText (não fillPath): fontes de emoji colorido
    // (Noto Color Emoji etc.) não geram contour via addText e sumiam do
    // frame; drawText renderiza o glifo nativo, mantendo a cor do emoji.
    p.setFont(L.font);
    p.setPen(st.textColor);
    for (int i = 0; i < L.wrapped.size(); ++i)
        p.drawText(QPointF(box.left() + L.pad, baseline + i * L.lineHeight),
                   L.wrapped[i]);
}

} // namespace textrender
