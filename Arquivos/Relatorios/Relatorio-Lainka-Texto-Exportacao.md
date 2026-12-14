# Relatório — Lainka e texto na exportação: cobertura e perdas

**Data:** 2026-12-13 · **Escopo:** `LainkaRenderer`, `LainkaFx`,
caminhos de texto em `buildCommand`, execução em `ExportDialog`,
`RenderQueueDialog`, `TimelineWidget` (Unificar), `MesaRenderer`
**Relaciona:** IS-PRT-005 (Capstano), IS-PRT-009 (Exportação),
`Relatorio-Capstano.md` §3.8
**Registro de pedido:** (1) animações Lainka e demais efeitos ausentes no
export — texto sai como letra normal sem fonte; (2) Lainka deve ser
renderizável e aparecer no produto final em qualquer cenário possível.

---

##0 · Sintomas registrados

1. Animações Lainka e demais efeitos não aparecem no arquivo exportado.
2. O texto exportado aparece sem estilo — "letra normal", sem a fonte
   escolhida.
3. Requisito: presença garantida do Lainka em **todo** cenário de
   geração de produto final.

---

##1 · Mapa de caminhos de renderização

| Caminho | Pré-render Lainka/OFX | Texto independente | Texto anexado a mídia |
|---|---|---|---|
| Exportação principal (`ExportDialog`) | Sim — `LainkaRenderer::renderAll` antes do `buildCommand` | PNG via `renderTextImage` + `textStyleFor` (QFont, fonte do projeto) | `drawtext` do ffmpeg com `fontfile=fontFileForFamily` |
| Segmentos (F3) | Sim — mesmo `work` já trocado de `mediaId` | idem | idem |
| Fila de render (`RenderQueueDialog`) | **Não** — chama `buildCommand` direto (linha54) | PNG | `drawtext` |
| Unificar (`TimelineWidget`, linha413) | **Não** | PNG | `drawtext` |
| Bandas do Mesa no export | Indireto — lê a mídia já trocada no `work` | `textrender` (estilo completo) | não aplicável |

O bake é executado **apenas** em `ExportDialog::startExport`. Os demais
caminhos dependem do filtro de fallback (seção3).

---

##2 · Matriz de cenários — presença do Lainka no produto final

| # | Cenário | Estado atual | Evidência |
|---|---|---|---|
| 1 | Exportação principal, bake concluído | **Presente** — `.mov` trocado no `work` | `ExportDialog.cpp` laço LAINKA |
| 2 | Exportação segmentada (F3), retomada | **Presente** — bake único comum aos segmentos; `janelar` preserva `mediaId` | `Segmentos.cpp` |
| 3 | Bake falha para um clipe (erro pontual) | **Parcial** — clique afetado cai no fallback; demais permanecem; `*error` é global mas o retorno continua | `LainkaRenderer::renderAll` (`continue` após erro) |
| 4 | Fila de render | **Ausente/parcial** — sem bake; só fallback | `RenderQueueDialog.cpp:54` |
| 5 | Unificar | **Ausente/parcial** — sem bake; só fallback | `TimelineWidget.cpp:413` |
| 6 | Texto independente com Lainka, bake ok | **Presente** — bake cobre texto (L6) | `LainkaRenderer.cpp:60-68` |
| 7 | Texto com estilo vazio | **Erro** — "Clipe de texto sem estilo para LAINKA"; cai no fallback | `LainkaRenderer.cpp:62-64` |
| 8 | NativeFx/Aurora (VHS, Game Boy, wave, tv, glow, particles, ghost, interlace, lowRes) sem bake | **Ausente por completo** — `hasFx` =10 efeitos; **0** equivalentes no `buildCommand` | grep:0 ocorrências |
| 9 | Camada do Mesa com clipe Lainka (fila, sem bake) | **Ausente** — `MesaRenderer` não aplica `lainkaApplyFx`/`NativeFx` (grep vazio); depende do `.mov` trocado | `MesaRenderer.cpp` |
| 10 | Lainka + velocity | Presuposto consistente — o bake cobre `-t dur*speed` (`LainkaRenderer.cpp:86-92`); **validar no F4** | construção explícita |
| 11 | Lainka + `speed ≠ 1` | Idem item10 — consistente por construção; **validar no F4** | idem |
| 12 | Texto + Lainka na fila | **Ausente/parcial** — fallback | itens4+6 |

---

##3 · Bake completo vs fallback ffmpeg

**Coberto pelo bake** (`lainkaApplyFx` + `NativeFx::applyFx`):
stop motion/hold, jitter (posição/rotação/escala), flicker, warp,
onion skin, pó, arranhões, posterize, gate, stutter, motion blur,
opacidade, antialias — **e** os dez NativeFx (wave, tv, glow,
flicker nativo, particles, vhs, gb, ghost, interlace, lowRes).

**Coberto pelo fallback do `buildCommand`** (bloco `lainkaEnabled`,
linha1054): stop motion (`fps=`), jitter de posição/rotação/escala
(`crop`/`rotate`/`scale` com `random`), flicker (`eq=brightness` com
`random`), motion blur (`boxblur`), opacidade (`colorchannelmixer`).

**Perdido no fallback:** warp, onion skin, pó, arranhões, posterize,
gate — **e todos os NativeFx/Aurora**. O comentário do próprio
`ExportDialog` declara a limitação ("apenas stop motion, jitter e
flicker").

---

##4 · Texto: mecanismos e perda de fonte

Dois caminhos de texto no `buildCommand`:

1. **Clipe de texto independente** (`v.m == nullptr`): PNG via
   `renderTextImage` → `textrender` → `QFont(fontFamily)`. Consistente
   com o preview. Se `fontFamily` vazio, cai na padrão declarada
   (DejaVu Sans) — comportamento documentado.
2. **Texto anexado a mídia** (`v.m != nullptr`): filtro `drawtext` do
   ffmpeg com `fontfile=fontFileForFamily(st.fontFamily)`
   (`ProjectExporter.cpp:745-790`). **Se `fontFileForFamily` retornar
   vazio, `fontfile` não é emitido e o ffmpeg usa a fonte padrão do
   filtro** — resultado: letra sem a fonte escolhida. Este caminho
   também diverge do preview em métricas (renderização `drawtext` ≠
   `textrender`).

**Resolução de estilo** (`Project::textStyleFor`, `Project.h:1076`):
`textResourceId` → procura em `textResources`; não encontrado → usa
`c.text` (inline). Se o recurso referenciado estiver ausente, o estilo
inline pode estar vazio/default — texto presente, fonte perdida.

**Diagnóstico para o caso observado** (executar no projeto afetado):
1. Identificar o caminho: log contém `drawtext`? (mídia + texto
   anexado) ou o comando usa `pierrot-text-*.png`? (texto independente);
2. Verificar `textResourceId` × `textResources` no arquivo — recurso
   órfão?;
3. Verificar `fontFamily` resolvido — vazio ou nome não disponível no
   sistema (fallback silencioso do Qt/fontconfig);
4. Verificar se há linha `Fallback LAINKA` no log (fallback ativo).

---

##5 · Causa-raiz por sintoma

| Sintoma | Causa-raiz | Classe |
|---|---|---|
| Efeitos Lainka ausentes | bake não executado no caminho (fila/unificar) ou falha do bake → fallback parcial | cobertura |
| Efeitos Aurora ausentes | sem equivalente ffmpeg — só existe via bake | cobertura |
| Mesa sem efeitos (fila) | `MesaRenderer` não aplica efeitos; depende do `.mov` trocado | cobertura |
| Texto sem fonte | `drawtext` sem `fontfile` (fallback silencioso) **ou** resolução de estilo com recurso órfão | estilo |

---

##6 · Opções de solução (levantamento)

| Opção | Descrição | Esforço | Cobertura | Risco |
|---|---|---|---|---|
| **A. Bake just-in-time no `buildCommand`** | Mover o bake para dentro da montagem: clipe com efeito é pré-renderizado ali (memoizado por sessão), todos os caminhos herdam — principal, fila, unificar, segmentos, bandas do Mesa | Médio-alto | **Total** | build mais lento onde há efeito (já é o caso do bake); exige progresso/cancel do callback (item pendente) |
| **B. Fallback ffmpeg completo** | Mapear warp/pó/arranhões/posterize/gate/NativeFx para filtros ffmpeg | Muito alto | Parcial (paridade frágil — matemática diferente do preview) | Divergência preview×export permanente |
| **C. Chamar `renderAll` nos outros caminhos** | Repetir o pré-render na fila e no Unificar | Baixo | Total (3 pontos) | Triplica a lógica de orquestração; A elimina isso |
| **D. Texto sempre em PNG** | Aposentar o `drawtext` de mídia+texto: camada PNG igual ao caminho independente | Baixo | Fonte idêntica ao preview em 100% dos casos | Custo de um input extra por clipe com texto |
| **E. Validação de estilo na carga** | `textResourceId` órfão → materializar inline + registro no log | Baixo | Elimina a perda silenciosa | Nenhum |

**Recomendação:** **A + D + E**. B é descartado (custo alto, paridade
frágil — contraria o requisito preview×export). C é subconjunto de A.

---

##7 · Plano de implementação

1. **Fase1 — bake universal:** extrair o pré-render de
   `ExportDialog::startExport` para uma rotina compartilhada executada
   no início do `buildCommand` (ou imediatamente antes, com memoização
   por projeto+sessão). Fila, Unificar e exportação principal passam a
   produzir o mesmo `.mov`.
2. **Fase2 — texto único:** eliminar o ramo `drawtext` de mídia+texto;
   camada PNG com `textStyleFor` em todos os casos.
3. **Fase3 — validação de estilo:** materialização de recurso órfão.
4. **Fase4 — testes:** matriz da seção2 vira suíte de cenários (cada
   linha = caso de teste; golden no F4).
5. **Fase5 — verificar** `speed ≠ 1` + bake e Lainka + velocity com
   mídia real (itens10/11 da matriz).

---

##8 · Verificações pendentes

- Confirmar, pelo log da exportação observada, qual linha da matriz
  reproduziu (presença de `Fallback LAINKA`, `Clipe de texto sem
  estilo`, ou comando com `drawtext`).
- `eq` do flicker: aceita expressão (`brightness <string>`) —
  confirmação de avaliação por quadro no protocolo do F4.
- Estado atual: nenhuma alteração de código — este documento é
  levantamento; implementação nas fases da seção7.
