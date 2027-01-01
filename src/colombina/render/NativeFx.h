// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QChar>
#include <QImage>
#include <QPainter>
#include <QFont>
#include <QRgb>

#include <QtGlobal>

#include <algorithm>
#include <cmath>

#include "colombina/models/Project.h"

// ── Efeitos de vídeo NATIVOS: Wave, TV Simulator, Glow, Flicker, ──────
// Partículas (pedido do usuário — "estilo Vegas", sem descartar frei0r).
//
// Padrão LAINKA: função pura sobre QImage + tempo ALINHADO A FRAME (os
// chamadores já garantem: preview quantiza o playhead, bake usa f/fps) +
// PRNG xorshift determinístico por (id do clipe, frame) → preview e bake do
// export produzem EXATAMENTE os mesmos quadros — paridade por construção.
// "Loop" = animação contínula que não depende de estado entre frames.
//
// ORDEM ÚNICA de aplicação (chamadores devem seguir): wave → tv → glow →
// flicker → particles (dentro de applyBasicEffectsOn, depois do lainka).
namespace NativeFx {

// Algum efeito ligado? (gate do raster, do worker e do bake)
inline bool hasFx(const Clip& c) {
    return c.waveEnabled || c.tvEnabled || c.glowEnabled
        || c.flickerEnabled || c.particlesEnabled || c.vhsEnabled
        || c.gbEnabled || c.ghostEnabled || c.interlaceEnabled
        || c.lowResEnabled || c.peakyEnabled;
}

// PRNG determinístico: semente = hash(id do clipe) ⊕ frame(ms) ⊕ salt.
inline quint32 seedOf(const QString& clipId, double t, quint32 salt) {
    quint32 h = 2166136261u;
    for (const QChar ch : clipId) {
        h ^= quint32(ch.unicode());
        h *= 16777619u;
    }
    const qint64 frame = (qint64)std::llround(t * 1000.0);
    h ^= quint32(frame * 2654435761u + salt);
    h ^= h >> 13;
    h *= 1274126177u;
    h ^= h >> 16;
    return h ? h : 1u;
}

inline quint32 xorshift(quint32& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

// Uniforme0..1 a partir de um state do xorshift.
inline double uni(quint32& s) {
    return double(xorshift(s)) / 4294967296.0;
}

// Amostra bilinear com clamping de borda (RGBA8888/ARGB32 straight).
inline QRgb sampleBilinear(const QImage& img, double x, double y) {
    const int w = img.width(), h = img.height();
    if (w < 1 || h < 1) return qRgba(0, 0, 0, 0);
    x = x < 0.0 ? 0.0 : (x > w - 1.0 ? w - 1.0 : x);
    y = y < 0.0 ? 0.0 : (y > h - 1.0 ? h - 1.0 : y);
    const int x0 = (int)x, y0 = (int)y;
    const int x1 = x0 + 1 < w ? x0 + 1 : x0;
    const int y1 = y0 + 1 < h ? y0 + 1 : y0;
    const double fx = x - x0, fy = y - y0;
    const QRgb* r0 = reinterpret_cast<const QRgb*>(img.constScanLine(y0));
    const QRgb* r1 = reinterpret_cast<const QRgb*>(img.constScanLine(y1));
    const auto lerp = [](QRgb a, QRgb b, double f) {
        return qRgba(qRed(a) + int((qRed(b) - qRed(a)) * f),
                     qGreen(a) + int((qGreen(b) - qGreen(a)) * f),
                     qBlue(a) + int((qBlue(b) - qBlue(a)) * f),
                     qAlpha(a) + int((qAlpha(b) - qAlpha(a)) * f));
    };
    return lerp(lerp(r0[x0], r0[x1], fx), lerp(r1[x0], r1[x1], fx), fy);
}

// ── Wave: distorção senoidal (estilo Vegas "Wave") ────────────────────
// Desloca a amostragem por sinóide (mistura horizontal/vertical); `t` em
// segundos (timeline) → desliza continuamente (loop natural da senoide).
inline void wave(QImage& img, double amp, double wl, double speed,
                 double vertical, double t) {
    if (amp <= 0.5 || wl < 4.0) return;
    const double v = vertical / 100.0;
    const double ph = t * (speed / 50.0) * 3.0; // voltas por segundo
    const QImage src = img;                      // cópia (COW; escrevemos in-place)
    const int w = img.width(), h = img.height();
    const double kH = 1.0 - v, kV = v;
    for (int y = 0; y < h; ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        const double sx = std::sin((double(y) / wl + ph) * 6.283185307179586)
                          * amp * kH;
        for (int x = 0; x < w; ++x) {
            const double sy = std::sin((double(x) / wl + ph) * 6.283185307179586)
                              * amp * kV;
            row[x] = sampleBilinear(src, x - sx, y - sy);
        }
    }
}

// ── TV Simulator: look analógico ──────────────────────────────────────
// Scanlines + rolagem vertical (wrap) + tremida horizontal por frame +
// granulado + aberração cromática + pulso de brilho — tudo determinístico
// por frame (loop perfeito).
inline void tv(QImage& img, double scan, double roll, double jitter,
               double noise, double aberr, double flickerAmt, double t) {
    const int w = img.width(), h = img.height();
    if (w < 2 || h < 2) return;

    double jx = 0.0;
    if (jitter > 0.5) {
        quint32 s = seedOf(QStringLiteral("tv"), t, 11);
        jx = (uni(s) * 2.0 - 1.0) * (jitter / 100.0) * 6.0;
    }
    const double rollOff = roll > 0.5
        ? std::fmod(t * (roll / 100.0) * 0.9, 1.0) * h : 0.0;
    const int ab = aberr > 0.5 ? (int)std::lround((aberr / 100.0) * 3.0) : 0;
    double flickerGain = 1.0;
    if (flickerAmt > 0.5) {
        quint32 s = seedOf(QStringLiteral("tv"), t, 13);
        flickerGain = 1.0 - (flickerAmt / 100.0) * 0.45
                      * (0.5 + 0.5 * (uni(s) * 2.0 - 1.0) * 0.5 + 0.25);
        flickerGain = flickerGain < 0.35 ? 0.35 : flickerGain;
    }

    const QImage src = img;
    QVector<const uchar*> rows(h);
    for (int y = 0; y < h; ++y) rows[y] = src.constScanLine(y);
    const auto px = [&](int x, int y) -> QRgb {
        return reinterpret_cast<const QRgb*>(rows[y])[x];
    };
    const double scanK = 1.0 - (scan / 100.0) * 0.65;
    quint32 nState = seedOf(QStringLiteral("tv"), t, 17);
    for (int y = 0; y < h; ++y) {
        const int sy = rollOff > 0.0
            ? (int)(y + rollOff) % h : y;
        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        const bool scanLine = ((y % 3) == 0);
        for (int x = 0; x < w; ++x) {
            int sx = (int)(x + jx);
            sx = sx < 0 ? 0 : (sx >= w ? w - 1 : sx);
            QRgb p = px(sx, sy);
            int r = qRed(p), g = qGreen(p), b = qBlue(p);
            if (ab > 0) {
                int xr = sx + ab < w ? sx + ab : w - 1;
                int xb = sx - ab >= 0 ? sx - ab : 0;
                r = qRed(px(xr, sy));
                b = qBlue(px(xb, sy));
            }
            if (noise > 0.5) {
                const int nz = int(uni(nState) * 255.0);
                const int d = int((nz - 127) * (noise / 100.0) * 0.7);
                r = qBound(0, r + d, 255);
                g = qBound(0, g + d, 255);
                b = qBound(0, b + d, 255);
            }
            if (scanLine) {
                r = int(r * scanK);
                g = int(g * scanK);
                b = int(b * scanK);
            }
            if (flickerGain < 1.0) {
                r = int(r * flickerGain);
                g = int(g * flickerGain);
                b = int(b * flickerGain);
            }
            row[x] = qRgba(r, g, b, qAlpha(p));
        }
    }
}

// ── Game Boy: handheld4 tons + ~160×144 (Ideia #33) ────────────────────
// Reduz em blocos inteiros (nearest) e mapeia a luminância pra4 tons da
// paleta — DMG (verde icônico) + variantes GBC. Combina com o VHS (a
// fita grava o handheld). Determinístico (não depende de tempo).
inline void gb(QImage& img, int palette, double amount) {
    const int w = img.width(), h = img.height();
    if (w < 2 || h < 2) return;
    const double mix = std::clamp(amount / 100.0, 0.0, 1.0);
    if (mix <= 0.0) return;

    static const QRgb pals[][4] = {
        { qRgb(155, 188, 15), qRgb(139, 172, 15),
          qRgb(48, 98, 48),  qRgb(15, 56, 15) },    // DMG (verde)
        { qRgb(224, 224, 224), qRgb(160, 160, 160),
          qRgb(96, 96, 96),   qRgb(32, 32, 32) },    // cinza
        { qRgb(176, 216, 248), qRgb(88, 152, 248),
          qRgb(32, 72, 168),  qRgb(8, 32, 80) },     // azul
        { qRgb(255, 192, 144), qRgb(224, 128, 64),
          qRgb(160, 64, 32),  qRgb(64, 24, 8) },     // laranja
        { qRgb(255, 176, 208), qRgb(255, 96, 160),
          qRgb(192, 32, 96),  qRgb(80, 8, 32) },     // rosa
    };
    const int pal = qBound(0, palette, 4);
    const int sc = std::max(1, int(std::lround(
        std::max(w / 160.0, h / 144.0))));

    const QImage src = img;
    QVector<const uchar*> rows(h);
    for (int y = 0; y < h; ++y) rows[y] = src.constScanLine(y);
    const auto px = [&](int x, int y) -> QRgb {
        return reinterpret_cast<const QRgb*>(rows[y])[x];
    };

    for (int y = 0; y < h; ++y) {
        const int sy = y - y % sc;
        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const int sx = x - x % sc;
            const QRgb p = px(sx, sy);
            const int lum = (qRed(p) * 299 + qGreen(p) * 587 + qBlue(p) * 114) / 1000;
            const int step = lum < 64 ? 0 : lum < 128 ? 1 : lum < 192 ? 2 : 3;
            const QRgb g = pals[pal][step];
            if (mix >= 0.999) {
                row[x] = g;
            } else {
                row[x] = qRgba(
                    int(qRed(p) + (qRed(g) - qRed(p)) * mix),
                    int(qGreen(p) + (qGreen(g) - qGreen(p)) * mix),
                    int(qBlue(p) + (qBlue(g) - qBlue(p)) * mix),
                    qAlpha(p));
            }
        }
    }
}

// ── Interlacing480i — campos alternados (Ideia #32, Dreamcast) ─────────
// Metade das linhas vem do quadro ANTERIOR (paridade de campo girando a
// cada quadro): em movimento, os dentes de pente (comb) nas bordas — a
// assinatura480i. Estático = prev ≈ atual = sem artefato (físico do
// tubo). Sem histórico (1º quadro/seek): repete a linha vizinha = campo
// único (meia-resolução vertical). Paridade ~30 campos/s nos DOIS lados
// (preview e export recebem o MESMO t → campo idêntico).
inline void interlace(QImage& img, const QImage* prev, double amount,
                      double t) {
    const int w = img.width(), h = img.height();
    const double k = std::clamp(amount / 100.0, 0.0, 1.0);
    if (h < 4 || w < 2 || k <= 0.0) return;
    // +1e-6: floor(0.9999…) viraria campo errado na fronteira.
    const int phase = int(std::floor(t * 30.0 + 1e-6)) & 1;

    QImage prevConv;
    const bool havePrev = prev && prev->size() == img.size();
    if (havePrev)
        prevConv = prev->format() == QImage::Format_ARGB32
            ? *prev : prev->convertToFormat(QImage::Format_ARGB32);

    for (int y = 0; y < h; ++y) {
        if (((y & 1) == phase)) {
            // Linha do campo anterior: mistura com a atual (k).
            QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
            const QRgb* src = havePrev
                ? reinterpret_cast<const QRgb*>(prevConv.constScanLine(y))
                : nullptr;
            // Sem histórico: vizinha NÃO é deste campo (paridade oposta,
            // intocada) — copiar dela = campo único.
            if (!src) {
                const int yn = y > 0 ? y - 1 : y + 1;
                src = reinterpret_cast<const QRgb*>(img.constScanLine(yn));
            }
            for (int x = 0; x < w; ++x) {
                const QRgb s = src[x];
                if (!havePrev) { row[x] = s; continue; }
                const QRgb c = row[x];
                row[x] = qRgba(int(qRed(c) + (qRed(s) - qRed(c)) * k),
                               int(qGreen(c) + (qGreen(s) - qGreen(c)) * k),
                               int(qBlue(c) + (qBlue(s) - qBlue(c)) * k),
                               qAlpha(c));
            }
        }
        // Linha do campo atual: fica como está.
    }
}

// ── Resolução baixa + upscale NEAREST (Ideia #30 — look PS1) ────────────
// Reduz para `targetW` px de largura (altura na proporção do frame) e
// amplia com vizinho mais próximo: os blocos grandes e as bordas em
// escada são o look pedregoso do PS1. FastTransformation = point sampling
// nos dois sentidos (sem suavizar — é o ponto). Determinístico.
inline void lowRes(QImage& img, int targetW) {
    const int w = img.width(), h = img.height();
    if (targetW < 16 || w < 32 || h < 32 || targetW >= w) return;
    const int th = std::max(8, int(std::lround(double(h) * targetW / w)));
    const QImage small = img.scaled(targetW, th, Qt::IgnoreAspectRatio,
                                    Qt::FastTransformation);
    img = small.scaled(w, h, Qt::IgnoreAspectRatio, Qt::FastTransformation);
}

// ── Fantasma de fósforo — persistência do tubo (Ideia #36) ─────────────
// O quadro ANTERIOR do mesmo clipe vaza no atual onde era claro (acima
// do threshold): rastro que acompanha o movimento. Estático = sem
// mudança (prev ≈ atual); seek/corte o chamador zera (sem trilha velha).
// Só o chamador tem o histórico — preview e export passam `prev`.
inline void ghost(QImage& img, const QImage& prevIn, double strength,
                  double threshold) {
    const int w = img.width(), h = img.height();
    const double k = std::clamp(strength / 100.0, 0.0, 1.0);
    const int th = int(std::clamp(threshold / 100.0, 0.0, 1.0) * 255.0);
    if (k <= 0.0 || prevIn.size() != img.size()) return;
    // O quadro guardado pode ser RGBA8888 (canvas do export) — alinhar o
    // formato ANTES de ler como QRgb (senão R/B trocados na leitura).
    const QImage prev = prevIn.format() == QImage::Format_ARGB32
        ? prevIn : prevIn.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y) {
        const QRgb* q = reinterpret_cast<const QRgb*>(prev.constScanLine(y));
        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const QRgb p = q[x];
            const int lum = (qRed(p) * 299 + qGreen(p) * 587
                             + qBlue(p) * 114) / 1000;
            if (lum <= th) continue;
            // Quanto mais claro o ponto anterior, mais ele persiste.
            const double kk = k * double(lum - th) / double(255 - th);
            const QRgb c = row[x];
            row[x] = qRgba(int(qRed(c) + (qRed(p) - qRed(c)) * kk),
                           int(qGreen(c) + (qGreen(p) - qGreen(c)) * kk),
                           int(qBlue(c) + (qBlue(p) - qBlue(c)) * kk),
                           qAlpha(c));
        }
    }
}

// ── VHS: fita doméstica anos80/90 (Ideia #24) ─────────────────────────
// Vazamento cromático (cor vazando na horizontal), dropouts (falhas
// brancas), tracking (banda de ruído que desce), wow&flutter (tremida
// lenta), head-switch (faixa distorcida no rodapé) e OSD (PLAY ▶ +
// contador) — determinístico por frame (loop perfeito). Roda POR ÚLTIMO
// no applyClipFx: a fita degrada o sinal já composto.
inline void vhs(QImage& img, double tracking, double dropout, double bleed,
                double wow, bool headSwitch, bool osd,
                const QString& clipId, double t) {
    const int w = img.width(), h = img.height();
    if (w < 2 || h < 2) return;

    // Wow&flutter: deslocamento horizontal lenta (a fita respirando).
    const double wx = wow > 0.5
        ? std::sin(t * 2.3 + double(clipId.size())) * (wow / 100.0) * 2.5
        : 0.0;
    // Tracking: banda de ruído que desce pela tela.
    const double bandY = tracking > 0.5
        ? std::fmod(t * 0.28, 1.0) * (h + 60) - 30.0
        : -1e9;
    const double bandH = 6.0 + (tracking / 100.0) * 14.0;
    // Head-switch: faixa distorcida nos últimos4% do quadro.
    const int hsTop = headSwitch ? int(h * 0.96) : h;
    const double bleedK = bleed / 100.0;
    const double dropK = dropout / 100.0;

    const QImage src = img;
    QVector<const uchar*> rows(h);
    for (int y = 0; y < h; ++y) rows[y] = src.constScanLine(y);
    const auto px = [&](int x, int y) -> QRgb {
        return reinterpret_cast<const QRgb*>(rows[y])[x];
    };

    for (int y = 0; y < h; ++y) {
        // Wow: linha deslocada (wrap); head-switch empurra o rodapé.
        const int shift = int(std::lround(wx)) + (y >= hsTop ? 7 : 0);
        // Tracking: a banda satura de ruído.
        const double dB = std::fabs(y - bandY);
        const bool inBand = dB < bandH;
        // Estado POR LINHA (barato — nunca hash por pixel).
        quint32 s = seedOf(clipId, t * 60.0 + y * 0.017, 37);
        // Dropout: chance de a linha INTEIRA falhar (fita gasta).
        const bool rowDrop = dropK > 0.01 && uni(s) < dropK * 0.10;
        int segX = -1;
        if (rowDrop) segX = int(uni(s) * (w - 1));

        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            int sx = x - shift;
            sx = sx < 0 ? sx + w : (sx >= w ? sx - w : sx);
            QRgb p = px(sx, y);
            int r = qRed(p), g = qGreen(p), b = qBlue(p);

            // Vazamento cromático: R e B se espalham na horizontal
            // (assinatura VHS — G fica nítido).
            if (bleedK > 0.05) {
                const int xr = qBound(0, sx + 3, w - 1);
                const int xl = qBound(0, sx - 3, w - 1);
                const int r2 = qRed(px(xr, y)), r3 = qRed(px(xl, y));
                const int b2 = qBlue(px(xr, y)), b3 = qBlue(px(xl, y));
                r = int(r + (r2 + r3 - 2 * r) * bleedK);
                b = int(b + (b2 + b3 - 2 * b) * bleedK);
            }

            // Dropouts: falha da linha (segmento branco) + salpicos.
            if (rowDrop && std::abs(x - segX) < 5) {
                r = g = b = 235;
            } else if (dropK > 0.05 && uni(s) < dropK * 0.004) {
                r = g = b = 240;
            }

            // Tracking: banda com ruído (centro = mais forte).
            if (inBand) {
                const double k = 1.0 - dB / bandH;
                const int nz = int(uni(s) * 255.0);
                const int amp = int((tracking / 100.0) * 170.0 * (0.35 + 0.65 * k));
                r = qBound(0, r + (nz - r) * amp / 255, 255);
                g = qBound(0, g + (nz - g) * amp / 255, 255);
                b = qBound(0, b + (nz - b) * amp / 255, 255);
            }

            row[x] = qRgba(r, g, b, qAlpha(p));
        }
    }

    // OSD: PLAY ▶ + contador (determinístico — deriva de t; loopável).
    if (osd) {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QColor(255, 255, 255, 235));
        QFont f(QStringLiteral("Monospace"));
        f.setStyleHint(QFont::Monospace);
        f.setBold(true);
        f.setPixelSize(std::max(10, h / 22));
        p.setFont(f);
        p.drawText(QRect(8, 6, w - 16, std::max(12, h / 10)),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   QStringLiteral("PLAY ▶"));
        const int frames = int(t * 30.0);
        p.drawText(QRect(8, h - std::max(14, h / 10) - 4, w - 16,
                         std::max(14, h / 10)),
                   Qt::AlignRight | Qt::AlignVCenter,
                   QStringLiteral("%1:%2")
                       .arg((frames / (30 * 60)) % 100, 2, 10, QLatin1Char('0'))
                       .arg((frames / 30) % 60, 2, 10, QLatin1Char('0')));
    }
}

// ── Glow: halo nas áreas claras ───────────────────────────────────────
// Box blur separado (soma corrida, O(n) por passe) ×2 ≈ gaussiano, depois
// soma-screen do que excede o threshold — o alfa TAMBÉM recebe o halo
// (senão o brilho de texto ficaria invisível: RGB com alpha0).
inline void boxBlur(QImage& img, int radius) {
    if (radius < 1) return;
    const int w = img.width(), h = img.height();
    const int n = w * h;
    QVector<QRgb> tmp(n);
    const int d = radius * 2 + 1;
    // Horizontal
    for (int y = 0; y < h; ++y) {
        const QRgb* s = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        QRgb* o = tmp.data() + y * w;
        int sr = 0, sg = 0, sb = 0, sa = 0;
        for (int i = -radius; i <= radius; ++i) {
            const QRgb p = s[qBound(0, i, w - 1)];
            sr += qRed(p); sg += qGreen(p); sb += qBlue(p); sa += qAlpha(p);
        }
        for (int x = 0; x < w; ++x) {
            o[x] = qRgba(sr / d, sg / d, sb / d, sa / d);
            const QRgb pin = s[qBound(0, x + radius + 1, w - 1)];
            const QRgb pout = s[qBound(0, x - radius, w - 1)];
            sr += qRed(pin) - qRed(pout);
            sg += qGreen(pin) - qGreen(pout);
            sb += qBlue(pin) - qBlue(pout);
            sa += qAlpha(pin) - qAlpha(pout);
        }
    }
    // Vertical
    for (int x = 0; x < w; ++x) {
        int sr = 0, sg = 0, sb = 0, sa = 0;
        for (int i = -radius; i <= radius; ++i) {
            const QRgb p = tmp[qBound(0, i, h - 1) * w + x];
            sr += qRed(p); sg += qGreen(p); sb += qBlue(p); sa += qAlpha(p);
        }
        for (int y = 0; y < h; ++y) {
            reinterpret_cast<QRgb*>(img.scanLine(y))[x] =
                qRgba(sr / d, sg / d, sb / d, sa / d);
            const QRgb pin = tmp[qBound(0, y + radius + 1, h - 1) * w + x];
            const QRgb pout = tmp[qBound(0, y - radius, h - 1) * w + x];
            sr += qRed(pin) - qRed(pout);
            sg += qGreen(pin) - qGreen(pout);
            sb += qBlue(pin) - qBlue(pout);
            sa += qAlpha(pin) - qAlpha(pout);
        }
    }
}

inline void glow(QImage& img, double radius, double strength, double threshold) {
    if (strength <= 0.5) return;
    const int r = 1 + int(radius / 100.0 * 24.0);
    QImage blurred = img;
    boxBlur(blurred, r);
    boxBlur(blurred, r);
    const double k = strength / 100.0;
    const double thr = threshold / 100.0 * 255.0;
    const int w = img.width(), h = img.height();
    for (int y = 0; y < h; ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        const QRgb* br = reinterpret_cast<const QRgb*>(blurred.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const QRgb b = br[x];
            const double luma = 0.299 * qRed(b) + 0.587 * qGreen(b) + 0.114 * qBlue(b);
            if (luma <= thr) continue;
            const double m = (luma - thr) / qMax(1.0, 255.0 - thr) * k;
            if (m <= 0.0) continue;
            QRgb s = row[x];
            const int gr = qMin(255, qRed(s) + int(qRed(b) * m));
            const int gg = qMin(255, qGreen(s) + int(qGreen(b) * m));
            const int gb = qMin(255, qBlue(s) + int(qBlue(b) * m));
            const int ga = qMin(255, qAlpha(s) + int(luma * m));
            row[x] = qRgba(gr, gg, gb, ga);
        }
    }
}

// ── Flicker em loop: pulso tipo projetor (contínuo, sem estado) ───────
inline void flicker(QImage& img, double amount, double speed, double t) {
    if (amount <= 0.5) return;
    const double hz = 0.4 + (speed / 100.0) * 12.0;
    const double base = 1.0 - (amount / 100.0) * 0.55
                        * (0.5 + 0.5 * std::sin(6.283185307179586 * t * hz));
    quint32 s = seedOf(QStringLiteral("flick"), t, 77);
    const double micro = 1.0 + (uni(s) - 0.5) * (amount / 100.0) * 0.3;
    const double g = base * micro;
    if (g >= 0.999 && g <= 1.001) return;
    const int w = img.width(), h = img.height();
    for (int y = 0; y < h; ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const QRgb p = row[x];
            row[x] = qRgba(qBound(0, int(qRed(p) * g), 255),
                           qBound(0, int(qGreen(p) * g), 255),
                           qBound(0, int(qBlue(p) * g), 255),
                           qAlpha(p));
        }
    }
}

// ── Partículas: comportamentos estilo PSX ──────────────────────────────
// tipos:0=pó,1=faíscas,2=chuva,3=neve,4=mosca,5=fragmentação (a imagem se
// desfaz na direção escolhida). Tudo f(hash(id,i), t) com wrap/loop —
// determinístico (preview = bake). Profundidade z por partícula dá o "3D
// de PSX": tamanho/velocidade/alfa escalam com z; faíscas em blending
// aditivo (Screen).
inline void particles(QImage& img, int type, double amount, double speed,
                      double size, double dirDeg, const QString& id,
                      double t) {
    if (amount < 0.5) return;
    const int n = int(amount / 100.0 * 250.0);
    if (n <= 0) return;
    const double w = img.width(), h = img.height();
    if (w < 2 || h < 2) return;
    const double spd = 10.0 + (speed / 100.0) * 260.0; // px/s base
    const double rad = dirDeg * 6.283185307179586 / 180.0;
    const double dirX = std::sin(rad);
    const double dirY = std::cos(rad); //0° = p/ baixo
    // Fragmentação amostra a imagem ANTES de desenhar por cima (COW).
    QImage base;
    if (type == 5) base = img;
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    if (type == 1)
        p.setCompositionMode(QPainter::CompositionMode_Screen); // aditivo PSX
    for (int i = 0; i < n; ++i) {
        quint32 s = seedOf(id, 0.0, 9000u + quint32(i));
        const double x0 = uni(s) * w;
        const double y0 = uni(s) * h;
        const double ph = uni(s);
        const double z = 0.35 + uni(s) * 0.65; // profundidade0,35..1
        const double sp = 0.5 + uni(s);
        const double sz = (1.0 + (size / 100.0) * 4.0 * (0.4 + ph))
                          * (0.6 + z * 0.8); // perto = maior (perspectiva)
        double x = x0, y = y0, len = 0.0;
        QColor col;

        if (type == 5) {
            // FRAGMENTAÇÃO: nasce de um pixel COM alfa ou clara (hash com
            // rejeição — determinístico) e voa na direção escolhida,
            // morrendo em loop (a imagem "se desfaz").
            double sx = -1.0, sy = -1.0;
            QRgb spx = qRgba(255, 255, 255, 255);
            for (int k = 0; k < 24; ++k) {
                quint32 rs = seedOf(id, 0.0, 50000u + quint32(i) * 31u + quint32(k));
                const int cx = int(uni(rs) * (w - 1));
                const int cy = int(uni(rs) * (h - 1));
                const QRgb px = reinterpret_cast<const QRgb*>(
                    base.constScanLine(cy))[cx];
                const double luma = 0.299 * qRed(px) + 0.587 * qGreen(px)
                                    + 0.114 * qBlue(px);
                if (qAlpha(px) > 24 || luma > 90.0) {
                    sx = cx;
                    sy = cy;
                    spx = px;
                    break;
                }
            }
            if (sx < 0.0) continue; // nada a fragmentar neste ponto
            const double age = std::fmod(t * (0.3 + ph * 0.7) + ph, 1.0);
            const double dist = (20.0 + (speed / 100.0) * 240.0) * (0.5 + z);
            x = sx + dirX * age * dist;
            y = sy + dirY * age * dist;
            const int a = int((1.0 - age) * (110.0 + ph * 145.0));
            if (a <= 0) continue;
            col = QColor(qRed(spx), qGreen(spx), qBlue(spx), a);
            p.setPen(Qt::NoPen);
            p.setBrush(col);
            const double fs = qMax(1.0, sz * (1.0 - age * 0.6));
            p.drawRect(QRectF(x, y, fs, fs));
            continue; // posição livre (voa p/ fora, não dá wrap)
        }

        if (type == 1) {
            // Faíscas: rápidas, com gravidade, quentes (aditivas).
            x = x0 + dirX * spd * t * sp * z;
            y = y0 + dirY * spd * t * sp * z + 0.5 * 90.0 * t * t;
            col = QColor(255, 210, 120, 170 + int(z * 85.0));
        } else if (type == 2) {
            // Chuva: streaks na direção escolhida (0° = p/ baixo).
            const double travel = spd * 1.6 * t * sp * z;
            x = x0 + dirX * travel;
            y = y0 + dirY * travel;
            len = 4.0 + (size / 100.0) * 14.0;
            col = QColor(190, 210, 255, 90 + int(z * 80.0));
        } else if (type == 3) {
            // Neve: queda lenta + balanço lateral (senoide), macia.
            x = x0 + std::sin(t * (0.7 + ph * 1.3) + ph * 6.28)
                * (14.0 + ph * 26.0) * (0.4 + speed / 100.0);
            y = std::fmod(y0 + (16.0 + ph * 44.0)
                          * (0.3 + speed / 100.0 * 1.6) * t + h, h);
            col = QColor(255, 255, 255, 110 + int(ph * 120.0));
        } else if (type == 4) {
            // Moscas: passeio errático por trechos (walk) + tremida rápida —
            // escura, miúda, voa POR CIMA (estilo bug de PSX).
            const double seg = std::floor(t * (3.0 + ph * 5.0) + ph * 100.0);
            quint32 ws = seedOf(id, seg, 70000u + quint32(i));
            const double jx = (uni(ws) - 0.5) * 2.0;
            const double jy = (uni(ws) - 0.5) * 2.0;
            const double wander = 40.0 + (speed / 100.0) * 140.0;
            x = x0 + jx * wander + std::sin(t * 21.0 + ph * 6.0) * 3.0;
            y = y0 + jy * wander + std::cos(t * 17.0 + ph * 6.0) * 3.0;
            col = QColor(34, 28, 22, 215);
        } else {
            // Poeira: lenta, quase flutuando.
            x = x0 + dirX * spd * t * sp * z * 0.15;
            y = y0 + dirY * spd * t * sp * z * 0.15
                + std::sin(t * (0.6 + ph) + ph * 6.28) * 6.0;
            col = QColor(255, 255, 255, 55 + int(ph * 60.0));
        }
        x = std::fmod(x + w, w);
        y = std::fmod(y + h, h);
        if (type == 2) {
            p.setPen(QPen(col, qMax(1.0, sz * 0.7), Qt::SolidLine));
            p.drawLine(QPointF(x, y),
                       QPointF(x - dirX * len, y - dirY * len));
        } else {
            p.setPen(Qt::NoPen);
            p.setBrush(col);
            p.drawEllipse(QPointF(x, y), sz * 0.5, sz * 0.5);
        }
    }
    p.end();
}

// ── Peaky — color grading sombrio (teal & orange, dessaturado,
// vinheta e granulação de filme) ──────────────────────────────────────
// Look de série: exposição baixa, contraste em torno do cinza médio,
// dessaturação (luminância Rec.709), sombras frias (teal) + altas-luzes
// quentes (âmbar), vinheta radial e grão de filme. O grão é hash
// determinístico (semente do clipe + tempo, x, y) → preview e bake
// geram EXATAMENTE o mesmo ruído. Aplicado antes de GB/VHS: a fita
// grava o look (combo clássico).
inline float pxNoise(quint32 seed, int x, int y) {
    quint32 n = seed ^ (quint32(x) * 374761393u) ^ (quint32(y) * 668265263u);
    n = (n ^ (n >> 13)) * 1274126177u;
    n ^= n >> 16;
    // Normaliza para [-1.0, +1.0].
    return float(n & 0x00FFFFFFu) / 8388607.5f - 1.0f;
}

inline void peaky(QImage& img, double exposure, double contrast,
                  double saturation, double teal, double warm,
                  double vignette, double grain,
                  const QString& clipId, double t) {
    const int w = img.width(), h = img.height();
    if (w < 1 || h < 1) return;

    // pow() uma vez por quadro (não por pixel).
    const float expMult = float(std::pow(2.0, exposure));
    const float ct = float(contrast);
    const float sat = float(saturation);
    const float tealAmt = float(teal);
    const float warmAmt = float(warm);
    const float vigAmt = float(vignette);
    const float grainAmt = float(grain);
    const quint32 gseed = seedOf(clipId, t, 0x5045414Bu); // "PEAK"

    for (int y = 0; y < h; ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        const float ny = (float(y) / float(h)) * 2.0f - 1.0f;
        for (int x = 0; x < w; ++x) {
            const QRgb p = row[x];
            float r = qRed(p) / 255.0f;
            float g = qGreen(p) / 255.0f;
            float b = qBlue(p) / 255.0f;

            // 1. Exposição (stops).
            r *= expMult;
            g *= expMult;
            b *= expMult;

            // 2. Contraste em torno do pivô 0.5 + clamp p/ luminância.
            r = std::clamp((r - 0.5f) * ct + 0.5f, 0.0f, 1.0f);
            g = std::clamp((g - 0.5f) * ct + 0.5f, 0.0f, 1.0f);
            b = std::clamp((b - 0.5f) * ct + 0.5f, 0.0f, 1.0f);

            // 3. Dessaturação pela luminância Rec.709.
            const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
            r = luma + (r - luma) * sat;
            g = luma + (g - luma) * sat;
            b = luma + (b - luma) * sat;

            // 4. Split toning: teal nas sombras, âmbar nas altas-luzes.
            const float shadowMask = (1.0f - luma) * (1.0f - luma);
            const float highlightMask = luma * luma;
            r -= tealAmt * shadowMask * 0.80f;
            g += tealAmt * shadowMask * 0.35f;
            b += tealAmt * shadowMask * 0.70f;
            r += warmAmt * highlightMask * 0.70f;
            g += warmAmt * highlightMask * 0.25f;
            b -= warmAmt * highlightMask * 0.50f;

            // 5. Vinheta radial suave.
            if (vigAmt > 0.0f) {
                const float nx = (float(x) / float(w)) * 2.0f - 1.0f;
                const float distSq = nx * nx + ny * ny;
                const float vig = 1.0f - vigAmt * std::clamp(distSq * 0.5f, 0.0f, 1.0f);
                r *= vig;
                g *= vig;
                b *= vig;
            }

            // 6. Granulação de filme (monocromática, determinística).
            if (grainAmt > 0.0f) {
                const float n = pxNoise(gseed, x, y) * grainAmt;
                r += n;
                g += n;
                b += n;
            }

            // 7. Clamp final (alfa preservado).
            row[x] = qRgba(int(std::clamp(r, 0.0f, 1.0f) * 255.0f + 0.5f),
                           int(std::clamp(g, 0.0f, 1.0f) * 255.0f + 0.5f),
                           int(std::clamp(b, 0.0f, 1.0f) * 255.0f + 0.5f),
                           qAlpha(p));
        }
    }
}

// ── Aplicação em cadeia (ORDEM ÚNICA: preview = bake) ─────────────────
// `t` = tempo relativo do clipe em SECONDS (timeline), alinhado a frame.
// `prev` = quadro anterior do MESMO clipe (histórico do chamador) — só o
// fantasma de fósforo consome; nulo/ausente = sem trilha (primeiro quadro,
// seek ou clipe novo).
inline void applyClipFx(QImage& img, const Clip& c, double t,
                        const QImage* prev = nullptr) {
    if (!hasFx(c) || img.isNull()) return;
    if (img.format() != QImage::Format_ARGB32)
        img = img.convertToFormat(QImage::Format_ARGB32);
    // Intercalação PRIMEIRO (o sinal chega em campos) e fantasma em
    // seguida (o tubo persiste) — ambos consomem `prev`; os demais
    // efeitos (e a fita) degradam o resultado junto.
    if (c.interlaceEnabled)
        interlace(img, prev, c.interlaceAmount, t);
    if (c.ghostEnabled && prev)
        ghost(img, *prev, c.ghostStrength, c.ghostThreshold);
    // Resolução baixa (PS1) depois dos efeitos que consomem `prev` bruto e
    // antes das degradações: pixela primeiro, GB/VHS/grão em cima.
    if (c.lowResEnabled)
        lowRes(img, c.lowResWidth);
    if (c.waveEnabled)
        wave(img, c.waveAmplitude, c.waveWavelength, c.waveSpeed,
             c.waveVertical, t);
    if (c.tvEnabled)
        tv(img, c.tvScanlines, c.tvRoll, c.tvJitter, c.tvNoise,
           c.tvAberration, c.tvFlicker, t);
    if (c.glowEnabled)
        glow(img, c.glowRadius, c.glowStrength, c.glowThreshold);
    if (c.flickerEnabled)
        flicker(img, c.flickerAmount, c.flickerSpeed, t);
    if (c.particlesEnabled)
        particles(img, c.particlesType, c.particlesAmount, c.particlesSpeed,
                  c.particlesSize, c.particlesDirection, c.id, t);
    // Peaky depois das partículas (grão/vinheta cobrem tudo o que está no
    // quadro) e antes de GB/VHS: a fita grava o look.
    if (c.peakyEnabled)
        peaky(img, c.peakyExposure, c.peakyContrast, c.peakySaturation,
              c.peakyTeal, c.peakyWarm, c.peakyVignette, c.peakyGrain,
              c.id, t);
    // Game Boy antes da fita: o VHS grava o handheld (combo clássico).
    if (c.gbEnabled)
        gb(img, c.gbPalette, c.gbAmount);
    // VHS por ÚLTIMO: a fita é o meio de gravação — degrada tudo o que
    // veio antes (sinal já composto).
    if (c.vhsEnabled)
        vhs(img, c.vhsTracking, c.vhsDropout, c.vhsBleed, c.vhsWow,
            c.vhsHeadSwitch, c.vhsOsd, c.id, t);
}

} // namespace NativeFx
