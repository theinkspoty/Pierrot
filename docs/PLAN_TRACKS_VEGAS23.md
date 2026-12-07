# Plano de Reformulação Visual das Faixas (Tracks) — Vegas Pro 23 (1:1)

- **Decisão (2026-11-27):** por enquanto apenas o tema **Dark**. Prioridade: melhorar aparência e harmonia geral, não fidelidade pixel-perfeita inicialmente. Eventos/clips **incluídos** no escopo (é o que mais diferencia visualmente). Manter **toggle** "estilo Vegas / clássico (Premiere)" nas configurações como rede de segurança, com default = novo após validação. Temas Light/RidgeRacer/Japan95 e externos ficam em fallback até fase posterior.

---

## 0. Objetivo e não-objetivos

### Objetivo
- Fazer a timeline do Pierrot **indistinguível** da do Vegas Pro 23 em aparência (dark theme padrão), mantendo a funcionalidade existente.
- Centralizar toda a estética das faixas em um único módulo testável, em vez de espalhada em `TimelinePaint*.cpp`.
- Preservar hit-testing (arraste, resize, seleção) alinhado pixel a pixel com o novo desenho.

### Não-objetivos (fora deste plano)
- Refazer o monitor/preview, docks, menus ou diálogos (apenas se necessário para consistência de tema).
- Mudar modelo de dados (`Track`, `Clip`, `TrackGroup`) — só adicionar campos visuais se indispensável.
- Portar funcionalidades Vegas que o Pierrot não tem (ex.: envelopes OFX no track, bus tracks) — só a *aparência* dos que já existem.
- Temas Light/RidgeRacer/Japan95: serão adaptados, mas o alvo de comparação 1:1 é o **dark** do Vegas.

---

## 1. Baseline atual (Pierrot)

### 1.1 Arquitetura de paint
| Arquivo | Responsabilidade |
|---|---|
| `src/ui/timeline/TimelineWidget.h` | constantes de geometria (`kHeaderW=150`, `kRulerH=22`, `kVideoRowH=56`, …), declarações de paint |
| `src/ui/timeline/TimelinePaint.cpp` | fundo de faixas, divisores, loop de tracks, clipes, cut lines, envelopes |
| `src/ui/timeline/TimelinePaintClips.cpp` | `drawClip`, waveform de áudio, thumbs de vídeo, badges, labels |
| `src/ui/timeline/TimelinePaintHeader.cpp` | `drawTrackHeader`, botões M/S/R, lock, VU meter, resize handle |
| `src/ui/timeline/TimelinePaintFx.cpp` | painel de efeitos da faixa de efeitos |
| `src/ui/timeline/TimelinePaintPriv.h` | privados de paint |
| `src/ui/core/Theme.h/.cpp` | `ThemeColors` (~96 tokens semânticos) + 4 temas embutidos |

### 1.2 Estilo atual
> **Nota (2026-12-07):** retrato do estado **na data da escrita**. Desde
> 2026-11-27 a timeline foi **reestilizada para o Vegas** (paleta Vegas,
> sem barra de nome, corpo de clipe paridade Vegas — ver
> `TimelinePaintClips.cpp`); os detalhes abaixo valem como linha de base,
> não como estado atual.
- Estética **Premiere-like**: fundo chapado por faixa, header 150px com controles empilhados, nome em linha separada, VU meter vertical à direita, alça de resize 5px, clipes com canto 2px, faixa de nome no topo do clipe.
- Áudio: corpo sólido na cor do label (estilo Premiere), waveform branca/azulada sobre gradiente.
- Vídeo: corpo `clipBg` do tema, thumbs em slices de 96px, badges de estado no canto superior direito.
- Seleção: borda branca 2px + barra accent de 4px à esquerda.

### 1.3 Dívida técnica relevante
- Comentários e nomes de símbolos assumem Premiere ("estilo Premiere", `kHeaderW` estilo Premiere).
- Geometria de header (`headerBtnRect`, `headerNameRect`, …) e hit-test em `TimelineDrag*.cpp` estão acoplados aos valores atuais; qualquer mudança de layout exige atualizar ambos.
- Cores de clipe/onda hardcoded em `TimelinePaintClips.cpp` (ex.: `QColor(235,245,255,230)` para waveform) em vez de tokens.
- `ThemeColors` não tem tokens específicos de "track color bar", "event border selecionado", "waveform", "collapsed strip".

---

## 2. Referência visual Vegas Pro 23 (a capturar)

> **Referência no repo:** `docs/ref/vegas23/` tem 2 capturas desde o
> `c1b8a0b` (`01_timeline_astronaut`, `02_timeline_audio_highlight`); as
> demais da lista abaixo continuam a coletar. Medir contra a lista exata:

### 2.1 Screenshots necessários (salvar em `docs/ref/vegas23/`)
1. `01_timeline_overview_dark.png` — visão geral, dark theme, ~5 tracks vídeo + 3 áudio, zoom médio.
2. `02_track_header_video_full.png` — header de vídeo em altura padrão (full).
3. `03_track_header_video_minimal.png` — header após arrastar borda para a esquerda (só número + ⋮).
4. `04_track_header_audio_full.png` — header de áudio full (M/S/Arm, fader, pan).
5. `05_track_collapsed.png` — faixa recolhida (tira única).
6. `06_video_events.png` — clipes de vídeo com thumbs, selecionados e não.
7. `07_audio_events.png` — clipes de áudio com waveform, selecionados e não, swap de cores.
8. `08_selection_marquee.png` — marquee + seleção múltipla.
9. `09_hover_resize.png` — hover em borda de clipe / resize.
10. `10_track_colors.png` — menu "Track Display Color" e aplicação da cor no header/evento.
11. `11_recording_track.png` — faixa de gravação com "Record Take".
12. `12_bus_track.png` — audio bus track.

### 2.2 Métricas a extrair (tabela a preencher)
| Métrica | Vegas 23 (px/cor) | Pierrot atual | Ação |
|---|---|---|---|
| Largura do track list (header) padrão | ? | 150 | ajustar |
| Largura mínima do header (só número+⋮) | ? | ~30 | ajustar |
| Altura padrão track vídeo | ? | 56 | ajustar |
| Altura padrão track áudio | ? | 56 | ajustar |
| Altura recolhida | ? | 24 | ajustar |
| Altura da régua | ? | 22 | ajustar |
| Borda do evento (raio) | ? | 2 | ajustar |
| Espaçamento evento↔faixa (top/bottom) | ? | 4 | ajustar |
| Tamanho de ícone de botão do header | ? | 14–18 | ajustar |
| Fonte/nome track (família, pt, peso) | ? | 8.5 bold | ajustar |
| Fonte/nome evento | ? | 8.5 | ajustar |
| Cor de fundo da track (dark) | ? | `trackBg` | token |
| Cor da "track color bar" (faixa vertical no header) | ? | (não existe) | novo token |
| Cor de evento vídeo não selecionado | ? | `clipBg` | token |
| Cor de evento áudio (fundo vs waveform) | ? | gradiente hue | token |
| Cor de seleção de evento | ? | branco 2px | token |
| Cor de hover | ? | (não existe) | novo token |
| Cor de divisor entre tracks | ? | `trackBorder` | token |
| Estilo de waveform (preenchida/linha, cor) | ? | preenchida branca | token |
| Thumbnails: slices ou contínuo? | ? | slices 96px | ajustar |
| Badges: existem? formato? | ? | caixas 7pt | ajustar |

### 2.3 Paleta Vegas dark (a extrair com conta-gotas)
A ser preenchida com hex. Categorias: window, timeline bg, track bg, track color bar, header bg, event bg (video/audio), event border, event border selected, text, muted text, playhead, selection, hover, waveform fill/stroke, thumb overlay.

> **Ação para o usuário:** fornecer as 12 screenshots (ou permitir que eu capture via VM/sandbox? não tenho Vegas). Sem isso, o plano segue com placeholders e a implementação terá de ser iterada com screenshots do usuário.

---

## 3. Arquitetura alvo

### 3.1 Novo módulo `src/ui/timeline/track/`
```
track/
  TrackTokens.h          // constantes Vegas (geometria + cores semânticas)
  TrackGeometry.h/.cpp   // rowY, trackH, header rects, hit-test rects (única fonte)
  TrackHeaderPainter.h/.cpp
  TrackRowPainter.h/.cpp  // fundo de faixa, divisor, seleção, hover
  VideoEventPainter.h/.cpp
  AudioEventPainter.h/.cpp
  TrackHitTest.h/.cpp     // hit regions: header buttons, resize, body
```
- `TimelinePaint.cpp` vira orquestrador fino: chama os painters na ordem certa.
- `TimelineDrag*.cpp` passa a usar `TrackGeometry`/`TrackHitTest` em vez de recalcular rects.

### 3.2 Tokens de tema
Adicionar a `ThemeColors` (ou criar `TrackTheme` separado) campos Vegas-específicos:
- `vegasTrackColorBar`, `vegasEventBgVideo`, `vegasEventBgAudio`, `vegasEventBorder`, `vegasEventBorderSelected`, `vegasEventHover`, `vegasWaveformFill`, `vegasWaveformStroke`, `vegasTrackSelectedTint`, `vegasCollapsedStripBg`, `vegasHeaderButtonBg`, `vegasHeaderButtonActive`.
- Manter compatibilidade: temas existentes herdam valores default derivados dos tokens atuais (fallback), para não quebrar Light/RidgeRacer/Japan95.

### 3.3 Geometria
- Renomear/criar constantes `kVegas*` em `TrackTokens.h`, com valores iniciais = atuais e ajuste após medição.
- `TrackGeometry` centraliza: `headerWidth(state)`, `rowHeight(track)`, `rowY(...)`, `eventRect(...)`, `headerButtonRect(slot, collapsed)`. Elimina duplicação entre paint e drag.

### 3.4 Cache
- Manter `m_clipPix` (epoch-based) para thumbs/waveform; bumpar epoch na troca de estilo para invalidar cache antigo.
- Adicionar cache de header? (baixo custo; não necessário na Fase 1).

---

## 4. Fases de execução

### Fase 0 — Coleta de referência (1–2 dias)
**Entregáveis:** pasta `docs/ref/vegas23/` com as 12 screenshots + tabela de métricas preenchida + paleta hex.  
**Bloqueio:** depende do usuário. Sem isso, Fase 1 usa placeholders (valores atuais) e itera depois.

### Fase 1 — Fundação e tokens (2–3 dias)
- Criar `TrackTokens.h`, `TrackGeometry` (refator, sem mudança visual).
- Adicionar tokens Vegas a `ThemeColors` + fallback nos 4 temas.
- Bumpar `m_clipEpoch` strategy? Apenas preparar.
- **Critério:** compila, testes existentes passam, aparência idêntica à atual (refactor puro).

### Fase 2 — Chrome da faixa (fundo, divisor, seleção, hover) (2 dias)
- `TrackRowPainter`: fundo por faixa, divisor, barra de seleção, hover highlight, collapsed strip.
- Remover zebrado/listras se Vegas não as tem (a confirmar).
- **Critério:** faixas visualmente Vegas-like em fundo/divisor/seleção; hit-test intacto.

### Fase 3 — Header Vegas (3–5 dias)
- Reescrever `TrackHeaderPainter` com layout Vegas: track color bar vertical, número, nome, botões compactos (⋮ menu "More" como no Vegas), M/S/Arm (áudio), fader/pan (se Vegas tiver), lock, output toggle, resize handle.
- Implementar estados full/minimal/collapsed conforme Vegas.
- Atualizar `TrackHitTest` e `TimelineDrag*` para novos rects.
- **Critério:** header indistinguível do Vegas em full e minimal; todos os botões clicáveis.

### Fase 4 — Eventos de vídeo (3–4 dias)
- `VideoEventPainter`: fundo, borda, seleção, thumbs (contínuo ou slices conforme referência), fade corners, badges, label bar no topo, opacity handle.
- Alinhar hit-test de resize/trim.
- **Critério:** eventos de vídeo 1:1 com screenshot.

### Fase 5 — Eventos de áudio (3–4 dias)
- `AudioEventPainter`: fundo na cor da faixa, waveform (preenchida/linha conforme referência), swap de cores (option Vegas), seleção, handles de resize, crossfade ramps.
- **Critério:** waveform idêntica ao Vegas.

### Fase 6 — Estados e micro-interações (2 dias)
- Hover states, drag feedback, marquee, playhead sobre faixa, track selected highlight, muted/solo visual, locked, hidden (output off), collapsed.
- **Critério:** todos os estados do checklist 2.2 reproduzidos.

### Fase 7 — Temas e settings (1–2 dias)
- Adaptar Light/RidgeRacer/Japan95 + temas externos (`.pierrot-theme`) aos novos tokens (fallback).
- Settings: opção "estilo de faixa" (Vegas/Premiere) se quisermos rollout gradual — **recomendado** para segurança.
- **Critério:** nenhum tema quebra; troca de tema ao vivo atualiza faixas.

### Fase 8 — Testes e regressão (2–3 dias)
- Testes unitários de `TrackGeometry` (rects, hit-test) — novos.
- Testes visuais: golden screenshots comparados com referência Vegas (manual + talvez `QTest` com `QPixmap` diff).
- Performance: medir repaint em timeline com 100 tracks/clips; garantir ≤ baseline + 10%.
- **Critério:** sem regressão funcional; suite existente verde.

### Fase 9 — Rollout (1 dia)
- Flag em Settings: "Aparência de faixas: Vegas Pro 23 (novo) / Clássico (Premiere)".
- Default = novo após validação.
- Documentar em `CHANGELOG.md` e `FEATURES.md`.

### Fase 10 — Limpeza (1 dia)
- Remover código morto do estilo Premiere se flag desativada permanentemente (decisão futura).
- Atualizar comentários "estilo Premiere" → "estilo Vegas".

---

## 5. Mapeamento de arquivos (antigo → novo)

> **Nota (2026-12-07): NÃO ADOtado** — o trabalho de estilo seguiu
> *in-place* nos arquivos atuais (`TimelinePaint*.cpp`); nenhum
> `*Painter.cpp`/`TrackTokens.h` foi criado. A tabela fica como registro da
> intenção original, não como pendência.

| Antigo | Novo / ação |
|---|---|
| `TimelinePaint.cpp` (fundo de faixas) | `TrackRowPainter.cpp` |
| `TimelinePaintHeader.cpp` | `TrackHeaderPainter.cpp` (reescrita) |
| `TimelinePaintClips.cpp` (drawClip) | `VideoEventPainter.cpp` + `AudioEventPainter.cpp` |
| `TimelineWidget.h` (constantes) | `TrackTokens.h` (migrar gradualmente) |
| `TimelineDrag*.cpp` (rects) | usar `TrackGeometry`/`TrackHitTest` |
| `Theme.h` | + tokens Vegas |
| `SettingsDialog` | + opção de estilo de faixa |

---

## 6. Riscos e mitigação

1. **Hit-test desalinhado após mudança de layout** → mitigação: `TrackGeometry` única fonte, testes unitários de rects, revisão cruzada paint↔drag.
2. **Performance de repaint** (gradientes/antialias por evento) → mitigar com cache de pixmap por evento e `QPainter::setRenderHint` seletivo; medir.
3. **Temas externos quebrados** → fallback para tokens derivados; documentar novas chaves em `.pierrot-theme`.
4. **Escopo creep** (tentar portar funcionalidade Vegas) → manter fora de escopo; revisar PRs por fase.
5. **Falta de referência visual** → bloquear Fase 2 até screenshots; usar flag para rollout seguro.

---

## 7. Critérios de aceitação "1:1"

Checklist final (validado com screenshots lado a lado):
- [ ] Visão geral da timeline indistinguível do Vegas 23 dark em zoom médio.
- [ ] Header full/minimal/collapsed idênticos (botões, posições, tamanhos).
- [ ] Track color bar presente e correto.
- [ ] Eventos de vídeo: borda, seleção, thumbs, label bar, badges.
- [ ] Eventos de áudio: fundo, waveform, seleção, handles.
- [ ] Estados: hover, drag, marquee, collapsed, locked, muted/solo, hidden, record.
- [ ] Divisores e fundos corretos.
- [ ] Playhead e régua não afetados (fora de escopo, mas sem regressão).
- [ ] Todos os temas funcionam.
- [ ] Hit-test 100% (nenhum clique "no vazio").
- [ ] Performance dentro do baseline.
- [ ] Suite de testes verde.

---

## 8. Estimativa de esforço
- Total: **~20–28 dias-pessoa** (1 dev), distribuídos conforme fases.
- Caminho crítico: Fase 0 (referência) → Fase 3 (header) → Fase 4/5 (eventos).

---

## 9. Questões em aberto (perguntar ao usuário)

1. Você tem screenshots do Vegas Pro 23 para fornecer (pasta `docs/ref/vegas23/`), ou quer que o plano seja genérico até você anexar?
2. O alvo é **só dark** do Vegas, ou também os temas claros do Vegas? (Vegas tem dark e light.)
3. Quer manter um **toggle** "estilo Vegas / clássico (Premiere)" nas configurações, ou substituir de vez?
4. "Faixas" inclui os **clips/eventos** sobre elas, ou só o chrome da faixa (fundo + header)? (Recomendo incluir eventos, pois é o que mais diferencia visualmente.)
5. Há prioridade de plataforma/tema para validar primeiro?

---

## 11. Implementação em andamento (branch `feature/vegas-tracks-visual`)

Mudanças já aplicadas (sem mudança de layout/hit-test):
- `Theme.cpp` (dark): seleção de clipe agora dourada (`0xFFD040`) em vez de branca.
- `TimelineWidget.h`: altura mínima de faixa recolhida 18px (era 24) para tira mais fina estilo Vegas.
- `TimelinePaintHeader.cpp`: barra de cor vertical (3px) à esquerda do header (full e collapsed) na cor efetiva da faixa; nome da faixa prefixado com número (`N  nome`).
- `TimelinePaintClips.cpp`: waveform de áudio agora branca (maior contraste sobre fundo colorido).

- `TimelinePaintClips.cpp` (2026-11-27): paridade Vegas dos eventos de áudio, medida pixel a pixel em `docs/ref/vegas23/` (corpo `#28643c`, onda `#50c878` p/ verde):
  - corpo chapado no tom **escuro** da cor da faixa (HSL L=0.275), waveform no tom **claro** (L=0.55 +0.10 saturação) — sem gradiente, sem sombra, sem linha central (o "fundo neutro escuro" anterior estava errado vs referência);
  - sem barra de nome no áudio (paridade Vegas): nome aparece só no hover; badges (FX/MC/velocidade) movidos para a base direita, como o `fx ...` do Vegas; ícone de áudio no label removido;
  - seleção: borda dourada do tema (`clipBorderSelect`) — o override branco do `drawClip` foi removido (afeta vídeo também, como decidido no Tema dark); cantos brancos de seleção removidos;
  - cache do waveform deixou de variar com seleção (bug latente: a chave `ClipVisKey` não tinha `sel`, então o fundo por seleção nunca atualizava);
  - **onda densa estilo Vegas** (2026-11-27): `FFmpegDecoder::audioPeaks` jogava o min/máx do frame inteiro (~23 ms) num bucket só e zerava os vizinhos — a onda saía como penteira de barras. Agora é `frameBuckets` (min/máx por amostra→bucket) e o polígono do fill fecha envelope de cima + debaixo (o fill antigo só tracejava o topo). Magic do cache de peaks bumpado `PKS1`→`PKS2` para regenerar caches antigos; teste `tst_decoder_api::audioPeaksCoverEveryBucket` cobre a regressão (velho: buraco 23 buckets/4% de energia; novo: 0/100%).

Próximos passos ~~(2026-11-27)~~ **executados desde então**: onda densa
(`frameBuckets`, 2026-11-27, ver CHANGELOG 0.8), thumbs contínuos e badges
base direita no estilo Vegas. Em aberto: collapsed strip paridade 1:1 e
header compacto contra a referência de `docs/ref/vegas23/`.
