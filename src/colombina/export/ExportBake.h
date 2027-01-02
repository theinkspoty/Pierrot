// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

// Pré-renderização de exportação (LAINKA/nativos + OFX) COMPARTILHADA
// entre o ExportDialog e a Fila de render.
//
// A2 da auditoria OFX: a fila chamava só ProjectExporter::buildCommand e
// exportava SEM os efeitos bakeados — só o ExportDialog fazia o bake, na
// mão. Agora os dois caminhos passam por bakeExport: mesma cópia do
// projeto, mesmas trocas de mediaId, paridade fila × diálogo.
//
// Gate corrigido junto: LAINKA OU efeitos nativos (NativeFx::hasFx) — o
// ExportDialog antigo checava SÓ lainkaEnabled e clipes só-nativos
// (Wave/TV/Glow/Flicker/Partículas/VHS/GameBoy/Peaky…) ficavam FORA do
// export (o renderAll já aceitava, mas nunca era chamado).
//
// As strings de UI (tr) ficam NO CHAMADOR — este é camada de modelo (idem
// LainkaRenderer/OfxExportRenderer, que devolvem erros crus).

#pragma once

#include <QString>
#include <QStringList>
#include <functional>

class Project;
class OfxPluginManager;
struct ExportSettings;

namespace prerender {

// Marcos do bake — o chamador formata (tr) e registra/logs.
enum class BakeMarco {
    LainkaInicio, // etapa LAINKA/nativos começou (n = 0)
    LainkaFim,    // etapa terminou (n = nº de clipes bakeados;0 = nenhum)
    LainkaErro,   // renderer reportou erro não-fatal (detalhe = texto cru)
    OfxInicio,
    OfxFim,
    OfxErro,
};

struct BakeCallbacks {
    // Progresso por etapa ("LAINKA" | "OFX"; atual/total) → false cancela
    // o bake inteiro (o resultado vem com aborted=true).
    std::function<bool(const QString& etapa, int atual, int total)> progress;
    // Marcos e erros — vazio = silencioso.
    std::function<void(BakeMarco marco, int n, const QString& detalhe)> marco;
};

struct BakeResultado {
    // .mov temporários criados — o chamador apaga quando o export acabar
    // (ou falhar). Inclui os parciais quando cancelado no meio.
    QStringList tempFiles;
    bool aborted = false; // progress devolveu false em alguma etapa
};

// Aplica LAINKA (e efeitos nativos — o gate do LainkaRenderer cobre os
// dois) e depois OFX em `work`, MODIFICANDO-A NO LUGAR: os clipes bakeados
// passam a apontar para mídias temporárias e o efeito já assado é
// desligado (senão o buildCommand aplicaria em cima). Ordem fixa:
// LAINKA → substitui → OFX (o bake OFX lê o .mov já assado).
//
// `audioOnly` pula as duas etapas; OFX sem ofxManager pula o OFX.
// Erros de renderer não são fatais: entram no marco *Erro e o bake
// continua (mesmo comportamento do ExportDialog — aviso + fallback).
BakeResultado bakeExport(Project& work, const ExportSettings& s,
                         OfxPluginManager* ofxManager,
                         const BakeCallbacks& cb = {});

} // namespace prerender
