// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/timeline/TimelineWidget.h"
#include "colombina/models/Project.h"
#include "ui/dialogs/SettingsDialog.h"
#include "colombina/ffmpeg/MediaCache.h"
#include "colombina/generators.h"
#include "ui/timeline/TlLog.h"
#include "ui/core/Theme.h"

#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QStyleOptionRubberBand>
#include <QRubberBand>
#include <QStyle>
#include <QFileInfo>
#include <QtMath>
#include <QElapsedTimer>
#include <QFont>
#include <QMenu>
#include <QAction>

#include <algorithm>
#include <cmath>

#include "ui/timeline/TimelinePaintPriv.h"
#include "ui/audio/MixerWidget.h"

// ── Geometria dos controles do cabeçalho (desenho e hit-test usam a mesma) ──
// Layout estilo Vegas / referência:
//   • Barra vertical colorida à esquerda (0..24px, altura total da faixa)
//     com o número da faixa centralizado.
//   • Linha 1 (y+4, 18px): identificador + nome (`V1 (Video 1)` / `A1 (Audio 1)`)
//     à esquerda; à direita: olho (vídeo) ou M / S (áudio), cadeado e menu (≡).
//   • Linha 2 (y+26, 18px): valor (`Opacidade: 100%` / `Vol: 0.0 dB`) + slider
//     horizontal interativo; no áudio, mini escala dB + meter à direita.
//   • Faixa recolhida/baixa: barra colorida + seta + nome + olho/falante + cadeado.

static constexpr int kColorStripW = 24;

// Cadeado pequeno do cabeçalho (definido abaixo de drawTrackHeader). As
// cores têm padrão do tema; o modo card passa a tinta do card.
static void drawTrackLockIcon(QPainter& p, const QRect& r, bool locked,
                              const QColor& cNormal = themeColors().iconMuted,
                              const QColor& cLocked = themeColors().trackLabelText);

// Ícone de menu (≡) do cabeçalho.
static void drawTrackMenuIcon(QPainter& p, const QRect& r, const QColor& c) {
    p.setPen(QPen(c, 1.4, Qt::SolidLine, Qt::RoundCap));
    const int x0 = r.x() + 3;
    const int x1 = r.right() - 3;
    const int cy = r.center().y();
    p.drawLine(x0, cy - 4, x1, cy - 4);
    p.drawLine(x0, cy,     x1, cy);
    p.drawLine(x0, cy + 4, x1, cy + 4);
}

QRect TimelineWidget::headerBtnRect(int y, int slot) const {
    const int yTop = y + 2;
    switch (slot) {
      case 0:  return QRect(kColorStripW + 2, yTop, 12, 18);  // recolher/expandir (fx/mini)
      case 5:  return QRect(kHeaderW - 58, yTop, 18, 18);     // olho (vídeo)
      case 6:  return QRect(kHeaderW - 78, yTop, 18, 18);     // M (áudio)
      case 7:  return QRect(kHeaderW - 58, yTop, 18, 18);     // S (áudio)
      case 9:  return QRect(kHeaderW - 38, yTop, 16, 18);     // cadeado
      case 10: return QRect(kHeaderW - 20, yTop, 16, 18);     // menu (≡)
    }
    return QRect();
}

// Nome da faixa na linha 1 — também posiciona o editor inline de nome.
QRect TimelineWidget::headerNameRect(int y) const {
    return QRect(kColorStripW + 8, y + 2, kHeaderW - kColorStripW - 8 - 82, 16);
}

// Cadeado na linha 1 (à esquerda do botão ≡).
QRect TimelineWidget::headerLockRect(int y) const {
    return headerBtnRect(y, 9);
}

// Slider horizontal de Opacidade (vídeo) ou Volume (áudio) na linha 2.
QRect TimelineWidget::headerSliderRect(int y, bool audio) const {
    const int x0 = kColorStripW + 90;
    const int rightMargin = audio ? 30 : 10;
    return QRect(x0, y + 20, std::max(24, kHeaderW - x0 - rightMargin), 14);
}

// Slider de Pan na linha 3 (só áudio) — Vol/Pan/Level estilo Vegas.
QRect TimelineWidget::headerPanRect(int y) const {
    const int x0 = kColorStripW + 90;
    return QRect(x0, y + 36, std::max(24, kHeaderW - x0 - 30), 14);
}

// ── Faixa recolhida (estilo Vegas — print de referência,36px): seta +
// CHIP numerado + ícone do tipo + nome … M S (áudio), olho, cadeado, ≡
// Colunas (kHeaderW=224): seta2, chip18, ícone36, nome52 (largura82);
// direita: M138, S156, olho174, cadeado192, ≡208 (gap2,14-16px).
QRect TimelineWidget::headerMiniNameRect(int y, int rowH) const {
    return QRect(52, y + (rowH - 14) / 2, 82, 14);
}
QRect TimelineWidget::headerMiniToggleRect(int y, int rowH) const {
    return QRect(kHeaderW - 50, y + (rowH - 14) / 2, 16, 14);
}
QRect TimelineWidget::headerMiniLockRect(int y, int rowH) const {
    return QRect(kHeaderW - 32, y + (rowH - 14) / 2, 14, 14);
}
QRect TimelineWidget::headerMiniArrowRect(int y, int rowH) const {
    return QRect(2, y + (rowH - 12) / 2, 12, 12);
}
QRect TimelineWidget::headerMiniMsRect(int y, int rowH, int slot) const {
    return QRect(slot == 6 ? kHeaderW - 86 : kHeaderW - 68,
                 y + (rowH - 14) / 2, 16, 14);
}
QRect TimelineWidget::headerMiniMenuRect(int y, int rowH) const {
    return QRect(kHeaderW - 16, y + (rowH - 14) / 2, 14, 14);
}

// VU meter vertical do áudio, na borda direita da linha 2.
QRect TimelineWidget::headerMeterRect(int y, int rowH) const {
    const int top = y + 25;
    const int bottom = y + rowH - kResizeHandleH - 2;
    if (bottom - top < 8) return QRect();
    return QRect(kHeaderW - 8, top, 4, bottom - top);
}

// Seta de recolher/expandir do cabeçalho (▾ expandida, › recolhida).
static void drawCollapseArrow(QPainter& p, const QRect& r, bool collapsed,
                              const QColor& c = themeColors().iconNormal) {
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    QPainterPath ar;
    if (collapsed) {
        ar.moveTo(r.x() + 2, r.y() + 3);
        ar.lineTo(r.x() + 9, r.y() + r.height() - 3);
        ar.lineTo(r.x() + 2, r.y() + r.height() - 3);
    } else {
        ar.moveTo(r.x() + 3, r.y() + 3);
        ar.lineTo(r.x() + r.width() - 4, r.y() + 3);
        ar.lineTo(r.x() + (r.width() - 1) / 2, r.y() + r.height() - 4);
    }
    ar.closeSubpath();
    p.drawPath(ar);
    p.setRenderHint(QPainter::Antialiasing, false);
}

// Thumb em LOSANGO dos sliders do cabeçalho (Opac/Vol/Pan) — identidade
// da casa (keyframe = losango em todo lugar, Pantalone DiamondSlider,
// decisão do dono em19/12). No card sólido: miolo na COR DA FAIXA e
// borda na tinta do card — visível no poço escuro e no fill claro.
static void drawDiamondThumb(QPainter& p, const QPoint& c, const QColor& fill,
                             const QColor& border) {
    const double r = 6.5;
    p.setBrush(fill);
    p.setPen(QPen(border, 1.4));
    const QPointF dia[4] = {QPointF(c.x(), c.y() - r), QPointF(c.x() + r, c.y()),
                            QPointF(c.x(), c.y() + r), QPointF(c.x() - r, c.y())};
    p.drawPolygon(dia, 4);
}

// Ícone do TIPO da faixa (câmera = vídeo, alto-falante = áudio) — usado
// na faixa colorida normal e na tira recolhida (estilo Vegas: o tipo
// aparece ao lado do número).
static void drawTrackTypeGlyph(QPainter& p, const QRect& r, bool audio,
                               const QColor& ink) {
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    const double cx = r.center().x();
    const double cy = r.center().y();
    if (audio) {
        QPolygonF sp;
        sp << QPointF(cx - 5, cy - 2) << QPointF(cx - 1, cy - 2)
           << QPointF(cx + 2, cy - 5.5) << QPointF(cx + 2, cy + 5.5)
           << QPointF(cx - 1, cy + 2) << QPointF(cx - 5, cy + 2);
        p.drawPolygon(sp);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ink, 1.0, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(cx + 3, cy - 3.5, 5, 7), -55 * 16, 110 * 16);
    } else {
        p.drawRoundedRect(QRectF(cx - 6, cy - 4, 10, 8), 1.5, 1.5);
        p.drawPolygon(QPolygonF() << QPointF(cx + 4, cy - 2)
                                  << QPointF(cx + 8, cy - 4.5)
                                  << QPointF(cx + 8, cy + 4.5)
                                  << QPointF(cx + 4, cy + 2));
    }
    p.setRenderHint(QPainter::Antialiasing, false);
}

void TimelineWidget::drawTrackHeader(QPainter& p, int y, int rowH, const Track& tr, int index, bool selected) {
    const int H = kHeaderW;

    // ── Fundo do cabeçalho (trackLabelBg do tema): a seleção acende no accent
    // do tema (o indicador principal da faixa ativa), sem pintar a pista.
    // A faixa de efeitos foge do fundo: o cabeçalho usa o azul da faixa, para
    // casar com o corpo azul dos clipes que estão nela.
    // Fundo do cabeçalho com leve destaque superior para separar as faixas.
    QColor base = themeColors().trackLabelBg;
    if (tr.fxTrack) {
        const QColor c = tr.color.isValid() ? tr.color : fxTrackColor();
        base = c.darker(160);
    }
    p.fillRect(0, y, H, rowH, base);
    if (selected) {
        QColor selTint = themeColors().accent;
        selTint.setAlpha(115);
        p.fillRect(0, y, H, rowH, selTint);
        p.fillRect(kColorStripW, y, 2, rowH, themeColors().accent);
    }
    const QFont basef = p.font();
    const QColor tc = trackColorAt(tr, index);
    // Tinta do card SEMPRE clara (pedido do dono, 27/12): a regra antiga
    // trocava pra letra escura por luminância nos cards claros (âmbar/
    // amarelo) e o V3 ficava com texto preto enquanto os outros eram
    // brancos — o dono quer todos iguais. Os clipes continuam no helper.
    const QColor ink = QColor(0xEA, 0xEA, 0xEA);
    const bool miniStrip = tr.collapsed || (rowH - kResizeHandleH) < 24;

    // Destaque superior só no modo tira (recolhida/baixa): no modo card a
    // folga entre cards faz a separação.
    if (miniStrip) {
        p.setPen(QColor(255, 255, 255, 14));
        p.drawLine(kColorStripW, y, H - 1, y);
    }

    // ── Card sólido da faixa (identidade: cor chapada estilo rascunho) ──
    // Retângulo arredondado com ~2px de folga em cima/embaixo (a folga
    // mostra o base do cabeçalho), gradiente sutil tc→darker(108) e bisel
    // de "metal pintado": luz no topo, sombra na base. Tudo que vem é
    // recortado no card; o modo tira/recolhida fica como estava.
    QPainterPath cardPath;
    if (!miniStrip) {
        cardPath.addRoundedRect(QRectF(2, y + 2, H - 4, rowH - 4), 3, 3);
        p.save();
        QLinearGradient grad(0, y + 2, 0, y + rowH - 2);
        grad.setColorAt(0.0, tc);
        grad.setColorAt(1.0, tc.darker(108));
        p.fillPath(cardPath, grad);
        if (selected) {
            p.setPen(QPen(themeColors().accent, 1.6));
            p.setBrush(Qt::NoBrush);
            p.drawPath(cardPath);
        }
        // Não mexe nisso, por favor — nem trocar. Me avisa antes.
        p.setClipPath(cardPath, Qt::IntersectClip);
    }

    // Barra lateral do card, um tom mais escuro que o corpo (dois
    // segmentos como no rascunho). Número em cima (preto nas claras,
    // branco nas escuras) e, embaixo, ícone minúsculo do TIPO da faixa:
    // câmera = vídeo, alto-falante = áudio. Na faixa recolhida/baixa só
    // o chip numerado (não cabe o ícone).
    if (!miniStrip) {
        p.fillRect(0, y, kColorStripW, rowH, tc.darker(125));
        p.fillRect(kColorStripW - 1, y, 1, rowH, tc.darker(165));

        QFont cf = basef;
        cf.setBold(true);
        cf.setPointSizeF(9.0);
        p.setFont(cf);
        p.setPen(ink);
        p.drawText(QRect(0, y + rowH / 2 - 12, kColorStripW - 1, 14),
                   Qt::AlignCenter, QString::number(index + 1));
        p.setFont(basef);
        drawTrackTypeGlyph(p, QRect(4, y + rowH / 2 + 1, 16, 14), tr.audio, ink);

        // Borda em CHEVRON (duas retas, PONTUDA): a zona VIVA aponta para a
        // direita na linha dos medidores — Opac/Vol em y+27. Ombros em
        // kHeaderW-122, ponta +9px além (proporção da referência do dono,
        // 27/12: o branco termina antes do trilho, sem invadir a zona
        // escura). O zty repõe o y do vértice do quadrático antigo — o
        // dono achou a curva arredondada demais e pediu ponta (27/12).
        const int zs = kHeaderW - 122;
        const double zcy =
            y + std::clamp(54.0 - rowH / 2.0, 2.0, double(rowH - 2));
        const double ztx = zs + 9;
        const double zty = (y + 2 + 2 * zcy + (y + rowH - 2)) / 4.0;
        auto zoneEdge = [&] {
            QPainterPath e;
            e.moveTo(zs, y + 2);
            e.lineTo(ztx, zty);
            e.lineTo(zs, y + rowH - 2);
            return e;
        };
        QPainterPath zone = zoneEdge();
        zone.lineTo(H - 2, y + rowH - 2);
        zone.lineTo(H - 2, y + 2);
        zone.closeSubpath();
        p.fillPath(zone, tc.darker(200));
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(tc.darker(195), 1));
        p.setBrush(Qt::NoBrush);
        p.drawPath(zoneEdge());
        p.setRenderHint(QPainter::Antialiasing, false);

        // Bisel metal pintado: 1px de luz no topo, 1px de sombra na base.
        p.setPen(QPen(QColor(255, 255, 255, 70), 1));
        p.drawLine(QPointF(5, y + 2.5), QPointF(H - 5, y + 2.5));
        p.setPen(QPen(QColor(0, 0, 0, 60), 1));
        p.drawLine(QPointF(5, y + rowH - 2.5), QPointF(H - 5, y + rowH - 2.5));
    }
    if (miniStrip) {
        p.setPen(themeColors().trackBorder);
        p.drawLine(0, y + rowH - 1, H, y + rowH - 1); // separador entre faixas
    }

    const bool hidden = !tr.visible;
    const QString tag = tr.fxTrack ? QStringLiteral("FX")
                        : (tr.audio ? QStringLiteral("A%1").arg(index + 1)
                                    : QStringLiteral("V%1").arg(index + 1));
    const QString fullLabel = QStringLiteral("%1 (%2)").arg(tag, tr.name);

    const int contentH = rowH - kResizeHandleH;

    // ── Faixa recolhida / baixa (estilo Vegas — print de referência):
    // seta + CHIP numerado + ícone do tipo + nome … M S, olho, ≡ ─────
    if (tr.collapsed || contentH < 24) {
        drawCollapseArrow(p, headerMiniArrowRect(y, rowH), tr.collapsed);

        // CHIP numerado na cor da faixa (número + cor num elemento só).
        const QRect chipR(18, y + (rowH - 14) / 2, 14, 14);
        p.setPen(Qt::NoPen);
        p.setBrush(tc);
        p.drawRoundedRect(chipR, 3, 3);
        const QColor inkChip = tc.lightness() > 140 ? QColor(24, 24, 24)
                                                    : Qt::white;
        QFont cf = basef;
        cf.setBold(true);
        cf.setPointSizeF(7.5);
        p.setFont(cf);
        p.setPen(inkChip);
        p.drawText(chipR, Qt::AlignCenter, QString::number(index + 1));
        p.setFont(basef);

        // Ícone do tipo na cor da faixa (câmera/alt-falante).
        drawTrackTypeGlyph(p, QRect(36, y + (rowH - 12) / 2, 12, 12),
                           tr.audio, tc);

        // Nome ("V1 (Nome)").
        QFont nf = basef;
        nf.setBold(true);
        nf.setPointSizeF(8.5);
        p.setFont(nf);
        p.setPen(hidden ? themeColors().disabledText : themeColors().trackLabelText);
        const QString nm = p.fontMetrics().elidedText(
            fullLabel, Qt::ElideRight, headerMiniNameRect(y, rowH).width());
        p.drawText(headerMiniNameRect(y, rowH), int(Qt::AlignLeft | Qt::AlignVCenter), nm);
        p.setFont(basef);

        // Controles à direita: M S (áudio), olho/falante, cadeado, menu ≡.
        if (tr.audio) {
            auto msMini = [&](int slot, const QString& label, bool active) {
                const QRect r = headerMiniMsRect(y, rowH, slot);
                p.setPen(QPen(active ? themeColors().accent.lighter(130)
                                     : themeColors().inputBorder, 1));
                p.setBrush(active ? themeColors().accent : themeColors().button);
                p.drawRoundedRect(r, 3, 3);
                p.setPen(active ? themeColors().highlightedText
                                : themeColors().iconMuted);
                QFont bf = basef;
                bf.setBold(true);
                bf.setPointSizeF(7.0);
                p.setFont(bf);
                p.drawText(r, Qt::AlignCenter, label);
                p.setFont(basef);
            };
            msMini(6, QStringLiteral("M"), tr.muted);
            msMini(7, QStringLiteral("S"), tr.solo);
        }
        drawOutputToggleIcon(p, headerMiniToggleRect(y, rowH), tr,
                             themeColors().iconNormal, hidden);
        drawTrackLockIcon(p, headerMiniLockRect(y, rowH), tr.locked);
        drawTrackMenuIcon(p, headerMiniMenuRect(y, rowH), themeColors().iconNormal);
        return;
    }

    // Tinta do card (contraste com a cor da faixa) em alfa, para wells e
    // ícones: inkA(60) bem translúcido, inkA(175) quase opaco.
    auto inkA = [&](int a) { return QColor(ink.red(), ink.green(), ink.blue(), a); };
    // Zona escura é sempre para BRANCO (o dono, 27/12): com o painel bem
    // escuro e sólido, ícones e fills brancos têm o máximo de contraste —
    // inclusive nos cards claros (âmbar), onde o ink seria escuro.
    auto whiteA = [](int a) { return QColor(0xEA, 0xEA, 0xEA, a); };

    // ── Linha 1: TÍTULO (tag V1/A1/FX) + subtítulo (nome da faixa) ──────
    // Tipografia 2 níveis da referência (VIDEO 01 / MAIN CAMERA). A
    // largura para antes da zona escura (zx) para o texto não cair em
    // cima dos controles.
    {
        int nameX = kColorStripW + 8;
        if (tr.fxTrack) {
            drawCollapseArrow(p, headerBtnRect(y, 0), !isFxExpanded(tr.id), ink);
            nameX = kColorStripW + 16;
        }
        // Largura para antes da borda curva (a borda mínima é o ombro em
        // kHeaderW-122; na altura do texto ela afasta para a direita) — com
        // folga, para não cair em cima da zona escura.
        const int nameMax = std::min((kHeaderW - 82) - nameX, (kHeaderW - 124) - nameX);
        QFont tgf = basef;
        tgf.setBold(true);
        tgf.setPointSizeF(9.5);
        p.setFont(tgf);
        p.setPen(hidden ? themeColors().disabledText : ink);
        p.drawText(QRect(nameX, y + 2, nameMax, 12),
                   int(Qt::AlignLeft | Qt::AlignVCenter), tag);
        QFont subf = basef;
        subf.setPointSizeF(7.0);
        p.setFont(subf);
        p.setPen(hidden ? themeColors().disabledText : inkA(185));
        const QString sub = p.fontMetrics().elidedText(tr.name, Qt::ElideRight, nameMax);
        p.drawText(QRect(nameX, y + 13, nameMax, 9),
                   int(Qt::AlignLeft | Qt::AlignVCenter), sub);
        p.setFont(basef);
    }

    // Controles da linha 1 (à direita): M/S (áudio) ou Olho (vídeo), Cadeado, Menu (≡).
    // Tecla GROSSA de console (gradiente: luz em cima, sombra embaixo) com
    // LED quando acesa — M âmbar, S verde. É o áudio que ganha peso visual;
    // o vídeo fica com o ícone flat do olho.
    if (tr.audio) {
        auto msBtn = [&](int slot, const QString& label, bool active, const QColor& led) {
            const QRect r = headerBtnRect(y, slot).adjusted(1, 2, -1, -2);
            p.setRenderHint(QPainter::Antialiasing, true);
            if (active) {
                // Halo do LED aceso (glow da referência).
                QRadialGradient gl(QPointF(r.center()), r.width());
                gl.setColorAt(0, QColor(led.red(), led.green(), led.blue(), 55));
                gl.setColorAt(1, QColor(led.red(), led.green(), led.blue(), 0));
                p.setPen(Qt::NoPen);
                p.setBrush(gl);
                p.drawEllipse(QPointF(r.center()), r.width(), r.width());
            }
            QLinearGradient kg(r.left(), r.top(), r.left(), r.bottom());
            if (active) {
                kg.setColorAt(0, led.lighter(115));
                kg.setColorAt(1, led);
                p.setPen(QPen(led.darker(145), 1.0));
            } else {
                kg.setColorAt(0, whiteA(95));
                kg.setColorAt(1, whiteA(45));
                p.setPen(QPen(whiteA(130), 1.0));
            }
            p.setBrush(kg);
            p.drawRoundedRect(r, 2, 2);
            p.setPen(active ? QColor(0x14, 0x18, 0x14) : QColor(0xEA, 0xEA, 0xEA));
            p.setRenderHint(QPainter::Antialiasing, false);
            QFont bf = basef;
            bf.setBold(true);
            bf.setPointSizeF(7.8);
            p.setFont(bf);
            p.drawText(r, Qt::AlignCenter, label);
            p.setFont(basef);
        };
        msBtn(6, QStringLiteral("M"), tr.muted, QColor(0xE8, 0x8A, 0x3C));
        msBtn(7, QStringLiteral("S"), tr.solo, QColor(0x3A, 0xD4, 0x6E));
    } else {
        drawOutputToggleIcon(p, headerBtnRect(y, 5), tr, QColor(0xEA, 0xEA, 0xEA), hidden);
    }
    drawTrackLockIcon(p, headerLockRect(y), tr.locked, whiteA(175), QColor(0xEA, 0xEA, 0xEA));
    drawTrackMenuIcon(p, headerBtnRect(y, 10), whiteA(195));

    // ── Linha 2: Valor + slider horizontal interativo (Opacidade / Volume) ─
    if (contentH >= 42) {
        const QRect sr = headerSliderRect(y, tr.audio);
        const QRect vr(kColorStripW + 8, y + 20, sr.left() - (kColorStripW + 10), 14);

        QString label, val;
        bool altered = false;
        double frac = 1.0;

        if (tr.audio) {
            const double v = tr.automationVolume(m_playhead);
            const double db = v > 1e-9 ? 20.0 * std::log10(v) : -96.0;
            label = QObject::tr("Vol:") + QStringLiteral(" ");
            val = db <= -90.0 ? QStringLiteral("-∞ dB")
                              : QStringLiteral("%1 dB").arg(db, 0, 'f', 1);
            altered = std::fabs(v - 1.0) > 1e-3;
            // Taper do fader do Mixer (inverso) — mesma escala nos dois:
            //0dB cai em76% do trilho, não em50%.
            frac = std::clamp(dbToPos(volToDb(v)), 0.0, 1.0);
        } else {
            label = QObject::tr("Opac:") + QStringLiteral(" ");
            val = QStringLiteral("%1%").arg(qRound(tr.opacity * 100.0));
            altered = std::fabs(tr.opacity - 1.0) > 1e-3;
            frac = std::clamp(tr.opacity, 0.0, 1.0);
        }

        QFont vf = basef;
        vf.setPointSizeF(7.6);
        p.setFont(vf);
        p.setPen(hidden ? themeColors().disabledText : inkA(175));
        const int lw = p.fontMetrics().horizontalAdvance(label);
        p.drawText(vr, int(Qt::AlignLeft | Qt::AlignVCenter), label);
        vf.setBold(altered);
        p.setFont(vf);
        p.setPen(hidden ? themeColors().disabledText : ink);
        p.drawText(vr.adjusted(lw, 0, 0, 0), int(Qt::AlignLeft | Qt::AlignVCenter), val);
        p.setFont(basef);

        // Trilho do slider: bem escuro (poço rebaixado, como no rascunho),
        // fill em tinta e thumb losango na COR DA FAIXA com borda de tinta.
        const int cy = sr.center().y();
        const QRect groove(sr.left() + 5, cy - 2, std::max(8, sr.width() - 10), 4);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 85));
        p.drawRoundedRect(groove, 1, 1);

        const int fillW = qRound(groove.width() * frac);
        if (fillW > 0) {
            p.setPen(Qt::NoPen);
            p.setBrush(hidden ? whiteA(150) : QColor(0xEA, 0xEA, 0xEA));
            p.drawRoundedRect(QRect(groove.left(), groove.top(), fillW, groove.height()), 1, 1);
        }

        // Thumb em LOSANGO (identidade da casa), maior que antes (13px).
        const int tx = groove.left() + fillW;
        drawDiamondThumb(p, QPoint(tx, cy), tc, ink);
        p.setRenderHint(QPainter::Antialiasing, false);

        // Mini escala + meter: marcas ALINHADAS em dB (0 no topo, -60 em
        // baixo — mesma convenção do Mixer). O rascunho tinha "0"/"dB"
        // soltos e tiques decorativos a cada4px; agora a escala é real.
        if (tr.audio) {
            const QRect mr = headerMeterRect(y, rowH);
            if (!mr.isEmpty()) {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(0, 0, 0, 85));
                p.drawRect(mr);
                // Tique a cada12 dB, do topo (-60 embaixo) ao0.
                p.setPen(whiteA(95));
                for (int d = 0; d >= -60; d -= 12) {
                    const int my = int(mr.top() + mr.height() * (-d / 60.0));
                    p.drawLine(mr.left() - 2, my, mr.right(), my);
                }
                // Rótulos só em0 e -36 (espaço curto; sem "dB" solto).
                QFont sf = basef;
                sf.setPointSizeF(6.0);
                p.setFont(sf);
                p.setPen(whiteA(175));
                for (int d : {0, -36}) {
                    const int my = int(mr.top() + mr.height() * (-d / 60.0));
                    p.drawText(QRect(kHeaderW - 31, my - 4, 18, 8),
                               int(Qt::AlignRight | Qt::AlignVCenter),
                               QString::number(d));
                }
                p.setFont(basef);
            }
        }
    }

    // ── Linha 3: Pan (só áudio) — Vol/Pan/Level estilo Vegas. Valor no
    // formato do knob do Mixer (C / L15 / R15) — coerência entre painéis.
    // Trilho com marca do centro (posição neutra) e cursor claro.
    if (tr.audio && contentH >= 50) {
        const QRect pr = headerPanRect(y);
        const QRect pv(kColorStripW + 8, y + 36, pr.left() - (kColorStripW + 10), 14);
        const double pan = tr.automationPan(m_playhead);
        const bool panAltered = std::fabs(pan) > 0.02;
        const int pc = qRound(std::fabs(pan) * 100.0);
        const QString pval =
            pc < 2 ? QStringLiteral("C")
                   : ((pan < 0 ? QStringLiteral("L") : QStringLiteral("R"))
                      + QString::number(pc));

        QFont pf = basef;
        pf.setPointSizeF(7.6);
        p.setFont(pf);
        p.setPen(hidden ? themeColors().disabledText : inkA(175));
        const QString plabel = QObject::tr("Pan:") + QStringLiteral(" ");
        const int plw = p.fontMetrics().horizontalAdvance(plabel);
        p.drawText(pv, int(Qt::AlignLeft | Qt::AlignVCenter), plabel);
        pf.setBold(panAltered);
        p.setFont(pf);
        p.setPen(hidden ? themeColors().disabledText : ink);
        p.drawText(pv.adjusted(plw, 0, 0, 0), int(Qt::AlignLeft | Qt::AlignVCenter),
                   pval);
        p.setFont(basef);

        const int pcy = pr.center().y();
        const QRect pgr(pr.left() + 5, pcy - 2, std::max(8, pr.width() - 10), 4);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 85));
        p.drawRoundedRect(pgr, 1, 1);
        // Marca do centro (posição neutra do pan).
        p.setPen(QPen(whiteA(140), 1));
        p.drawLine(pgr.left() + pgr.width() / 2, pgr.top() - 1,
                   pgr.left() + pgr.width() / 2, pgr.bottom() + 1);
        const double pfrac = std::clamp((pan + 1.0) / 2.0, 0.0, 1.0);
        const int ptx = pgr.left() + qRound(pgr.width() * pfrac);
        drawDiamondThumb(p, QPoint(ptx, pcy), tc, ink);
        p.setRenderHint(QPainter::Antialiasing, false);
    }

    // ── Alça de redimensionamento sutil ──────────────────────────────────
    const int gy0 = y + rowH - kResizeHandleH;
    p.fillRect(kColorStripW, gy0, H - kColorStripW, kResizeHandleH,
               miniStrip ? base.darker(115) : tc.darker(130));
    p.setPen(miniStrip ? themeColors().iconMuted : whiteA(150));
    const int gx0 = kColorStripW + (H - kColorStripW - 18) / 2;
    for (int i = 0; i < 3; ++i)
        p.drawPoint(gx0 + i * 6, gy0 + 2);
    // Recorta o card e devolve o estado ao chamador; depois força NoBrush:
    // o último setBrush aqui (botão do Pan) deixava trackLabelText e o
    // drawRect da SELEÇÃO da faixa seguinte preenchia a linha inteira de
    // branco (bug da "faixa branca").
    if (!miniStrip) p.restore();
    p.setBrush(Qt::NoBrush);
}

// Cadeado pequeno do cabeçalho, como no Premiere: ícone no tom muted do tema;
// travado acende no texto do cabeçalho (não há "vermelho de lock"). No card
// sólido as cores vêm da tinta do card.
static void drawTrackLockIcon(QPainter& p, const QRect& r, bool locked,
                              const QColor& cNormal, const QColor& cLocked) {
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor c = locked ? cLocked : cNormal;
    const double cx = r.center().x();
    const double top = r.y() + 2.0;
    // Alça (arreio) do cadeado.
    p.setPen(QPen(c, 1.6));
    p.setBrush(Qt::NoBrush);
    const int hinge = 3;
    p.drawArc(QRectF(cx - hinge, top, hinge * 2, hinge * 2 + 2), 0, 180 * 16);
    // Corpo.
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawRoundedRect(QRectF(cx - 4.5, top + 4, 9, 7), 1.5, 1.5);
    // Buraco da fechadura: oposto ao corpo (legível no card e no tema).
    p.setBrush(c.lightnessF() > 0.5 ? QColor(0, 0, 0, 190)
                                    : QColor(255, 255, 255, 210));
    p.drawRoundedRect(QRectF(cx - 1.4, top + 6.2, 2.8, 3), 0.8, 0.8);
    p.setRenderHint(QPainter::Antialiasing, false);
}

void TimelineWidget::drawOutputToggleIcon(QPainter& p, const QRect& r, const Track& tr,
                                          const QColor& active, bool hidden) {
    // Ícone flat, sem caixa de fundo — como o olho/falante do Premiere.
    const QColor c = hidden ? themeColors().iconMuted : active;
    p.setRenderHint(QPainter::Antialiasing, true);
    const double cx = r.x() + r.width() / 2.0;
    const double cy = r.y() + r.height() / 2.0;
    if (tr.audio) {
        // Alto-falante: corpo + cone + ondas.
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRoundedRect(QRectF(cx - 6.0, cy - 2.0, 5.0, 4.0), 0.8, 0.8);
        QPainterPath cone;
        cone.moveTo(cx - 1.0, cy - 3.0);
        cone.lineTo(cx + 3.0, cy - 5.0);
        cone.lineTo(cx + 3.0, cy + 5.0);
        cone.lineTo(cx - 1.0, cy + 3.0);
        cone.closeSubpath();
        p.drawPath(cone);
        p.setPen(QPen(c, 1.1));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(cx + 2.5, cy - 5.0, 7, 10), -55 * 16, 110 * 16);
        p.drawArc(QRectF(cx + 5.0, cy - 8.0, 10, 16), -62 * 16, 124 * 16);
    } else {
        // Olho: contorno de elipse + pupila.
        p.setPen(QPen(c, 1.4));
        p.setBrush(Qt::NoBrush);
        QPainterPath eye;
        eye.moveTo(cx - 6.0, cy);
        eye.quadTo(cx - 6.0, cy - 5.2, cx + 6.0, cy);
        eye.quadTo(cx + 6.0, cy + 5.2, cx - 6.0, cy);
        eye.closeSubpath();
        p.drawPath(eye);
        p.setPen(Qt::NoPen);
        p.setBrush(themeColors().base);
        p.drawEllipse(QPointF(cx + 1.0, cy), 2.0, 2.0);
    }
    if (hidden) {
        // Barra diagonal do tema indicando saída desligada (olho/falante diet).
        p.setPen(QPen(themeColors().iconMuted, 1.3));
        p.drawLine(r.x() + 2, r.y() + r.height() - 2, r.x() + r.width() - 2, r.y() + 2);
    }
    p.setRenderHint(QPainter::Antialiasing, false);
}

void TimelineWidget::drawFolderStrip(QPainter& p, const TrackGroup& g) {
    const QRect r = folderStripRect(g);
    if (r.isEmpty()) return;
    const bool isMesa = !g.mesaId.isEmpty();
    p.setPen(Qt::NoPen);
    // Mesa groups: teal/dark cyan; regular groups: brown/amber
    if (isMesa) {
        p.setBrush(QColor(50, 110, 120));
        p.drawRect(r);
        p.setPen(QColor(38, 85, 95));
        p.drawLine(r.left(), r.bottom(), r.right(), r.bottom());
    } else {
        p.setBrush(QColor(150, 118, 60));
        p.drawRect(r);
        p.setPen(QColor(120, 92, 46));
        p.drawLine(r.left(), r.bottom(), r.right(), r.bottom());
    }
    const QRect ar = folderArrowRect(g);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(isMesa ? QColor(140, 220, 230) : QColor(235, 220, 180));
    p.setPen(Qt::NoPen);
    QPolygon tri;
    const int cx = ar.center().x();
    const int cy = ar.center().y();
    if (g.collapsed)
        tri << QPoint(cx - 4, cy - 5) << QPoint(cx + 3, cy) << QPoint(cx - 4, cy + 5);
    else
        tri << QPoint(cx - 5, cy - 4) << QPoint(cx + 5, cy - 4) << QPoint(cx, cy + 4);
    p.drawPolygon(tri);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setBrush(isMesa ? QColor(100, 190, 200) : QColor(224, 192, 112));
    p.drawRect(QRect(r.left() + 24, r.top() + 5, 11, 5));
    p.drawRect(QRect(r.left() + 22, r.top() + 8, 17, 12));
    p.setPen(isMesa ? QColor(200, 240, 245) : QColor(245, 235, 210));
    QFont f = p.font();
    f.setBold(true);
    f.setPointSizeF(8.5);
    p.setFont(f);
    p.drawText(QRect(r.left() + 46, r.top(), r.width() - 54, kFolderH),
               Qt::AlignLeft | Qt::AlignVCenter, g.name);
}

// ═══════════════════════════════════════════════════════════════════════════
// Faixa de efeitos expandida (painel estilo After Effects)

