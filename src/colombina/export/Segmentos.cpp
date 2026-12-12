// Pierrot — editor de vídeo
// Copyright © 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "Segmentos.h"

#include "colombina/models/Project.h"

#include <algorithm>
#include <cmath>

namespace segmentos {

namespace {

constexpr double kEps = 1e-9;

// Desloca todos os keyframes de um vetor por dt. Chaves que caem antes da
// janela viram NEGATIVAS de propósito: kfValue/kfExpr continuam
// interpolando a partir delas (o valor em t=0 é o da animação já em
// curso) — apagá-las resetaria a animação para a base na fronteira.
void deslocar(QVector<Keyframe>& keys, double dt) {
    if (dt == 0.0 || keys.isEmpty()) return;
    for (Keyframe& k : keys) k.time -= dt;
}

// Os keyframes do clipe são RELATIVOS à colocação (kfExpr soma offset=pos
// contra o t da timeline): na peça B, pos'=0 e a borda virou δ, então as
// keys deslocam por −δ. São 19 superfícies no Clip +6 por máscara — se
// nascer um QVector<Keyframe> novo no Clip, acrescentar aqui (o golden
// test da F4 pega o esquecido).
void deslocarChavesDoClip(Clip& c, double dt) {
    deslocar(c.kfClipZ, dt);
    deslocar(c.kfClipRotX, dt);
    deslocar(c.kfClipRotY, dt);
    deslocar(c.kfOpacity, dt);
    deslocar(c.kfVolume, dt);
    deslocar(c.kfTx, dt);
    deslocar(c.kfTy, dt);
    deslocar(c.kfScale, dt);
    deslocar(c.kfRotation, dt);
    deslocar(c.kfScaleX, dt);
    deslocar(c.kfScaleY, dt);
    deslocar(c.kfAnchorX, dt);
    deslocar(c.kfAnchorY, dt);
    deslocar(c.kfCropL, dt);
    deslocar(c.kfCropR, dt);
    deslocar(c.kfCropT, dt);
    deslocar(c.kfCropB, dt);
    deslocar(c.kfSpeed, dt);
    deslocar(c.kfAngle, dt);
    for (Mask& m : c.masks) {
        deslocar(m.kfCx, dt);
        deslocar(m.kfCy, dt);
        deslocar(m.kfRx, dt);
        deslocar(m.kfRy, dt);
        deslocar(m.kfRotation, dt);
        deslocar(m.kfFeather, dt);
    }
}

// Keyframes ABSOLUTOS da faixa: kfVolume/kfPan são avaliados com
// offset=0 no relógio pós-adelay (ProjectExporter.cpp:1309/:1340) e
// kfMesa* no "tempo em segundos da timeline" (Project.h:989) — os dois
// precisam de −t0 senão deslocam errado no segmento B.
void deslocarChavesDaFaixa(Track& t, double dt) {
    deslocar(t.kfVolume, dt);
    deslocar(t.kfPan, dt);
    deslocar(t.kfMesaX, dt);
    deslocar(t.kfMesaY, dt);
    deslocar(t.kfMesaScaleX, dt);
    deslocar(t.kfMesaScaleY, dt);
    deslocar(t.kfMesaRotation, dt);
    deslocar(t.kfMesaOpacity, dt);
    deslocar(t.kfMesaAnchorX, dt);
    deslocar(t.kfMesaAnchorY, dt);
    deslocar(t.kfMesaZ, dt);
    deslocar(t.kfMesaRotX, dt);
    deslocar(t.kfMesaRotY, dt);
}

// Câmera do Mesa: "segundos absolutos da timeline — os keyframes são
// gravados na posição global do playhead" (MesaRenderer.h:26). Sem −t0 a
// câmera do segmento B amostraria o tempo errado, sem erro nenhum.
void deslocarChavesDaMesa(MesaComposition& m, double dt) {
    deslocar(m.kfCamZ, dt);
    deslocar(m.kfCamFov, dt);
    deslocar(m.kfCamPitch, dt);
    deslocar(m.kfCamYaw, dt);
    deslocar(m.kfCamPoiX, dt);
    deslocar(m.kfCamPoiY, dt);
    deslocar(m.kfCamPoiZ, dt);
    deslocar(m.kfCamX, dt);
    deslocar(m.kfCamY, dt);
    deslocar(m.kfCamZoom, dt);
    deslocar(m.kfCamRotation, dt);
}

// A banda Mesa existe se alguma track da composição tem clipe na janela
// (mesma regra do Passo 1 do buildCommand). Conta +1 por composição — a
// banda é UM overlay na cadeia no lugar dos clipes dela.
bool bandaNaJanela(const Project& p, const MesaComposition& m,
                   double a, double b) {
    for (const QString& id : m.trackIds) {
        for (const Track& t : p.videoTracks) {
            if (t.id != id) continue;
            for (const Clip& c : t.clips)
                if (c.pos < b - kEps && c.pos + c.dur > a + kEps) return true;
        }
    }
    return false;
}

// Profundidade da cadeia de overlays na janela [a, b): TODOS os clips de
// vídeo que a atravessam (inclusive os ocultos por composição — contagem
// maior que a cadeia real, nunca menor: garantia de K ≤ N) + 1 por banda
// Mesa. Áudio não conta: não entra na cadeia de overlay.
int contagemCadeia(const Project& p, double a, double b) {
    int n = 0;
    for (const Track& t : p.videoTracks)
        for (const Clip& c : t.clips)
            if (c.pos < b - kEps && c.pos + c.dur > a + kEps) ++n;
    for (const MesaComposition& m : p.mesas)
        if (bandaNaJanela(p, m, a, b)) ++n;
    return n;
}

} // namespace

QVector<Janela> cortarPorContagem(const Project& p, int maxClipes) {
    QVector<Janela> saida;
    if (maxClipes <= 0) return saida;
    const double total = p.duration();
    if (total <= kEps) return saida;

    // Candidatos a fronteira = FINS de clipe (e o fim total). Só assim o
    // duration() do sub-projeto fecha em t1−t0: o clipe cujo fim é a
    // fronteira entra inteiro e alcança t1 (os demais são truncados em
    // t1 por janelar) — o canvas lavfi tem o tamanho exato e o concat
    // soma sem buraco.
    QVector<double> marcos;
    auto coletar = [&marcos](const QVector<Clip>& clips) {
        for (const Clip& c : clips)
            if (c.dur > kEps) marcos.push_back(c.pos + c.dur);
    };
    for (const Track& t : p.videoTracks) coletar(t.clips);
    for (const Track& t : p.audioTracks) coletar(t.clips);
    marcos.push_back(total);
    std::sort(marcos.begin(), marcos.end());
    marcos.erase(std::unique(marcos.begin(), marcos.end(),
                             [](double x, double y) { return std::abs(x - y) < kEps; }),
                 marcos.end());

    double t0 = 0.0;
    while (t0 < total - kEps) {
        // Estende até o MAIOR marco em que a cadeia ainda cabe. A
        // contagem é monotônica no tamanho da janela, então parar no
        // primeiro marco infeasible dá o máximo viável.
        double melhor = t0;
        for (const double q : marcos) {
            if (q <= t0 + kEps) continue;
            if (contagemCadeia(p, t0, q) <= maxClipes)
                melhor = q;
            else
                break;
        }
        if (melhor <= t0 + kEps) {
            // Nem o primeiro fim cabe: clipes simultâneos empilhados
            // (não há fronteira temporal que os separe). Força a entrada
            // — K pode passar de N aqui; é o caso documentado em §10.
            for (const double q : marcos) {
                if (q > t0 + kEps) {
                    melhor = q;
                    break;
                }
            }
            if (melhor <= t0 + kEps) break; // não deveria acontecer
        }
        saida.append({t0, melhor});
        t0 = melhor;
    }
    return saida;
}

Project janelar(const Project& src, double t0, double t1) {
    Project p = src; // cópia: os QVector desanexam na primeira mutação

    auto recortar = [t0, t1](QVector<Clip>& clips) {
        QVector<Clip> saida;
        saida.reserve(clips.size());
        for (const Clip& c : clips) {
            const double pos = c.pos;
            const double fim = c.pos + c.dur;
            if (fim <= t0 + kEps || pos >= t1 - kEps) continue; // fora

            const bool cortouInicio = pos < t0 - kEps;
            const bool cortouFim = fim > t1 + kEps;
            const double delta = cortouInicio ? t0 - pos : 0.0;

            Clip b = c;
            b.pos = std::max(pos, t0) - t0;
            b.dur = std::min(fim, t1) - std::max(pos, t0);
            if (b.dur <= kEps) continue; // janela degenerada

            if (cortouInicio) {
                // A fonte avança δ: clipSrcTime = in + integral da
                // velocidade — uma fórmula só cobre speed constante,
                // kfSpeed e multicam (é a mesma que o preview usa).
                b.in = clipSrcTime(c, delta);
                b.fadeIn = 0.0;                 // o fade já aconteceu antes
                deslocarChavesDoClip(b, delta); // borda virou δ
            }
            if (cortouFim) b.fadeOut = 0.0; // o clipe continua no próximo
            saida.push_back(b);
        }
        clips = saida;
    };

    // Janela degenerada (t1 ≤ t0): todo clipe cai no `dur' <= kEps` e o
    // projeto volta vazio — o caminho normal já cobre.
    for (Track& t : p.videoTracks) recortar(t.clips);
    for (Track& t : p.audioTracks) recortar(t.clips);

    // Absolutos → −t0 (§10 A3/A4). A ordem dos clipes dentro da faixa é
    // preservada: pos' = max(pos,t0)−t0 é monotônico no pos original.
    for (Track& t : p.videoTracks) deslocarChavesDaFaixa(t, t0);
    for (Track& t : p.audioTracks) deslocarChavesDaFaixa(t, t0);
    for (MesaComposition& m : p.mesas) deslocarChavesDaMesa(m, t0);

    return p;
}

} // namespace segmentos
