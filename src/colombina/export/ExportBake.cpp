// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ExportBake.h"

#include "LainkaRenderer.h"
#include "OfxExportRenderer.h"
#include "ProjectExporter.h" // ExportSettings
#include "colombina/models/Project.h"
#include "colombina/ofx/OfxHost.h"
#include "colombina/render/NativeFx.h"

#include <QHash>

namespace prerender {

namespace {

// Gate idêntico ao de LainkaRenderer::renderAll (LAINKA OU nativos).
bool precisaBakeLainka(const Project& work) {
    for (const Track& t : work.videoTracks)
        for (const Clip& c : t.clips)
            if (c.lainkaEnabled || NativeFx::hasFx(c)) return true;
    return false;
}

bool precisaBakeOfx(const Project& work) {
    for (const Track& t : work.videoTracks)
        for (const Clip& c : t.clips)
            for (const OfxPluginInstance& fx : c.ofxFx)
                if (fx.enabled) return true;
    return false;
}

// Troca os clipes bakeados por mídias temporárias na CÓPIA (o projeto
// vivo fica intocado). `limpar` desliga o efeito que já está no .mov.
void substituir(Project& work, const QHash<QString, QString>& renders,
                const QString& prefixo, QStringList* tempFiles,
                const std::function<void(Clip&)>& limpar) {
    if (renders.isEmpty()) return;
    for (Track& t : work.videoTracks)
        for (Clip& c : t.clips) {
            if (!renders.contains(c.id)) continue;
            const QString tmpPath = renders[c.id];
            // Cria um MediaItem temporário para o arquivo pré-renderizado.
            MediaItem mi;
            mi.id = newId();
            mi.filePath = tmpPath;
            mi.name = c.name.isEmpty()
                          ? QStringLiteral("%1_%2").arg(prefixo, c.id.left(8))
                          : c.name;
            mi.hasVideo = true;
            mi.width = work.width;
            mi.height = work.height;
            work.media.append(mi);
            c.mediaId = mi.id;
            limpar(c);
            // L6: o bake do TEXTO já contém os glifos renderizados — sem
            // isText o buildCommand usa o caminho de mídia (lê o .mov).
            // Sem limpar o estilo, o texto sairia DESenhado por cima do
            // bake (réplica atrás da fonte só no render; o preview não
            // cai nisso → paridade, relato do dono em14/12).
            c.isText = false;
            c.text = TextStyle{};
            c.textResourceId.clear();
            // O arquivo pré-renderizado começa do frame correto.
            c.in = 0.0;
            if (tempFiles) tempFiles->append(tmpPath);
        }
}

} // namespace

BakeResultado bakeExport(Project& work, const ExportSettings& s,
                         OfxPluginManager* ofxManager,
                         const BakeCallbacks& cb) {
    BakeResultado r;
    bool cancelado = false;
    const auto marco = [&cb](BakeMarco m, int n = 0, const QString& det = {}) {
        if (cb.marco) cb.marco(m, n, det);
    };
    const auto prog = [&cb, &cancelado](const QString& etapa, int cur, int total) {
        if (cancelado) return false;
        if (cb.progress && !cb.progress(etapa, cur, total)) {
            cancelado = true;
            return false;
        }
        return true;
    };

    // ── LAINKA + efeitos nativos ─────────────────────────────────────
    // Export de só áudio (WAV/MP3) não precisa — pula o pré-render.
    if (!s.audioOnly() && precisaBakeLainka(work)) {
        marco(BakeMarco::LainkaInicio);
        QString err;
        const auto renders = LainkaRenderer::renderAll(
            work, s.fps,
            [&prog](int cur, int total) {
                return prog(QStringLiteral("LAINKA"), cur, total);
            },
            &err);
        if (cancelado) {
            // Parciais já publicados: o chamador apaga (não vaza .mov).
            for (const QString& p : renders) r.tempFiles.append(p);
            r.aborted = true;
            return r;
        }
        if (!err.isEmpty()) marco(BakeMarco::LainkaErro, 0, err);
        marco(BakeMarco::LainkaFim, renders.size());
        substituir(work, renders, QStringLiteral("LAINKA"), &r.tempFiles,
                   [](Clip& c) { c.lainkaEnabled = false; });
    }

    // ── OFX ──────────────────────────────────────────────────────────
    if (!s.audioOnly() && ofxManager && precisaBakeOfx(work)) {
        // Estado de abort limpo: um cancelamento de export anterior podia
        // deixar setAbort(true) pendurado e matar este bake na hora.
        OfxHostImpl::setAbort(false);
        marco(BakeMarco::OfxInicio);
        QString err;
        const auto renders = OfxExportRenderer::renderAll(
            work, s.fps, ofxManager,
            [&prog](int cur, int total) {
                return prog(QStringLiteral("OFX"), cur, total);
            },
            &err);
        if (cancelado) {
            for (const QString& p : renders) r.tempFiles.append(p);
            r.aborted = true;
            return r;
        }
        if (!err.isEmpty()) marco(BakeMarco::OfxErro, 0, err);
        marco(BakeMarco::OfxFim, renders.size());
        substituir(work, renders, QStringLiteral("OFX"), &r.tempFiles,
                   [](Clip& c) { c.ofxFx.clear(); });
    }

    return r;
}

} // namespace prerender
