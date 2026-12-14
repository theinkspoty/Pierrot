// Pierrot — editor de vídeo
// Copyright © 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QVector>

class Project;

// ── S3 — renderização por segmentos ────────────────────────────────────────
// Plano completo: Arquivos/Relatorios/Relatorio-Segmentacao-Plano.md (§10 é
// a lista verificada no código do que precisa de cirurgia).
//
// Duas funções PURAS sobre o Project:
//
//   cortarPorContagem → janelas contíguas [t0, t1) que particionam
//                       [0, duration()) mantendo a profundidade da cadeia
//                       de overlays ≤ maxClipes. O custo do render é a
//                       PROFUNDIDADE da cadeia (K=20 medido a 30 fps em
//                       tempo real @1080p), não o relógio — por isso a
//                       unidade de corte é contagem de clipes, não tempo.
//
//   janelar           → o projeto recortado numa janela, com todo tempo
//                       ABSOLUTO re-basado por −t0 e clipes da fronteira
//                       partidos em duas peças.
//
// O buildCommand NÃO muda: ele deriva gates/trans/delay/bandas do próprio
// Project (tudo `pos`-dependente recalcula sozinho). A cirurgia é só nos
// campos — inclusive nos keyframes ABSOLUTOS (câmera do Mesa, canvas e
// volume/pan de faixa), que não deslocam sozinhos e seriam o erro
// silencioso da segmentação.
namespace segmentos {

struct Janela {
    double t0 = 0.0;
    double t1 = 0.0;
};

// Particiona [0, project.duration()) em janelas contíguas (o t1 de uma é
// o t0 da próxima, sem buraco — o concat depende disso) tal que o número
// de elementos da cadeia (clips de vídeo + bandas Mesa) em cada janela
// fique ≤ maxClipes. Com maxClipes ≤ 0 ou projeto sem duração → vazio.
//
// As fronteiras caem só em FINS de clipe: assim o duration() do sub-
// projeto é exatamente t1−t0 e o canvas lavfi de cada segmento tem o
// tamanho certo (a soma fecha no concat). Quando nem o primeiro fim cabe
// (pilha de clipes simultâneos maior que N — não dá pra encurtar cortando
// por tempo), a janela é forçada e a cadeia pode passar de N: é o caso
// documentado em §10, aceito porque é impossível resolver temporalmente.
QVector<Janela> cortarPorContagem(const Project& p, int maxClipes);

// Recorta o projeto na janela [t0, t1):
//   · clipes fora saem; os da fronteira viram UMA peça:
//       pos'   = max(pos, t0) − t0;
//       dur'   = min(fim, t1) − max(pos, t0);
//       in'    = clipSrcTime(δ) quando o início é cortado — a fonte avança
//                δ = t0−pos (in + integral da velocidade; vale para speed
//                constante, kfSpeed e multicam de uma vez);
//       fadeIn = 0 se o início é cortado, fadeOut = 0 se o fim é cortado
//                (o fade pertence à borda ORIGINAL do clipe, não à corte);
//       keys   = todos os keyframes do clipe (e das máscaras) deslocados
//                por −δ quando o início é cortado — kfExpr avalia contra o
//                t da timeline com offset=pos' (=0 na peça B).
//   · keyframes ABSOLUTOS deslocam por −t0: Track::kfMesa*/kfVolume/kfPan
//     e MesaComposition::kfCam* (§10 A3/A4 — gravados no tempo global da
//     timeline; sem isto a câmera do Mesa e o áudio deslocam errado no
//     segmento B sem nenhum erro de build).
//   · a ordem dos clipes dentro da faixa é preservada (empates do
//     std::sort por pos viram estáveis — ver ProjectExporter.cpp).
Project janelar(const Project& p, double t0, double t1);

} // namespace segmentos
