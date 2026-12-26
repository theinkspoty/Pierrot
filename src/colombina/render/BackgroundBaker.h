// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include "colombina/render/BackgroundPatterns.h"

#include <QSize>
#include <QString>

// Assador de fundos animados — transforma um padrão de BackgroundPatterns
// num MP4 de verdade (kLoopFrames quadros, libx264).
//
// POR QUE ARQUIVO: virando um arquivo de vídeo comum, o fundo passa por
// TODO o resto do programa sem uma linha de código nova — pool, thumbnail,
// preview, proxy, export e serialização já sabem lidar com mídia. Nenhuma
// exceção de render nova, nenhuma paridade preview↔export a garantir.
//
// Onde mora: CacheLocation/backgrounds/, nome derivado por hash de
// (id, params, W×H). O nome determinístico é o que faz "arrastar de novo
// é instantâneo" e o que faz um arquivo apagado pela poda ser recriado
// com o mesmo nome no próximo arrasto.
//
// Limitação conhecida: a poda é por contagem (kMaxBakedFiles) e não sabe
// quais arquivos um projeto aberto ainda referencia. Se um fundo for podado
// com o projeto fechado, o clipe perde a fonte — reabrir e arrastar o mesmo
// card refaz o arquivo no mesmo caminho.
namespace Backgrounds {

// CacheLocation/backgrounds (criado sob demanda).
QString bakedDir();

// Caminho determinístico do MP4 para (id, params, W×H). Não cria nada.
QString bakedPath(const QString& id, const Params& p, int w, int h);

// true se o arquivo já está pronto (existe e tem bytes).
bool bakedExists(const QString& id, const Params& p, int w, int h);

// true se o build do FFmpeg tem um encoder de vídeo utilizável (libx264).
// O teste custa uma abertura de arquivo e é guardado: chame à vontade.
bool encoderAvailable();

// Assa os kLoopFrames quadros e devolve o caminho do MP4 (vazio = falha;
// em caso de falha `error` recebe uma frase pronta para o usuário).
//
// Bloqueia até terminar e serializa num mutex global: o FFmpegEncoder não é
// thread-safe e o bake é CPU-bound, então dois ao mesmo tempo só brigam
// pelo núcleo sem ganhar nada. Reaproveita o arquivo pronto antes de
// mexer no encoder, e grava em ".part.mp4" + rename — um bake interrompido
// nunca deixa um MP4 pela metade com o nome do arquivo final.
QString bake(const QString& id, const Params& p, int w, int h,
             QString* error = nullptr);

// Teto do diretório: apaga os MP4s mais antigos quando passa de
// kMaxBakedFiles (o cache nunca cresce sem limite entre projetos).
constexpr int kMaxBakedFiles = 64;
void pruneBaked();

// Tamanho de bake para um projeto W×H: mantém a proporção e limita o lado
// longo em kMaxBakeLongSide. Um fundo é preenchido no canvas, então 1280
// de base dá textura suficiente e deixa o 1º arrasto perto de 1 s em vez
// de 4. Sem isto um 4K dobraria o custo do bake sem ganho visível.
constexpr int kMaxBakeLongSide = 1280;
QSize bakeSize(int projectW, int projectH);

} // namespace Backgrounds
