// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

// Box blur separável usado pelo preview e pelos cards de transição. O export
// usa `boxblur=luma_power=1` com o MESMO raio (fração da largura), então o
// desfoque da transição tem paridade entre miniatura, preview e render.
//
// Fica separado de Transition.h para o modelo (Project.h) não depender de
// QImage/QtGui.

#include "colombina/render/Transition.h"

#include <QImage>

#include <algorithm>
#include <cmath>
#include <vector>

namespace transition {

inline void boxBlur(QImage& img, int radius) {
    if (img.isNull() || radius < 1) return;

    // Todos os formatos abaixo têm 4 bytes/pixel. Formatos exóticos (indexado,
    // 16-bit) são convertidos uma vez; a transição só roda na janela curta.
    if (img.format() != QImage::Format_ARGB32
        && img.format() != QImage::Format_ARGB32_Premultiplied
        && img.format() != QImage::Format_RGB32) {
        img = img.convertToFormat(QImage::Format_ARGB32);
    }

    const int w = img.width();
    const int h = img.height();
    if (w < 2 || h < 2) return;

    // Janela maior que o quadro não faz sentido e estoura o contador.
    radius = std::clamp(radius, 1, std::max(1, std::min(w, h) / 2));

    QImage tmp(w, h, QImage::Format_ARGB32);

    // Passada horizontal: img -> tmp.
    for (int y = 0; y < h; ++y) {
        const uchar* src = img.constScanLine(y);
        uchar* dst = tmp.scanLine(y);

        int sr = 0, sg = 0, sb = 0, sa = 0, cnt = 0;
        const int initEnd = std::min(radius, w - 1);
        for (int x = 0; x <= initEnd; ++x) {
            const int i = x * 4;
            sr += src[i];
            sg += src[i + 1];
            sb += src[i + 2];
            sa += src[i + 3];
            ++cnt;
        }

        for (int x = 0; x < w; ++x) {
            const int o = x * 4;
            dst[o] = uchar(sr / cnt);
            dst[o + 1] = uchar(sg / cnt);
            dst[o + 2] = uchar(sb / cnt);
            dst[o + 3] = uchar(sa / cnt);

            const int add = x + radius + 1;
            if (add < w) {
                const int i = add * 4;
                sr += src[i];
                sg += src[i + 1];
                sb += src[i + 2];
                sa += src[i + 3];
                ++cnt;
            }
            const int rem = x - radius;
            if (rem >= 0) {
                const int i = rem * 4;
                sr -= src[i];
                sg -= src[i + 1];
                sb -= src[i + 2];
                sa -= src[i + 3];
                --cnt;
            }
        }
    }

    // Passada vertical: tmp -> img (mesma janela deslizante).
    std::vector<int> rowR(w), rowG(w), rowB(w), rowA(w);
    int cnt = 0;
    const int initEnd = std::min(radius, h - 1);
    for (int y = 0; y <= initEnd; ++y) {
        const uchar* src = tmp.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            const int i = x * 4;
            rowR[x] += src[i];
            rowG[x] += src[i + 1];
            rowB[x] += src[i + 2];
            rowA[x] += src[i + 3];
        }
        ++cnt;
    }

    for (int y = 0; y < h; ++y) {
        uchar* dst = img.scanLine(y);
        for (int x = 0; x < w; ++x) {
            const int o = x * 4;
            dst[o] = uchar(rowR[x] / cnt);
            dst[o + 1] = uchar(rowG[x] / cnt);
            dst[o + 2] = uchar(rowB[x] / cnt);
            dst[o + 3] = uchar(rowA[x] / cnt);
        }

        const int add = y + radius + 1;
        if (add < h) {
            const uchar* src = tmp.constScanLine(add);
            for (int x = 0; x < w; ++x) {
                const int i = x * 4;
                rowR[x] += src[i];
                rowG[x] += src[i + 1];
                rowB[x] += src[i + 2];
                rowA[x] += src[i + 3];
            }
            ++cnt;
        }
        const int rem = y - radius;
        if (rem >= 0) {
            const uchar* src = tmp.constScanLine(rem);
            for (int x = 0; x < w; ++x) {
                const int i = x * 4;
                rowR[x] -= src[i];
                rowG[x] -= src[i + 1];
                rowB[x] -= src[i + 2];
                rowA[x] -= src[i + 3];
            }
            --cnt;
        }
    }
}

} // namespace transition
