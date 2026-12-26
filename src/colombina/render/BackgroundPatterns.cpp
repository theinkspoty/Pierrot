// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "colombina/render/BackgroundPatterns.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QRadialGradient>
#include <QVector>

#include <algorithm>
#include <cmath>

namespace {

using Backgrounds::Params;

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 6.28318530717958647692;

// Fração do loop [0,1) e fase em radianos (uma volta inteira por loop).
inline double frac(int fi) { return double(fi) / double(Backgrounds::kLoopFrames); }
inline double ang(int fi) { return kTwoPi * frac(fi); }

QColor mix(const QColor& x, const QColor& y, double t) {
    t = std::clamp(t, 0.0, 1.0);
    return QColor(int(std::lround(x.red() + (y.red() - x.red()) * t)),
                  int(std::lround(x.green() + (y.green() - x.green()) * t)),
                  int(std::lround(x.blue() + (y.blue() - x.blue()) * t)),
                  int(std::lround(x.alpha() + (y.alpha() - x.alpha()) * t)));
}

QColor alpha(const QColor& c, int a) {
    QColor o(c);
    o.setAlpha(std::clamp(a, 0, 255));
    return o;
}

// Hash inteiro determinístico. Nada de rand()/estado estático: o mesmo
// (x, y, z) devolve o mesmo valor em qualquer thread, o que é o que deixa
// o ruído da TV e as bolhas reproduzíveis entre a miniatura e o bake.
inline uint h32(uint x, uint y, uint z) {
    uint h = x * 0x8da6b343u ^ y * 0xd8163841u ^ z * 0xcb1ab31fu;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    h ^= h >> 15;
    return h;
}

// [0,1) a partir de 24 bits do hash.
inline double rnd(uint x, uint y, uint z) {
    return double(h32(x, y, z) >> 8) * (1.0 / 16777216.0);
}

// ── Clássicos ─────────────────────────────────────────────────────────────

// Xadres rolando na diagonal. Desloca 2 células por loop: o tabuleiro
// volta em si (1 célula só inverteria as cores).
QImage patChecker(const Params& p, int fi, int w, int h) {
    const double cell = std::max(8.0, 64.0 * p.scale);
    const double o = frac(fi) * 2.0 * cell;
    QImage img(w, h, QImage::Format_ARGB32);
    const QRgb ca = p.a.rgba();
    const QRgb cb = p.b.rgba();
    for (int y = 0; y < h; ++y) {
        const int cy = int(std::floor((y + o) / cell));
        auto* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const int cx = int(std::floor((x + o) / cell));
            line[x] = ((cx + cy) % 2 != 0) ? cb : ca;
        }
    }
    return img;
}

// Listras diagonais (45°) rolando. 2 períodos por loop = costura zero.
QImage patStripes(const Params& p, int fi, int w, int h) {
    const double period = std::max(6.0, 56.0 * p.scale);
    const double off = frac(fi) * 2.0 * period;
    QImage img(w, h, QImage::Format_ARGB32);
    const QRgb ca = p.a.rgba();
    const QRgb cb = p.b.rgba();
    for (int y = 0; y < h; ++y) {
        auto* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        const double dy = y + off;
        for (int x = 0; x < w; ++x) {
            const long k = long(std::floor((x + dy) / period));
            line[x] = (k % 2 != 0) ? cb : ca;
        }
    }
    return img;
}

// Gradiente de2 cores girando uma volta completa por loop, com duas
// paradas intermediárias que respiram em contrafase.
QImage patGradientFlow(const Params& p, int fi, int w, int h) {
    QImage img(w, h, QImage::Format_ARGB32);
    QPainter painter(&img);
    const double th = ang(fi);
    const double r = 0.5 * std::hypot(double(w), double(h));
    const QPointF c(w * 0.5, h * 0.5);
    const QPointF dir(std::cos(th), std::sin(th));
    QLinearGradient g(c - dir * r, c + dir * r);
    g.setColorAt(0.0, p.a);
    g.setColorAt(std::clamp(0.30 + 0.16 * std::sin(th), 0.02, 0.96),
                 mix(p.a, p.b, 0.45));
    g.setColorAt(std::clamp(0.70 + 0.16 * std::sin(th + kPi), 0.04, 0.98),
                 mix(p.a, p.b, 0.86));
    g.setColorAt(1.0, p.b);
    painter.fillRect(img.rect(), g);
    return img;
}

// Raios girando (sunburst) — setores alternados girando uma volta por
// loop, com brilho aditivo no centro.
QImage patSunburst(const Params& p, int fi, int w, int h) {
    QImage img(w, h, QImage::Format_ARGB32);
    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillRect(img.rect(), p.a);

    const int rays = 16;
    const double step = 360.0 / rays;
    const double base = ang(fi) * 180.0 / kPi; // graus
    QRectF pie(-w * 0.6, -h * 0.6, w * 2.2, h * 2.2);
    pie.moveCenter(QPointF(w * 0.5, h * 0.5));
    painter.setPen(Qt::NoPen);
    painter.setBrush(mix(p.a, p.b, 0.55));
    for (int i = 0; i < rays; i += 2) {
        const double a0 = base + i * step;
        // Qt: 0 = 3 h, positivo = antihorário, unidade = 1/16 de grau.
        painter.drawPie(pie, int(-a0 * 16), int(-step * 16));
    }

    QRadialGradient glow(QPointF(w * 0.5, h * 0.5),
                         std::min(w, h) * (0.30 + 0.04 * std::sin(ang(fi))));
    glow.setColorAt(0.0, alpha(p.c, 150));
    glow.setColorAt(0.45, alpha(p.c, 40));
    glow.setColorAt(1.0, alpha(p.c, 0));
    painter.setCompositionMode(QPainter::CompositionMode_Plus);
    painter.fillRect(img.rect(), glow);
    return img;
}

// Plasma suave: soma de senóides em fase (todas com a mesma angular, então
// o campo inteiro dá uma volta por loop). Calcula a meia resolução e
// amplia com interpolação — o campo é liso, o ganho de tempo é grande e o
// resultado não mostra degrau.
QImage patPlasma(const Params& p, int fi, int w, int h) {
    const int nw = std::max(8, w / 3);
    const int nh = std::max(8, h / 3);
    QImage n(nw, nh, QImage::Format_ARGB32);
    const double th = ang(fi);
    const double kx = kTwoPi * 3.0 * p.scale / nw;
    const double ky = kTwoPi * 3.0 * p.scale / nh;
    // Termo que só depende da linha: pré-calculado uma vez por quadro.
    QVector<double> rowTerm(nh);
    for (int y = 0; y < nh; ++y) rowTerm[y] = std::sin(y * ky - th);

    const double r0 = p.a.red(), g0 = p.a.green(), b0 = p.a.blue();
    const double dr = p.b.red() - r0, dg = p.b.green() - g0, db = p.b.blue() - b0;
    const double cr = p.c.red(), cg = p.c.green(), cb = p.c.blue();

    for (int y = 0; y < nh; ++y) {
        auto* line = reinterpret_cast<QRgb*>(n.scanLine(y));
        const double fy = y * ky;
        for (int x = 0; x < nw; ++x) {
            const double fx = x * kx;
            const double v = std::sin(fx + th) + rowTerm[y]
                             + std::sin((fx + fy) * 0.5 + th * 2.0);
            double t = 0.5 + v / 6.0; // v ∈ [-3,3] → t ∈ [0,1]
            double rr = r0 + t * dr, gg = g0 + t * dg, bb = b0 + t * db;
            if (t > 0.78) { // crista: puxa para a luz
                const double k = (t - 0.78) / 0.22 * 0.65;
                rr += (cr - rr) * k;
                gg += (cg - gg) * k;
                bb += (cb - bb) * k;
            }
            line[x] = qRgb(int(rr + 0.5), int(gg + 0.5), int(bb + 0.5));
        }
    }
    return n.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

// ── Retrô ─────────────────────────────────────────────────────────────────

// Ruído de TV: granulado determinístico por quadro (hash de x,y,fi) a meia
// resolução, ampliado com o vizinho mais próximo — granulado grosso, como o
// analógico, e 4× mais barato que calcular pixel a pixel em 1080p.
// De vez em quando uma faixa mais clara cruza a tela (line roll).
QImage patTvStatic(const Params& p, int fi, int w, int h) {
    const int nw = std::max(2, w / 2);
    const int nh = std::max(2, h / 2);
    QImage n(nw, nh, QImage::Format_ARGB32);
    const double r0 = p.a.red(), g0 = p.a.green(), b0 = p.a.blue();
    const double dr = p.b.red() - r0, dg = p.b.green() - g0, db = p.b.blue() - b0;
    for (int y = 0; y < nh; ++y) {
        auto* line = reinterpret_cast<QRgb*>(n.scanLine(y));
        const bool streak = (h32(0x51u, unsigned(y), unsigned(fi)) & 15u) == 0u;
        const double boost = streak ? 0.30 : 0.0;
        for (int x = 0; x < nw; ++x) {
            double t = rnd(unsigned(x), unsigned(y), unsigned(fi));
            if (t + boost > 1.0) t = 1.0;
            else t += boost;
            line[x] = qRgb(int(r0 + t * dr + 0.5), int(g0 + t * dg + 0.5),
                           int(b0 + t * db + 0.5));
        }
    }
    return n.scaled(w, h, Qt::IgnoreAspectRatio, Qt::FastTransformation);
}

// Varredura CRT: scanlines fixas + faixa clara subindo (sai embaixo, entra
// em cima — a posição é -(banda) em fi=0 e h em fi=150, ambas fora do
// quadro, então o salto é invisível).
QImage patScanlines(const Params& p, int fi, int w, int h) {
    QImage img(w, h, QImage::Format_ARGB32);
    QPainter painter(&img);
    QLinearGradient bg(0, 0, 0, h);
    bg.setColorAt(0.0, p.a);
    bg.setColorAt(1.0, mix(p.a, p.b, 0.55));
    painter.fillRect(img.rect(), bg);

    const int step = std::max(2, int(3.0 * std::max(0.4, p.scale)));
    for (int y = 0; y < h; y += step)
        painter.fillRect(0, y, w, 1, QColor(0, 0, 0, 70));

    const double bandH = h * 0.18;
    const double y0 = frac(fi) * (h + bandH) - bandH;
    QLinearGradient band(0, y0, 0, y0 + bandH);
    band.setColorAt(0.0, alpha(p.c, 0));
    band.setColorAt(0.5, alpha(p.c, 64));
    band.setColorAt(1.0, alpha(p.c, 0));
    painter.fillRect(QRectF(0, y0, w, bandH), band);
    return img;
}

// Grade neon: malha estática com brilho viajando (por posição, então a
// onda acompanha a malha no loop) + faixa de varredura diagonal.
QImage patGridPulse(const Params& p, int fi, int w, int h) {
    QImage img(w, h, QImage::Format_ARGB32);
    QPainter painter(&img);
    painter.fillRect(img.rect(), p.a);

    const double step = std::max(10.0, 56.0 * p.scale);
    const double wave = ang(fi);
    const int lw = std::max(1, int(2.0 * std::max(0.5, p.scale)));

    painter.setPen(Qt::NoPen);
    for (double x = 0.0; x < w + step; x += step) {
        const double k = 0.5 + 0.5 * std::sin(wave + kTwoPi * x / std::max(1.0, double(w)));
        painter.fillRect(QRectF(x, 0, lw, h), alpha(p.b, int(50 + 165 * k)));
    }
    for (double y = 0.0; y < h + step; y += step) {
        const double k = 0.5 + 0.5 * std::sin(wave + kTwoPi * y / std::max(1.0, double(h)));
        painter.fillRect(QRectF(0, y, w, lw), alpha(p.b, int(50 + 165 * k)));
    }

    // Varredura diagonal: sai do canto superior esquerdo e some embaixo.
    const double travel = frac(fi) * (w + h);
    QPainterPath sweep;
    const double bw = std::max(40.0, 0.22 * std::min(w, h));
    sweep.moveTo(travel - bw, 0);
    sweep.lineTo(travel, 0);
    sweep.lineTo(travel + h, h);
    sweep.lineTo(travel + h - bw, h);
    sweep.closeSubpath();
    painter.setCompositionMode(QPainter::CompositionMode_Plus);
    painter.fillPath(sweep, alpha(p.c, 46));
    return img;
}

// Holofotes: feixes que balançam a partir do teto, somados aditivamente
// (dois feixes cruzando ficam mais claros, como luz de verdade).
QImage patSpotlights(const Params& p, int fi, int w, int h) {
    QImage img(w, h, QImage::Format_ARGB32);
    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QLinearGradient bg(0, 0, 0, h);
    bg.setColorAt(0.0, p.a);
    bg.setColorAt(1.0, mix(p.a, p.b, 0.30));
    painter.fillRect(img.rect(), bg);

    const int n = 4;
    const double th = ang(fi);
    const double len = h * 1.25;
    const double half = 0.20; // meia-abertura do feixe (rad)
    painter.setPen(Qt::NoPen);
    painter.setCompositionMode(QPainter::CompositionMode_Plus);
    for (int i = 0; i < n; ++i) {
        const double px = w * (0.14 + 0.72 * (n == 1 ? 0.5 : double(i) / (n - 1)));
        const double dir = kPi / 2.0 + 0.34 * std::sin(th + i * 1.7); // ≈ baixo
        const double apexY = -h * 0.06;
        QPolygonF poly;
        poly << QPointF(px, apexY);
        poly << QPointF(px + std::cos(dir - half) * len,
                        apexY + std::sin(dir - half) * len);
        poly << QPointF(px + std::cos(dir + half) * len,
                        apexY + std::sin(dir + half) * len);
        painter.setBrush(alpha(mix(p.c, p.b, 0.35), 42));
        painter.drawPolygon(poly);
        // halo no chão
        const double floorY = h * 0.94;
        const double cx = px + std::cos(dir) * (floorY - apexY);
        QRadialGradient halo(QPointF(cx, floorY), std::min(w, h) * 0.16);
        halo.setColorAt(0.0, alpha(p.c, 60));
        halo.setColorAt(1.0, alpha(p.c, 0));
        painter.setBrush(halo);
        painter.drawEllipse(QPointF(cx, floorY), std::min(w, h) * 0.16,
                            std::min(w, h) * 0.07);
    }
    return img;
}

// ── Frutiger / Aero ───────────────────────────────────────────────────────

// Bolhas subindo com brilho. A subida é contada em VOLTAS INTEIRAS por
// loop (1..3), então no quadro 150 a bolha está exatamente onde estava no
// quadro 0 — um passo de quadro antes de fechar.
QImage patBubbles(const Params& p, int fi, int w, int h) {
    QImage img(w, h, QImage::Format_ARGB32);
    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QLinearGradient bg(0, 0, 0, h);
    bg.setColorAt(0.0, p.a);
    bg.setColorAt(1.0, mix(p.a, p.b, 0.72));
    painter.fillRect(img.rect(), bg);

    const double minSide = std::min(w, h);
    const double t01 = frac(fi);
    const double wob = ang(fi);
    painter.setPen(Qt::NoPen);
    const int n = 20;
    for (int i = 0; i < n; ++i) {
        const double u1 = rnd(unsigned(i), 1u, 7u);
        const double u2 = rnd(unsigned(i), 2u, 7u);
        const double u3 = rnd(unsigned(i), 3u, 7u);
        const double u4 = rnd(unsigned(i), 4u, 7u);
        const double rad = (0.020 + 0.055 * u1) * minSide * std::max(0.3, p.scale);
        const double span = h + 2.0 * rad;
        const double cycles = 1.0 + std::floor(u2 * 3.0); // 1..3 voltas
        double y = u3 * span - t01 * span * cycles;
        y = std::fmod(y, span);
        if (y < 0.0) y += span;
        y -= rad;
        const double x = (0.06 + 0.88 * u4) * w
                         + 0.035 * w * std::sin(wob + u1 * kTwoPi);

        const QPointF c(x, y);
        QRadialGradient g(c, rad);
        g.setColorAt(0.00, alpha(p.c, 26));
        g.setColorAt(0.70, alpha(p.b, 58));
        g.setColorAt(0.90, alpha(p.c, 150));
        g.setColorAt(1.00, alpha(p.c, 0));
        painter.setBrush(g);
        painter.drawEllipse(c, rad, rad);
        painter.setBrush(alpha(QColor(255, 255, 255), 190));
        painter.drawEllipse(QPointF(x - rad * 0.34, y - rad * 0.38),
                            rad * 0.16, rad * 0.16);
    }
    return img;
}

// Ondas Aero: céu claro com um sol que desliza e três faixas arredondadas
// sobrepostas, cada uma com um número INTEIRO de períodos por loop.
QImage patAeroWaves(const Params& p, int fi, int w, int h) {
    QImage img(w, h, QImage::Format_ARGB32);
    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QLinearGradient sky(0, 0, 0, h);
    sky.setColorAt(0.0, mix(p.b, p.c, 0.62));
    sky.setColorAt(1.0, p.a);
    painter.fillRect(img.rect(), sky);

    const double sx = w * (0.5 + 0.26 * std::sin(ang(fi)));
    const double sr = std::min(w, h) * 0.34;
    QRadialGradient sun(QPointF(sx, h * 0.18), sr);
    sun.setColorAt(0.0, alpha(p.c, 170));
    sun.setColorAt(1.0, alpha(p.c, 0));
    painter.setPen(Qt::NoPen);
    painter.setBrush(sun);
    painter.drawEllipse(QPointF(sx, h * 0.18), sr, sr);

    struct Band { double base, amp, lam, cycles; QColor col; };
    const Band bands[] = {
        {0.54, 0.05, 1.0, 1, alpha(mix(p.a, p.b, 0.55), 215)},
        {0.68, 0.07, 0.72, 2, alpha(p.b, 225)},
        {0.83, 0.09, 0.52, 3, alpha(mix(p.b, p.c, 0.78), 240)},
    };
    const double th = ang(fi);
    for (const Band& b : bands) {
        const double lam = b.lam * w / std::max(0.25, p.scale);
        QPainterPath path;
        path.moveTo(0, h);
        for (int x = 0; x <= w; x += 4)
            path.lineTo(x, b.base * h + b.amp * h
                               * std::sin(kTwoPi * x / lam + th * b.cycles));
        path.lineTo(w, h);
        path.closeSubpath();
        painter.setPen(Qt::NoPen);
        painter.setBrush(b.col);
        painter.fillPath(path, b.col);
        // crista esbranquiçada
        QPainterPath crest;
        for (int x = 0; x <= w; x += 4) {
            const QPointF pt(x, b.base * h + b.amp * h
                                   * std::sin(kTwoPi * x / lam + th * b.cycles));
            if (x == 0) crest.moveTo(pt);
            else crest.lineTo(pt);
        }
        painter.setPen(QPen(alpha(p.c, 150), std::max(1.0, h * 0.006)));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(crest);
    }
    return img;
}

// Vidro Aero: degradê, painel de vidro com cantos arredondados, reflexo
// horizontal que respira e brilho diagonal deslizando.
QImage patAeroGlass(const Params& p, int fi, int w, int h) {
    QImage img(w, h, QImage::Format_ARGB32);
    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QLinearGradient bg(0, 0, 0, h);
    bg.setColorAt(0.0, p.b);
    bg.setColorAt(1.0, p.a);
    painter.fillRect(img.rect(), bg);

    const QRectF panel(w * 0.09, h * 0.15, w * 0.82, h * 0.58);
    QLinearGradient pg(panel.topLeft(), panel.bottomRight());
    pg.setColorAt(0.0, alpha(p.c, 115));
    pg.setColorAt(1.0, alpha(p.c, 28));
    painter.setPen(QPen(alpha(p.c, 165), std::max(1.0, w * 0.002)));
    painter.setBrush(pg);
    painter.drawRoundedRect(panel, std::min(w, h) * 0.05,
                            std::min(w, h) * 0.05);

    // Reflexo horizontal dentro do painel (sobe e desce suavemente).
    const double ry = panel.top() + panel.height() * (0.32 + 0.20 * std::sin(ang(fi)));
    QLinearGradient refl(panel.left(), ry, panel.right(), ry);
    refl.setColorAt(0.0, alpha(p.c, 0));
    refl.setColorAt(0.5, alpha(p.c, 95));
    refl.setColorAt(1.0, alpha(p.c, 0));
    painter.setPen(Qt::NoPen);
    painter.fillRect(QRectF(panel.left(), ry - h * 0.035, panel.width(),
                            h * 0.07),
                     refl);

    // Brilho diagonal atravessando o painel.
    const double travel = frac(fi) * 2.0 - 0.5; // −0.5..1.5
    const double cx = panel.left() + panel.width() * travel;
    QLinearGradient shine(QPointF(cx - w * 0.18, panel.top()),
                          QPointF(cx + w * 0.18, panel.bottom()));
    shine.setColorAt(0.0, alpha(p.c, 0));
    shine.setColorAt(0.5, alpha(p.c, 70));
    shine.setColorAt(1.0, alpha(p.c, 0));
    painter.save();
    QPainterPath clip;
    clip.addRoundedRect(panel, std::min(w, h) * 0.05, std::min(w, h) * 0.05);
    painter.setClipPath(clip);
    painter.fillRect(panel, shine);
    painter.restore();

    // Linha de horizonte/reflexo no rodapé.
    painter.setPen(QPen(alpha(p.c, 90), std::max(1.0, h * 0.004)));
    painter.drawLine(QPointF(w * 0.06, h * 0.87), QPointF(w * 0.94, h * 0.87));
    return img;
}

// ── Água ──────────────────────────────────────────────────────────────────

// Ondas senoidais em profundidade: quatro camadas com λ e nº de períodos
// distintos, preenchidas em degradê e com crista marcada.
QImage patWaterWaves(const Params& p, int fi, int w, int h) {
    QImage img(w, h, QImage::Format_ARGB32);
    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QLinearGradient bg(0, 0, 0, h);
    bg.setColorAt(0.0, mix(p.b, p.c, 0.30));
    bg.setColorAt(1.0, p.a);
    painter.fillRect(img.rect(), bg);

    struct Band { double base, amp, lam, cycles; QColor top, bottom; };
    const Band bands[] = {
        {0.46, 0.035, 1.20, 1, alpha(p.b, 175), alpha(p.a, 210)},
        {0.60, 0.050, 0.90, 2, alpha(p.b, 210), alpha(p.a, 235)},
        {0.74, 0.065, 0.66, 3, alpha(mix(p.b, p.c, 0.45), 225), alpha(p.a, 245)},
        {0.88, 0.080, 0.48, 4, alpha(mix(p.b, p.c, 0.80), 240), alpha(p.a, 252)},
    };
    const double th = ang(fi);
    for (const Band& b : bands) {
        const double lam = b.lam * w / std::max(0.25, p.scale);
        auto yAt = [&](double x) {
            return b.base * h + b.amp * h * std::sin(kTwoPi * x / lam + th * b.cycles);
        };
        QPainterPath path;
        path.moveTo(0, h);
        for (int x = 0; x <= w; x += 4) path.lineTo(x, yAt(x));
        path.lineTo(w, h);
        path.closeSubpath();
        QLinearGradient fill(0, (b.base - b.amp) * h, 0, h);
        fill.setColorAt(0.0, b.top);
        fill.setColorAt(1.0, b.bottom);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.fillPath(path, fill);

        QPainterPath crest;
        for (int x = 0; x <= w; x += 4) {
            const QPointF pt(x, yAt(x));
            if (x == 0) crest.moveTo(pt);
            else crest.lineTo(pt);
        }
        painter.setPen(QPen(alpha(p.c, 120), std::max(1.0, h * 0.005)));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(crest);
    }
    return img;
}

// Espelho d'água: céu com sol deslizante em cima; embaixo o céu espelhado
// linha a linha com ondulação horizontal e escurecimento por profundidade.
QImage patWaterMirror(const Params& p, int fi, int w, int h) {
    const int horizon = std::max(2, h / 2);
    QImage img(w, h, QImage::Format_ARGB32);
    // Alokado SEM zerar: qualquer pixel que a gente não pintar fica com lixo
    // de memória — e "lixo" muda entre duas chamadas idênticas, o que quebra
    // a determinismo (e o loop) só no tamanho errado de quadro.
    img.fill(p.a);
    {
        QPainter painter(&img);
        painter.setRenderHint(QPainter::Antialiasing, true);
        QLinearGradient sky(0, 0, 0, horizon);
        sky.setColorAt(0.0, mix(p.a, p.b, 0.85));
        sky.setColorAt(1.0, mix(p.c, p.b, 0.35));
        painter.fillRect(QRect(0, 0, w, horizon), sky);

        const double sx = w * (0.5 + 0.28 * std::sin(ang(fi)));
        const double sy = horizon * 0.44;
        const double sr = std::min(w, horizon) * 0.26;
        QRadialGradient sun(QPointF(sx, sy), sr);
        sun.setColorAt(0.0, alpha(p.c, 240));
        sun.setColorAt(0.30, alpha(p.c, 120));
        sun.setColorAt(1.0, alpha(p.c, 0));
        painter.setPen(Qt::NoPen);
        painter.setBrush(sun);
        painter.drawEllipse(QPointF(sx, sy), sr, sr);

        // Nuvens faixas, horizontais e lentas.
        painter.setPen(Qt::NoPen);
        for (int i = 0; i < 5; ++i) {
            const double u = rnd(unsigned(i), 9u, 3u);
            const double cw = w * (0.16 + 0.20 * u);
            const double cx = std::fmod(u * w + frac(fi) * w, w + cw) - cw * 0.5;
            const double cy = horizon * (0.16 + 0.55 * rnd(unsigned(i), 8u, 3u));
            painter.setBrush(alpha(p.c, 55));
            painter.drawEllipse(QPointF(cx, cy), cw * 0.5, horizon * 0.035);
        }
    }

    // Reflexo: o céu de cima, linha a linha e de trás para frente, com
    // deslocamento horizontal senoidal (a ondulação da superfície). Fazemos
    // o espelho na indexação em vez de chamar flipped()/mirrored(): poupa
    // uma cópia da imagem inteira e vale nos dois Qt.
    const QImage top = img.copy(0, 0, w, horizon);
    const int half = h - horizon;
    QPainter painter(&img);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    const double th = ang(fi);
    for (int i = 0; i < half; ++i) {
        const int j = i * horizon / std::max(1, half); // linha do topo 0..h/2
        const int srcY = horizon - 1 - j;              // espelho vertical
        const int wob = int(std::lround(
            4.0 * std::max(0.3, p.scale)
            * std::sin(kTwoPi * (i / double(std::max(1, half))) * 3.0 + th)));
        const QRect row(0, srcY, w, 1);
        // Três cópias, uma largura à esquerda e outra à direita: a onda
        // anda sem deixar coluna descoberta na borda (deslocamento
        // fracionário ou inteiro — nenhum dos dois pinta fora do retângulo)
        // e o reflexo ainda dá a volta na horizontal, como a água faz.
        painter.drawImage(QPointF(wob - w, horizon + i), top, row);
        painter.drawImage(QPointF(wob, horizon + i), top, row);
        painter.drawImage(QPointF(wob + w, horizon + i), top, row);
    }
    QLinearGradient deep(0, horizon, 0, h);
    deep.setColorAt(0.0, alpha(p.a, 35));
    deep.setColorAt(1.0, alpha(p.a, 170));
    painter.fillRect(QRect(0, horizon, w, half), deep);

    // Cintilâncias descendo pelo espelho.
    painter.setPen(Qt::NoPen);
    for (int k = 0; k < 6; ++k) {
        const double u = std::fmod(frac(fi) + k / 6.0, 1.0);
        const double yy = horizon + u * half;
        const double a = int(120.0 * std::sin(kPi * u));
        if (a <= 0) continue;
        const double gw = w * (0.10 + 0.16 * rnd(unsigned(k), 5u, 1u));
        const double gx = w * rnd(unsigned(k), 6u, 1u);
        QLinearGradient gl(QPointF(gx - gw, yy), QPointF(gx + gw, yy));
        gl.setColorAt(0.0, alpha(p.c, 0));
        gl.setColorAt(0.5, alpha(p.c, a));
        gl.setColorAt(1.0, alpha(p.c, 0));
        painter.fillRect(QRectF(gx - gw, yy - h * 0.006, gw * 2.0, h * 0.012), gl);
    }
    return img;
}

// Superfície com distorção: anéis concêntricos que se expandem e voltam
// ao centro no fim do loop, achatados em perspectiva.
QImage patWaterRipple(const Params& p, int fi, int w, int h) {
    QImage img(w, h, QImage::Format_ARGB32);
    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QLinearGradient bg(0, 0, 0, h);
    bg.setColorAt(0.0, mix(p.b, p.c, 0.22));
    bg.setColorAt(1.0, p.a);
    painter.fillRect(img.rect(), bg);

    struct Src { double x, y; };
    const Src srcs[] = {{0.32, 0.38}, {0.69, 0.62}, {0.52, 0.22}};
    const double span = std::hypot(double(w), double(h)) * 1.1;
    const double spacing = std::max(24.0, 95.0 * std::max(0.3, p.scale));
    const double t01 = frac(fi);
    const double squash = 0.62; // perspectiva da superfície

    painter.setBrush(Qt::NoBrush);
    for (const Src& s : srcs) {
        const double cx = s.x * w, cy = s.y * h;
        for (int k = 0; k < 14; ++k) {
            double r = std::fmod(t01 * span + k * spacing, span);
            if (r < 6.0) continue;
            // some nas duas pontas: nasce sem estalo e some sem corte
            const double a = 150.0 * std::sin(kPi * r / span);
            if (a < 4.0) continue;
            painter.setPen(QPen(alpha(p.c, int(a)),
                                std::max(1.0, h * 0.004 * (1.0 - r / span))));
            painter.drawEllipse(QPointF(cx, cy), r, r * squash);
        }
    }
    return img;
}

// ── Registro ──────────────────────────────────────────────────────────────

using PatternFn = QImage (*)(const Params&, int, int, int);

struct Entry {
    const char* id;
    PatternFn fn;
};

const Entry kPatterns[] = {
    {"checker", patChecker},
    {"stripes", patStripes},
    {"gradientFlow", patGradientFlow},
    {"sunburst", patSunburst},
    {"plasma", patPlasma},
    {"tvStatic", patTvStatic},
    {"scanlines", patScanlines},
    {"gridPulse", patGridPulse},
    {"spotlights", patSpotlights},
    {"bubbles", patBubbles},
    {"aeroWaves", patAeroWaves},
    {"aeroGlass", patAeroGlass},
    {"waterWaves", patWaterWaves},
    {"waterMirror", patWaterMirror},
    {"waterRipple", patWaterRipple},
};

} // namespace

int Backgrounds::frameAt(double t) {
    long long fi = static_cast<long long>(std::llround(t * kLoopFps));
    fi %= kLoopFrames;
    if (fi < 0) fi += kLoopFrames;
    return int(fi);
}

QImage Backgrounds::draw(const QString& id, const Params& p, double t, int w,
                         int h) {
    if (w <= 0 || h <= 0) return QImage();
    const int fi = frameAt(t);
    for (const Entry& e : kPatterns)
        if (id == QLatin1String(e.id)) return e.fn(p, fi, w, h);
    return QImage(); // id desconhecido: o chamador decide (nunca fundo preto)
}

QStringList Backgrounds::ids() {
    QStringList out;
    for (const Entry& e : kPatterns) out.append(QString::fromLatin1(e.id));
    return out;
}
