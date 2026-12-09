# Relatório: animação de texto (tremida) + LAINKA em texto

**Data:** 2026-12-08 · **Status:** INVESTIGAÇÃO CONCLUÍDA (somente leitura)
**Relatos do usuário:** (1) "a animação por keyframe e curvas fica tremida no
render [em textos]"; (2) "o LAINKA não tem o mesmo efeito no texto igual aos
clips".

---

## Parte A — por que a animação de texto "treme" (refino do S2)

### A1 — Pipeline de texto no EXPORT
1. Entra como camada gerada: `isText` → `m = nullptr`
   (`ProjectExporter.cpp:164-170`);
2. Vira **PNG único** no build time (`renderTextImage`,
   `ProjectExporterPriv.h:240-250`) → input `-loop 1 -framerate FPS`
   (`ProjectExporter.cpp:440-454`);
3. Raster estático com `pxSize = qRound(sizeFrac*H)` (`TextRender.h:35`);
4. Cadeia: `fps,settb,setpts,trim,format[,premultiply]`
   (`ProjectExporter.cpp:655-666`) → escala (`:793-893`) → rotação
   (`:900-951`) → fades (`:964-969`) → … → LAINKA (`:1042-1090`) →
   opacidade (`:1100-1111`);
5. **POSIÇÃO**: mesmo `overlay=x='main_w/2-overlay_w/2+txExpr'`
   (`:1156-1161`) — **nenhum quantizador específico de texto**. Texto e
   vídeo nascem em W×H → `main_w/2-overlay_w/2 = 0` nos dois → **mesmo
   degrau de 2 px medido** no S2.

### A2 — Pipeline de texto no PREVIEW
- `drawClipText` (`PreviewRender.cpp:724-783`): transform em **double**
  (`:772-778`), caixa `QRectF`, glifos `QPointF` → **raster POR QUADRO com
  antialias subpixel**;
- Curva **exata** por quadro: `kfValue` (`Project.h:171-246` — Bezier =
  Newton10 iters; elastic/bounce/back fechadas; smooth = cúbica fechada);
- Opacidade exata por quadro (`:731-733`); cache chaveado no playhead
  exato (`:525-535` — bug antigo de cache já corrigido).

### A3 — Veredito (rankeado)
1. **O texto NÃO tem quantização a mais que o vídeo** — é o MESMO degrau
   de 2 px do `overlay` (S2);
2. Mas a **assimetria percebida é máxima**: preview = vetor/AA perfeitamente
   suave × export = PNG fixo saltando2 px; contorno de glifo de alto
   contraste torna o salto rígido muito mais visível que em vídeo (conteúdo
   novo a cada quadro disfarça);
3. **Segmentação de curva N=12** (`ProjectExporterPriv.h:485`) só em
   KfBezier/Elastic/Bounce/Back — erro de corda ≈ **0,5–3 px** (Δ=200 px/s
   bounce ≈2,6 px; Δ=50 px ≈0,6 px). **Linear e Smooth são EXATOS** no
   export (cúbica fechada `:462-505`) — igual ao preview;
4. **`opacityFades` não-lineares**: amostradas a cada ~2 quadros com
   `fps=30` fixo (`:569-572`) e **seguram** o valor (hold ~15 Hz) — degrau
   temporal só em opacidade, vale para vídeo também.

**Conclusão:** fixar o S2 (quantização do `overlay`) resolve vídeo E texto;
as curvas só contribuem com easings fortes (≤3 px) e o hold de opacidade é
item menor.

---

## Parte B — LAINKA em texto: TRÊS implementações distintas

### O que é
LAINKA = efeito nativo de **stop motion por clipe** (15 parâmetros):
`Clip::lainka*` (`Project.h:501-520`), UI (`EffectsWidget.cpp:197`,
`ExpressWidget.cpp:169-178` — defaults targetFps=6, jitterPos=10, flicker=8,
warp=8), núcleo `lainkaApplyFx` (`src/colombina/export/LainkaFx.h:99-402`).

### Os três caminhos
| | O que roda | Condição |
|---|---|---|
| **Vídeo — export (baked)** | **15 parâmetros** completos, frame-a-frame (`LainkaRenderer.cpp:146-159`), pré-render via ExportDialog `:343` → `lainkaEnabled=false` (`:387`) | `findMedia(clip.mediaId)` precisa achar mídia |
| **Texto — export (fallback)** | **7 filtros ffmpeg** só (`ProjectExporter.cpp:1042-1090`): fps6, jitter pos/rot/scale, flicker, motion blur, opacity — **faltam8** (warp, dust, scratch, onion skin, posterize, colorShift, gate, hold…) e o PRNG é `random()` do ffmpeg, não `lainkaHash` | **pré-render MORRE**: `LainkaRenderer.cpp:50-54` — clipe de texto não tem `mediaId` → "Mídia não encontrada" (`ExportDialog.cpp:353-360` loga o fallback) |
| **Texto — preview** | **4 parâmetros** só (jitter pos/rot/scale + flicker) em `drawClipText` (`PreviewRender.cpp:736-760`), **sem stop-motion no tempo** (`m_lainkaQuantizedTime` não é usado), sem warp/dust | `PreviewFrames.cpp:131-142` retorna cedo sem mídia e zera `m_clipLainkaEnabled` |

### Divergências concretas
1. **Amplitudes**: preview-texto usa `jitterPos*0.5`, `rot*0.3`,
   `scale*0.01`, flicker **sem cap** (`:743-758`) vs vídeo `0.08`/`0.015`/
   `0.001`/cap0.15 → **6–20× maior** no preview de texto;
2. **Stop-motion**: vídeo = quadro quantizado a6 fps; texto-preview =
   contínuo; texto-export = `fps=fps=6` DEPOIS de fade (`:964`), rotação
   (`:947`) e escala (`:851`) → **fades/rotação/escala do texto são
   reamostrados a6 fps SÓ no export** (artefato extra, some no preview);
3. **Nenhum dos lados é "não funciona"** — roda, mas com resultado
   diferente nos três caminhos (divergência em preview **e** export).

### Veredito
**LAINKA em texto RODA nos dois lados, mas sempre por subconjunto: no export
só o fallback ffmpeg de7 filtros (o pré-render morre por o texto não ter
mídia) e no preview só jitter/flicker com amplitude6–20× maior e sem
stop-motion — warp/dust/scratch/onion nunca chegam ao texto, e o `fps=6`
do fallback degrada fades/rotação/escala do texto só no export.**

---

## Itens novos para o plano

- **S2** (já existia): corrigir a quantização do `overlay` → resolve vídeo
  E texto (A3-1);
- **L6 — unificar LAINKA de texto** (novo): decidir UM caminho (estender o
  baked p/ texto — PNG vira "mídia" sintética — ou completar o fallback e
  igualar amplitudes/PRNG/stop-motion com o preview); inclui corrigir o
  `fps=6` pós-fade (artefato só-export);
- **L7 — opacidade não-linear amostrada a15 Hz** (menor): usar a taxa do
  projeto em vez de fps30 fixo.
