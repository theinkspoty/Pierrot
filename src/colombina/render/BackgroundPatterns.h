// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QColor>
#include <QImage>
#include <QString>
#include <QStringList>

// Fundos animados — motor de padrões (dock "Fundos").
//
// Cada padrão é uma função PURA e DETERMINÍSTICA de (id, params, t, w, h):
// mesma entrada → mesmo quadro, sem estado escondido, sem rand() e sem
// relógio de parede. É o que permite (a) desenhar a miniatura do card ao
// vivo na UI, (b) assar a MESMA sequência num MP4 e (c) provar em teste que
// o loop fecha. Pode ser chamada de qualquer thread.
//
// PERÍODO — todo padrão fecha o ciclo em kLoopSeconds. O truque é quantizar
// `t` para a grade de quadros ANTES de qualquer cálculo: `frameAt(0)` e
// `frameAt(kLoopSeconds)` caem no mesmo índice (0), então qualquer fórmula
// avaliada nesse índice se repete. O MP4 tem kLoopFrames quadros cobrindo
// [0, kLoopSeconds) — o quadro 0 e o "quadro 150" (que é o 0 de novo)
// são idênticos e o player não tem costura.
namespace Backgrounds {

// Duração do loop e a grade de quadros. Os números andam juntos.
constexpr double kLoopSeconds = 5.0;
constexpr int kLoopFps = 30;
constexpr int kLoopFrames = 150; // 5 s × 30 fps
static_assert(kLoopFrames == int(kLoopSeconds * kLoopFps), "grade do loop");

// Parâmetros compartilhados por todos os padrões. `a` é a base, `b` a cor
// do movimento e `c` a luz/espuma/brilho. `scale` só mexe no ESPAÇO
// (células, bolhas, λ das ondas) — nunca no tempo —, por isso não quebra
// o período: o deslocamento é contado em unidades do próprio padrão.
struct Params {
    QColor a = QColor(8, 14, 28);
    QColor b = QColor(70, 160, 255);
    QColor c = QColor(255, 255, 255);
    double scale = 1.0;
};

// Índice de quadro do loop para o instante `t` (sempre em [0, kLoopFrames)).
// t = 0 e t = kLoopSeconds devolvem 0 — é isso que fecha o loop bit a bit.
int frameAt(double t);

// Desenha o quadro do fundo `id` no instante `t`. Devolve imagem nula para
// id desconhecido (o chamador trata como erro, nunca como fundo preto).
QImage draw(const QString& id, const Params& p, double t, int w, int h);

// Ids conhecidos, na ordem em que o catálogo interno os declara. Os testes
// percorrem isto para provar o fechamento do loop em TODOS, não só nos que
// a UI usa.
QStringList ids();

} // namespace Backgrounds
