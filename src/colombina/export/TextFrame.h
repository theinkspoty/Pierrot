// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QImage>
#include <QPainter>
#include <QRectF>

#include "colombina/models/Project.h"
#include "colombina/render/TextRender.h"

// PNG do texto no CANVAS do projeto (absoluteBox — o export aplica o
// transform adiante, o preview aplica o transform no painter). Compartilhado
// pelo buildCommand e pelos pré-renders LAINKA/OFX, que agora também aceitam
// clipes de texto (L6). Vive aqui e não em ProjectExporterPriv.h porque o
// Priv define funções não-inlines (num, kfExpr…) e linkaria duplicado se
// incluído em mais de uma TU.
inline QImage renderTextImage(const TextStyle& st, int W, int H) {
    QImage img(W, H, QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    const textrender::Layout L = textrender::layout(st, W, H);
    const QRectF box = textrender::absoluteBox(st, L, W, H);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    textrender::paint(p, st, L, box, H);
    return img;
}
