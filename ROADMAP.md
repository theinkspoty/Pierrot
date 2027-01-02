# Roadmap — rumo ao nível Vegas

Plano vivo para levar o Pierrot de editor alpha a um NLE profissional no Linux.
Marcamos `[x]` (feito) / `[~]` (parcial) / `[ ]` (não feito).

> Restrição central: **dois caminhos de render andam juntos.** Preview (CPU,
> `QPainter`/`QImage`) e export (`ffmpeg` + `filter_complex`). Toda feature nova
> exige os dois lados — ou o preview mostra algo que o export não reproduz.

> **Release:** a **v0.9.1 alpha** saiu em **2027-01-02** —65 commits desde o
> v0.9.0alpha (Text Animator estilo AE/Motion, correções de regressão,
> Express/OFX Fase 0, dock Fundos, relink, sons de interface). Detalhe em
> `CHANGELOG.md`. **Pendências da v0.9.2** (C1+A7, Fases 1–3 do Express,
> Blur do Text Animator, Lainka Linux, teste de corte a60fps) em
> `Arquivos/Plano-Atual.md` → *Planejado pra v0.9.2*.

---

## Fase 0 — Fundação (estabilidade e confiança)

- [x] **Suíte de testes** — round-trip `.Blanc`, keyframes, gerador do comando
  ffmpeg, `tst_export_pipeline` (roda o ffmpeg de verdade e compara com o
  preview), EDL, conform de áudio, CrashReporter. `ctest` verde.
- [x] **CI** — GitHub Actions com build Qt6 + `ctest`, job de sanitizers via
  `-DPIERROT_SANITIZE=ON` (fonte única com o local), `-Wall -Wextra` no build e
  AppImage publicado como artefato (com versão tirada de `src/version.h`).
  Job Qt5 removido (o código não compila com Qt5; estava verde-por-mentira).
- [~] **Endurecimento de crash** — `FFmpegDecoder` quase todo serializado, LRU
  com sufixo `Locked`, `CrashReporter` com inventário de threads e testes
  (`tst_crashreporter`). Falta: reduzir os SIGSEGV reais (asan/ubsan em CI).
- [ ] **Projetos grandes** — carregar/salvar com progresso sem travar a UI
  (`toJson`/`fromJson` hoje síncronos).

## Fase 1 — Performance (o "não trava" de verdade)

- [~] **Proxy files** — geração automática em background para fontes **≥1920 px**
  (limiar alterado de 2560→1920 em 2026-12-07: com 2560, bibliotecas só
  1080p nunca geravam proxy; `ProxyManager`, ver §4 "Proxy workflow");
  indicador na statusBar com aviso de conclusão; **falta**: toggle por faixa
  (`Track::proxyPreview`), perfil editável e proxy in-process.
- [x] **Cache de render** — quadro composto cacheado por timestamp no
  `MesaRenderer` (LRU 8 quadros), invalidação via `Project::revision`.
- [~] **Decode multi-thread** — `warmTracks()` decodifica as faixas em
  paralelo (ver §4); **FEITO o decode paralelo do preview**: sistema
  magnético com **N bobinas** `preview-layers-0..9` (`PIERROT_LAYER_COILS`
  1–10, padrão 2) para camadas inferiores em paralelo com o topo + pool
  global de decoders. Falta apenas consolidar (unificação já feita;
  ver `archive/Relatorio-Estudo-Decodificacao.md`).
- [ ] **Smart render** — re-exportar trechos intactos com `stream copy`
  (importante para cortes simples).

## Fase 2 — Edição (o "corpo" do Vegas)

- [ ] **Máscaras animadas** — `Clip::masks` + keyframes bezier; preview por
  `QPainterPath`, export via `mask`/`crop`/`geq`. Aceite: paridade.
- [ ] **Track Motion** — transform na faixa inteira (reaproveitar o transform
  por camada que a Mesa já faz).
- [x] **Velocity envelopes** — `kfSpeed`/`clipSrcTime`, paridade preview↔export
  via `renderVelocitySequence`. Pendências: UI da curva no clipe, áudio/OFX com
  envelope.
- [x] **Multicâmera** — `isMulticam` + `kfAngle`, teclas 1..N, preview/export
  expandidos por ângulo. Pendências: sync por áudio, grade de ângulos.
- [ ] **Timeline aninhada** — projeto como mídia dentro de outro.

## Fase 3 — Áudio (motor forte do Vegas)

- [x] **Automação gravável** — gravação em tempo real de `kfVolume`/`kfPan`
  (mixer sincronizado, modos Touch/Write/Latch); preview e export já consumiam
  os envelopes. Pendências: editar/exibir a curva na timeline, keyframe de
  retorno no Touch.
- [ ] **LUFS + normalização** — loudness meters (`ScopeWidget`) + `loudnorm` no
  export.
- [ ] **Mais efeitos por faixa** — compressor, de-esser, limiter (ffmpeg já tem
  `acompressor`/`alimiter`).
- [ ] **VST/CLAP (adiado)** — host via JACK/PipeWire, não plugar direto.
- [~] **Catálogo OFX/frei0r** — host frei0r implementado (scan de paths + pilha
  `Clip::frei0rFx` + preview e export). Pendências: empacotar plugins no
  AppImage, UI de caminhos em Configurações, teste de paridade.

## Fase 4 — Fluxo profissional e ecossistema

- [ ] **EDL/XML/AAF import/export** — EDL e FCPXML primeiro, AAF/OMF por último.
- [ ] **Monitor externo (Decklink)** + **entrada SDI/NDI**.
- [ ] **Scripting/automação** — bindings Lua/Python expondo o `Project`.
- [ ] **Docs + comunidade** — tutorial, guia de plugins, página de presets.

## Ordem de ataque sugerida

1. Fase 0 (testes + CI). 2. Máscaras + velocity envelopes. 3. Proxy + cache.
4. Automação gravável. 5. Multicâmera + track motion. 6. Resto conforme demanda.

> Regra de ouro: nenhuma feature entra sem teste no Fase 0 e sem paridade
> preview↔export.

---

## Contra-check Kdenlive (foco decidido em 2026-09-22)

O Pierrot não compete em feature count: compete em **não perder trabalho**.

### Núcleo de foco (o mínimo que muda o jogo, antes de feature nova)

- [x] **Backup rotativo do `.Blanc`** — `~/Pierrot/backups/`, N=10, em todo
  save/autosave (`MainWindow::makeBackupCopy`).
- [x] **Tela de "mídia faltando" + relink** — listar arquivos sumidos,
  re-apontar em lote e **remover do projeto** o que não se quer mais (mídia
  + os clipes que a usam) — `MissingMediaDialog`, abre na abertura do
  projeto.
- [x] **Teste real de render/export** — `tst_export_pipeline` roda o ffmpeg de
  verdade, extrai quadro e compara com `generatorFrame()`.
- [x] **CI GitHub Actions** — build Qt6 + `ctest`, sanitizers e AppImage como
  artefato (ver Fase 0).
- [~] **Save/load assíncrono** — save assíncrono OK (ver §4); **load** ainda
  é síncrono na UI thread (ver Kernel P2).

### Gaps de feature

- **Alta:** proxy workflow, decode multi-thread por faixa, smart render, track
  motion, máscaras animadas.
- **Média:** LUTs 3D, transições por luma-mask, normalização + limiter, freeze
  frame, color tags, lock/hide de faixa, duplicar clipe, áudio scrub.
- **Baixa/cara (só depois):** multicâmera (sync por áudio/timecode), timeline
  aninhada, AAF/OMF, scripting Lua/Python, SDI/NDI, titler, macOS.

---

# Foco geral do Pierrot 2026 (plano vivo)

"Não perder trabalho" e "não travar" primeiro; features em segundo;
profissional/ecossistema em terceiro.

## 1. Confiança do código (QA, CI e ferramentas)

- [x] **CI GitHub Actions** — build Qt6 + `ctest`, sanitizers (asan+ubsan via
  `-DPIERROT_SANITIZE=ON`), AppImage como artefato e `-Wall -Wextra` no build.
  Falta: medir cobertura no CI.
- [ ] **`-Wall -Wextra`** no default; aspirar `-Werror` só no CI (no CI já
  avisa; o `-Werror` espera zerar os ~80 warnings atuais).
- [ ] **`.clang-format` + `.clang-tidy`** — rodar format-diff no CI sem
  religar o codebase de uma vez.
- [ ] **Cobertura do kernel `colombina` >50%** — gcov/lcov no CI; medido 15,0%
  em 2026-09-29. Buracos: `MesaRenderer` 0%, `ProxyManager` 0%,
  `FFmpegDecoder` 2,3%.
- [ ] **Fuzz do parser `.Blanc`** — corpus de JSONs malformados não pode
  crashar nem travar (limites de recursão/tamanho).
- [x] **Regressão de crash** — `tst_crashreporter` (fork + SIGSEGV real)
  preservou dois bugs que só aparecem com crash de verdade.
- [ ] **Benchmark no CI** — `Bench --bench/--stress` com limite de tempo por
  execução.

## 2. Robustez do projeto (`.Blanc` e mídia)

- [x] **Escrita atômica no save** — `QSaveFile` (temp + fsync + rename) já.
- [x] **Versionamento de schema** — `format_version`/`schemaVersion`
  gravado no `.Blanc`; abrir versão mais nova avisa em vez de
  desserializar errado (ver §Kernel P0).
- [ ] **Migração `.ovp` → `.Blanc`** com backup do original antes de converter.
- [ ] **Recuperação por backup** — se o `.Blanc` não parsear, oferecer o backup
  rotativo mais recente.
- [x] **Tela "mídia faltando" + relink** (ver "Núcleo de foco"; canônico
  ali).
- [ ] **Limite de RAM em 4K** — auditoria dos buffers do
  `FrameWorker`/`MediaCache` (pendência original: nota de auditoria antiga,
  já arquivada).

## 3. Crashes e recuperação

- [x] **Backup rotativo do `.Blanc`** — ver "Núcleo de foco" acima.
- [ ] **Auto-recovery pós-crash** — CrashReporter grava o caminho do `.Blanc`
  ativo; perguntar "restaurar sessão?" na próxima abertura.
- [ ] **Stack de threads secundárias** no relatório de crash.
- [ ] **Save de emergência** no handler — tentar `toJson` antes de abortar.
- [ ] **Watchdog de export** — filho do ffmpeg morreu/timeout → abortar limpo e
  avisar (nunca deixar `.tmp` como resultado).

## 4. Performance

- [x] **Save assíncrono** — snapshot na UI thread, gravação + backup num worker
  `QtConcurrent`; save em voo enfileirado; `closeEvent` espera o worker.
- [x] **Proxy workflow** — geração sob demanda no import (≥1920 → H.264 leve),
  preferência `useProxies` serializada; indicador de fila com aviso de
  conclusão; export sempre usa o original.
- [ ] **Toggle proxy/original por faixa** — `Track::proxyPreview` + toggle no
  header (adiado, escolha de escopo).
- [x] **Decode multi-thread por faixa** — `warmTracks()` decodifica as faixas em
  paralelo e aquece o cache antes do paint.
- [x] **Thumbnail cache em disco** — `~/.cache/pierrot/thumbs`, hash por
  mtime+size, poda ~4096; reabrir projeto não regenera do zero.
- [ ] **Métrica de abertura** — template que mede tempo de abrir/salvar um
  projeto 4K sintético.

## 4.5. Backlog kernel (resumo — detalhe na seção "Kernel P0–P6")

- [x] **Versionamento de schema** (ver 2) — `schemaVersion` no `.Blanc`.
- [x] **Indexação O(1) por id** (2026-11-27, `c1b8a0b`) — `QHash`
  `m_mediaIndex`/`m_mesaIndex` no lugar das varreduras lineares
  `findMedia`/`findMesa`/`findMesaForTrack`.
- [ ] **Load `.Blanc` assíncrono e defensivo** — `fromJson` na UI thread;
  juntar com o fuzz do parser.
- [ ] **GPU na composição** — `MesaRenderer` 100% CPU.
- [ ] **Smart render** — `stream copy` no export (ver Fase 1; item duplicado
  ali é o canônico).
- [x] **Sanitizers no CI** — job via `-DPIERROT_SANITIZE=ON` (asan+ubsan);
  `-Wall -Wextra` no build do CI. **Falta**: sanitizers/warnings no build
  default e cobertura >50% (15,0% em 2026-09-29).

## 5. Feature gaps do Kdenlive

Complemento já priorizado na seção "Contra-check Kdenlive" acima. Nada disso
entra antes do bloco 1–4.

## 6. Documentação, lançamento e comunidade

- [x] **CHANGELOG.md** + nota de versão em cada tag — existe e é mantido
  (seções 0.6 / 0.7 / 0.7.1 / 0.8).
- [ ] **Template de issue** (bug report) — distro, Qt, ffmpeg, steps,
  `~/Pierrot-crash-*.txt`.
- [ ] **CONTRIBUTING.md** — build, testes, `--bench` e a regra preview↔export.
- [ ] **Guia de plugin OFX** — mínimo para terceiros.
- [ ] **AppImage na Release** com `UPDATE_INFORMATION`.
- [ ] **Critérios explícitos de v1.0 "estável"** — 1–4 verdes no CI, 0 crash
  conhecido sem fix, abertura 4K < meta, save nunca trunca.

## 7. Interface 0.7 — painéis, workspaces e densidade (2026-09-28)

O que já existe (bom, não redesenhar): 12 docks, layout persistido com
`kLayoutVersion` + `saneLayoutArray()`, abas em pilhas, menu Exibir, 89 tokens
de cor, `setDockLocked`.

- [ ] **Desempilhar Mixer / Histórico / Analisadores** — bug real: os três
  encadeiam numa pilha de 3 abas em ~100 px. Mixer e Analisadores em pilhas
  separadas, Histórico escondido.
- [ ] **Registry de painéis** — `PanelDef { id, title, factory, defaultArea,
  tabGroup }` + laço; adicionar painel vira 1 linha.
- [x] **Workspaces** — `saveState()` já serializa tudo; workspace = `QByteArray`
  sob um nome + `QComboBox`. Presets: Padrão/Edição/Áudio/Composição/Efeitos.
  Cuidado: bump em `kLayoutVersion` ao mudar o layout padrão.
- [ ] **Agrupamento do menu Exibir** por região (`QActionGroup` + checkboxes).
- [ ] **Larguras iniciais das colunas** — `resizeDocks()` por workspace.
- [x] **`setTabPosition` por área** — `setTabPositionsUp()` (MainWindowDocks)
  + `TechnicalWindow` em `North` — stacks verticais (padrão AE/Premiere).
- [x] **Densidade** — fontes/paddings justos no QSS.
- [x] **Escuro em 3 níveis** — `canvasBg` < `timelineBg` < painéis.
- [x] **Documentar a Mesa no FEATURES.md**.

### 7.1 Réplica estrutural do Premiere

| # | Passo | Risco | Status |
|---|-------|-------|--------|
| 1 | Preview sai do centro e vira dock | Alto | **Revertido** — preview continua `setCentralWidget` (decisão; destrava 2–5) |
| 2 | Source ao lado do Program | Médio | ✅ dock `SourceMonitorWidget` (In/Out, Insert/Overwrite) |
| 3 | Inspector vira dock | Baixo | ✅ `propsDock` |
| 4 | Header de faixa estilo Premiere | Baixo | ✅ (7.3) |
| 5 | Controles inline de áudio na timeline | Médio | ⚠️ M/S/R + VU no header; mixer segue dock |

### 7.2 Program Monitor (réplica)

✅ Transporte no monitor (◀▶ play/loop, `stepFrame`), cluster direito (margens,
resolução, zoom, fullscreen), rótulo `Program:`, timecode flutuante, barra de
transporte inferior removida, paleta de ferramentas vertical docável
(`toolsDock`).

### 7.3 Header de faixa (réplica)

✅ Refeito no layout Premiere CC: botões de controles no topo (seta, ◀◆▶, sync,
olho/falante, M/S/R), nome + cadeado abaixo, VU meter vertical no áudio,
renomear inline, geometria centralizada `header*Rect`, cores fiéis (#2B2B2B,
M/S em azul).

### 7.4 Corpo da faixa (áudio/vídeo)

✅ Fundo chapado sem zebrado, faixa de nome clara no topo do clipe (tint), onda
em tom claro, volume da faixa atrás de **Shift+V** (como Premiere), seleção
`#2A303E` nos três tipos de faixa.

---

## Pendências de bugfix / feature (2026-09-28, auditado em 2026-09-29)

### Bugs

- [x] **Faixa de gravação não pode ser removida** — corrigido: menu de contexto
  da faixa de gravação → "Excluir faixa de gravação" (`removeRecordingTrack`).
- [x] **Ctrl+Z undo excessivo** — corrigido: o dedup `back() == snap` em
  `pushUndo()` só se aplica no topo da pilha. Antes, depois de um undo/redo o
  pré-estado da nova edição coincidia com o topo e o push era engolido — o
  Ctrl+Z seguinte apagava 2 ações de uma vez.
- [ ] **Bug dock no hover** — diagnóstico: não é `restoreState`; é
  `QMainWindow::AnimatedDocks` + `AllowNestedDocks`. Decisão de produto
  (layout Premiere), não bug.
- [ ] **Fallback de áudio duplicado (Rust vs C++)** — DSP em duas
  implementações e o build padrão usa o C++ (`PIERROT_ENABLE_RUST` OFF).
  Proposta: extrair `AudioFxFallback` + `tst_audiofx_parity` no mesmo buffer.
- [ ] **Selecionador de área sobre o cabeçalho** — gatilho é o scroll
  horizontal: `xToTime()` sem clamp antes de `kHeaderW`. Correção de 1 linha
  (`.intersected()`).
- [x] **Save de janelas dockáveis** — layout persistido + validado
  (`saneLayoutArray`), autosave 500 ms, workspaces nomeados.
- [x] **`m_playing` começava `true`** — o motor acreditava estar tocando com o
  timer parado: o 1º Espaço caía no ramo "parar" (o 2º é que dava play) e o
  monitor externo abria em estado de play. Agora `false` por default
  (`PlaybackEngine.h`).
- [x] **Abrir/criar projeto não mexia no preview** — `PreviewWidget::setProject`
  só rodava na construção da janela (`MainWindow.cpp:221`), então o play, a
  agulha e os caches ficavam do projeto anterior (agulha além da duração nova =
  "Sem clipe"). `newProject()`/`openProjectFile()` agora chamam
  `setProject` + `setPlayhead(0.0)`; rótulo "Program: <nome>" atualizado no
  `refreshView()`.
- [x] **Presets com acento não aplicavam** — `applyPreset` comparava
  `QString == QLatin1String` (UTF-8 vs Latin-1): nomes como "Pop Elástico"
  nunca casavam e o clique era silenciosamente ignorado. `QString::fromUtf8`
  nos dois lados.
- [x] **Interpolação inerte nos presets** — a interp do segmento mora na1ª
  key (a última é ignorada): "Giro 360" saía linear; e os laços perdiam a
  interp do1º ciclo para `upsertKeyframe` (Wiggle retinho, Flicker com fade).
  `setKf` substitui a key duplicada inteira.
- [x] **Ripple delete dessincronizava AV** — o fechamento do vão era por
  faixa: excluir um clipe **sem áudio** deixava `removed` vazio na pista de
  áudio e os pares dos clipes seguintes ficavam para trás (vídeo puxado, som
  parado). Intervalos agora são a união global e o deslocamento vale em todas
  as faixas. `rippleTrimLeft/Right` (ferramenta B) corrigidos igualmente +
  par vinculado (grupo) ajustado; snapshot de rollback alargado.

### Timeline

- [x] **Keyframes de áudio ocultos por padrão** — `m_showVolLines` false,
  `Shift+V` liga/desliga.
- [x] **M = marcador na timeline** — `M` adiciona marcador; comentário (futuro)
  será `Ctrl+Alt+M`.
- [ ] **Clip resize/move responsivo** — `m_clipPix` recria o pixmap a cada
  frame (`TimelinePaint.cpp:1000-1004`).
- [x] **Mover keyframes horizontal no editor de curvas** — funciona (falta a
  fluência do texto original).

### UI / Layout

- [ ] **Preview responsivo** — `PancropWidget` não tem `resizeEvent`
  (origem do PanCrop não se ajustar).
- [ ] **Barra de ferramentas com scroll** ⚠️ parcial — QToolBar vertical 46px;
  sem código de overflow próprio.
- [ ] **Tamanho mínimo do Media Pool** ⚠️ sem `setMinimumWidth`.
- [x] **Detector de rolagem automática** — edges 16/32 (literais mágicos a
  nomear).
- [x] **Mixer de áudio estilo Premiere** — fader vertical, VU + peak 1500 ms,
  pan rotativo, mute/solo, dB↔linear, strip master. ⚠️ Falta bus send/aux, pan
  law selecionável, leitura numérica de pan.
- [ ] **Sistema de volume** ⚠️ parcial — falta normalização por faixa/master,
  limiter/compressor/gate, leitura em dBFS, pan law selecionável.

### Features

- [x] **Exportação de GIF transparente** — opção "Fundo transparente" no diálogo
  de exportação (só GIF): fundo nasce `rgba` com alfa 0 e a paleta reserva a
  transparência (`palettegen=reserve_transparent` + `paletteuse=alpha_threshold`).
- [ ] **PNG transparente otimizado** — sem cache/lazy decode de PNG com alpha.
- [x] **Auto Track** — criação automática de faixas ao soltar clipe em área
  vazia (`findFreeTrack`, 3 níveis).
- [ ] **Clip composto / Mesa** ⚠️ parcial — a Mesa existe, mas não é nested
  sequence: não há um "clipe Mesa" movível/cortável na timeline.
- [x] **Multicâmera** — ver Fase 2.
- [x] **Reverb melhorado** — 4 comb + 2 allpass. ⚠️ Sem IR, wet mono;
  duplicado Rust/C++.
- [ ] **EQ com gráfico editável** — 3 bandas de Q fixo ajustáveis só por número;
  sem curva de resposta. ⚠️ Duplicado Rust/C++.
- [ ] **Motion blur profissional** ⚠️ parcial — só na Mesa; clipes normais viram
  `boxblur` no export. Faltam shutter em graus e detecção de velocidade.

---

## Consolidação da pasta `Arquivos/` (auditoria 2026-09-29)

> Relatório de estado = leitura; fila de trabalho = tarefa. Detalhes e
> evidências `arquivo:linha` estão nos documentos.

### Kernel — `Plano-Atualizacao-Kernel.md` (P0–P6; movido p/ `Arquivos/Relatorios/archive/` em 2026-12-07 — P0 e P1 executados)

- [x] **P0 — Versionamento de schema `.Blanc`** — `toJson` grava
  `schemaVersion` (`Project::kSchemaVersion`, v0 = arquivo sem campo) e
  `fromJson` lê `ver`, com migração versionada (`kSchemaMesaPosAbs`, o
  marcador legado `mesaPosAbs` continua autoridade para v0) e aviso no log
  quando o arquivo é de um app mais novo. Convenção documentada em
  `Project.h`; testes em `tst_serialization` (stamp + legado sem campo).
- [x] **P1 — Indexação O(1) por id** (2026-11-27, `c1b8a0b`) — `QHash`
  `m_mediaIndex`/`m_mesaIndex` substituem as varreduras lineares;
  `findMesaForTrack` deixou de ser O(n·m).
- [~] **P2 — Load `.Blanc` assíncrono e defensivo** — save é async, load é
  síncrono; parse defensivo ok, falta limite de tamanho/recursão e fuzz.
- [ ] **P3 — GPU na composição** — `MesaRenderer` 100% CPU (VAAPI/nvenc só no
  decode/encode).
- [ ] **P4 — Smart render** — cadeia sempre recodifica (`-map "[vout]"`,
  `-c:v`/`-c:a` explícitos).
- [~] **P5 — Sanitizers + `-Wall -Wextra` no CI** — CI existe, mas zero
  sanitizers e zero warnings flags no CMake.
- [ ] **P6 — Cobertura do kernel >50%** — zero infraestrutura de coverage.
- ⚠️ **`MesaRenderer` sem teste direto** (maior peça do kernel sem cobertura).

### Performance de playback — `Relatorio-Performance-Playback.md` (10 fixes)

- [x] **Fix 10 — throttle de `scopesFrame()`** — timer de 70 ms (já existia).
- [ ] **Fix 1 — `applyCrop()`/`applyBasicEffects()` no worker** — **parcial**:
  snapshot `FrameFx` pronto e crop+efeitos básicos no worker (clipes sem
  LAINKA/MotiOn/OFX/frei0r); falta mover esses efeitos para o worker com
  paridade preview↔export.
- [x] **Fix 2 — teto de `requestLowerLayers()` por tick** — era 1 (com
  `break` fixo); hoje o teto é **N = nº de bobinas** (`PIERROT_LAYER_COILS`
  1–10, padrão 2, ver `PreviewFrames.cpp` `dbgLayerDecodes >= m_layerCoils`).
- [x] **Fix 3 — pré-alocar o buffer de compositing** — **FEITO**: o
  `m_compositedCache` é reaproveitado entre frames (só realoca se o canvas
  mudar de tamanho/formato) — ver `PreviewRender.cpp:532`.
- [x] **Fix 4 — `QPainter::setOpacity()` no lugar do COW manual** — já usado
  em `drawLayer()` (substituiu o `DestinationIn` que despreendia o COW a cada
  paint com alpha < 1); ver comentário em `PreviewWidget.cpp:2330`.
- [ ] **Fix 5 — double-buffer no `AudioMixer`** — lock ainda segura o chunk
  inteiro; a classe em si deixou de ser intestável: extraída para
  `src/ui/audio/AudioMixer.*` (ver `archive/Relatorio-Estudo-Decodificacao.md`, F4).
- [x] **Fix 6 — cache de mix sources** — **CÓDIGO APLICADO** (2026-12-03):
  `buildMixSources` agora expõe os pares (clipe, faixa) via `MixTopoEntry` e
  as variantes `mixSourcesCached`/`warmSourcesCached` reconstruem só quando o
  `Project::revision` muda (edição/undo/redo) ou o playhead cruza uma
  fronteira (corte, janela de warm 0,8 s, ângulo multicam); entre isso só
  `vol`/`pan`/`mediaPos` são recalculados por tick. **Compilado e medido**
  (2026-12-05): `mixNs` médio **0,085 ms/tick** (p95 0,17) numa sessão de
  2.792 quadros — bem abaixo da expectativa de 0,5–2 ms.
- [x] **Fix 7 — `desengasga` adaptativo** — **FEITO**: default **desligado**
  (0 = off; `PIERROT_DESENGASGA_MS=<ms>` religa). Medição em 1080p60: com
  flush a cada 30 s, 7 travamentos de 114–338 ms; desligado, zero picos e p95
  de decode plano (0,35→0,37 ms em 4 min).
- [x] **Fix 8 — pré-criar/reusar `QAudioSink`** — adicionado `prewarmAudioSink()` no startup e reuso entre play/stop.
- [x] **Fix 9 — remover `waitReadyBeforeSink()` da UI** — removido (mixer inicia direto e conform é aquecido antecipadamente).
- [x] **M2 — rebuild O(n) do índice do LRU** (`FFmpegDecoder`) — **FEITO**:
  LRU intrusivo O(1) (`std::list` + índice de iteradores, move-to-front via
  splice) no lugar de QList + rebuild do índice a cada acesso.

### Entregas 2026-12 (branch `feature/vegas-tracks-visual`) — não listadas acima

- [x] **Sistema magnético V1 — N bobinas de decode de camada** — threads
  `preview-layers-0..9`, `PIERROT_LAYER_COILS` 1–10 (padrão 2; =1 é a
  baseline H3); despacho p/ bobinas livres, teto de decodes por tick = N,
  métricas por bobina no JSON (`coils.dispatches/deliveries/latencyMs` +
  `cmask` na série). Validado em campo 2026-12-05/07.
- [x] **Fix A — folga da camada por tipo de mídia** — vídeo 1 quadro,
  imagem 3 (paridade preview↔export; `ac7a425`).
- [x] **Fix B — re-mira de pedido enfileirado** — o coalesce re-mira `t`/`fx`
  do pedido **já na fila** em vez de pulá-lo (latência em scrub rápido).
- [x] **Fix C — folga por ÍNDICE de quadro** — o teste temporal
  (`fabs(t−srcT) < 1/fps`) era borderline por ponto flutuante no quanta de
  30 fps (~70% dos F+1 passavam por frescos) → camada a 15 fps; por índice,
  cadência cheia (medido: gaps de `lower` **67→33 ms**; `38c7ce5`).
- [x] **Indicador de proxy na statusBar** — nome do arquivo em geração,
  contagem honesta (inclui o job ativo) e aviso de conclusão/falha.
- [x] **Fatia de viewport no desenho da timeline** — o retângulo de clipe
  longo (`dur×pps`, até 145k px medidos) era renderizado inteiro por
  repaint (pixmap de 23 MB + path de 290k vértices) → SIGABRT no
  `QRasterPaintEngine::fill` durante zoom e repaints lentos; agora só a
  fatia visível vira pixmap/loop/path, com coordenada lógica cheia
  (2026-12-07).
- [x] **VAAPI em runtime** (Laartman 0.5) — liga/desliga sem restart
  (`15595f8`); peaks de áudio por bucket (waveform sem penteira).
- [x] **Harness `--scrub`** — cenário determinístico p/ medir movimentação
  de timeline (saltos de 7%, volta à cabeça, salto longo).

### Gaps Vegas/FCE — `Relatorio-Features-Vegas-FCE.md`, seção 4

- [ ] **Efeitos em nível de projeto/mídia** — só existe nível clipe/faixa.
- [ ] **"Open Format Timeline"** — fps/resolução só manuais.
- [ ] **Fluxo Premiere** — three-point completo, Expanded Edit/Trim, multicam,
  nesting, adjustment layers, master clips, Lumetri além de LGG, Essential
  Sound/ducking, MOGRT/captions/STT, Project Manager/auto-reframe/scene
  detection, VR/360 + color management ACES + GPU Mercury.
- [ ] **Expanded Edit Mode / Trim Start–End** — só existe `TrimmerDialog`
  (in/out de mídia); a indicatória de borda é feedback, não Expanded Edit.
- [~] **Effects packages / presets de cadeia** — melhor que o doc:
  `saveClipPreset` serializa o JSON do clipe inteiro (OFX + áudio). Falta nível
  faixa/projeto e pacote em arquivo.
- [ ] **Audio scrub / J-cut / L-cut / Voice Over** — inexistentes.
- [ ] **Multicam por matching de áudio + scene detection** — zero.
- [ ] **Speech-to-text / edição por texto** — zero (nem legendas existem).
- [ ] **Scrub no valor numérico** — nenhum spinbox customizado.

### Relatório de áudio — `Relatorio-Audio.md` ("nos conformes")

- [ ] **Ordem de invert/denoise difere preview↔export** — preview: invert
  antes do gate; export: `afftdn` antes do `aeval`. Baixa severidade, barato.
- ℹ️ Reverb/denoise/normalize não são bit-exatos entre os lados — validar
  loudness final no export.
- ✅ `kfSpeed` no áudio e DSP duplicado Rust/C++ já registrados acima.

---

## Critério geral

> Pior feature é a que **perde trabalho**; segunda pior é a que **trava a UI**.
> Toda decisão passa por "isso aumenta ou diminui a chance de perder o projeto
> do usuário?".

---

## Texto e fontes — plano After (2026-10-02)

Estado atual: `TextStyle` básico (fonte, size, bold, outline, x/y/align),
`TextEditorDialog` estático, desenho `QPainterPath` com wrap 90%, animação só
de clipe, fontes do sistema. `TextResource` unificado ✅.
Falta vs AE: tracking, leading, baseline shift, italic/weight, drop shadow,
preview ao vivo, Text Animator, fontes embutidas, estilo por caractere.

### Fase 0 — Character panel (0.8)

- [ ] Novos campos em `TextStyle`: `tracking`, `leading`, `baselineShift`,
  `italic`, `fontWeight`, `dropShadow*`.
- [ ] Serialização `.Blanc` + presets (`clipattrs`).
- [ ] Preview ao vivo no `TextEditorDialog`.
- [ ] UI Character (abas Texto/Aparência/Sombra).
- [ ] Draw nos dois lados via `QTextLayout` (tracking letter-by-letter).
- [ ] Export PNG aplica os novos campos (paridade).

**Aceite:** tracking/leading/italic/sombra visíveis no preview e export;
projetos antigos sem os campos = visual atual.

### Fase 1 — Text Animator (0.8/0.9)

- [ ] Modelo `TextAnimator` no clipe (typewriter/fadeWords/slideUp/slideLeft/
  fadeChars, duração, delay por unidade, unit char/word, reverse) +
  serialização.
- [ ] Preview e export com o **mesmo avaliador** (reaproveitar `renderTextImage`
  com tempo).
- [ ] UI "Animação de texto" no dialog + presets (Typewriter, Fade Words, Slide).

**Aceite:** typewriter e slide funcionam nos dois lados; keyframes de transform
continuam valendo por cima.

### Fase 2 — Fontes e polish (0.9)

- [ ] Fontes embutidas (TTF no qrc + fallback).
- [ ] Estilos por família (`QFontDatabase::styles`).
- [ ] Justify / word-wrap configurável.
- [ ] Estilo por palavra/seleção.
- [ ] Export sempre PNG do texto (unificar com `drawtext`).
- [ ] Docs FEATURES "Texto e fontes".

**Versionamento:** 0.8 = Fase 0+1; 0.9 = Fase 2.
**Fora de escopo:** editar no preview, MOGRT, STT, texto 3D/extrusão.

---

## Mesa 3D — Classic 3D (alvo AE 2010–2018)

Evolução da Mesa (não app separado); timeline Vegas não muda. Sem C4D,
ray-trace, PBR nem simulação — render CPU (QPainter + projeção).

- [x] **Fase 0 — Fundação 3D (0.8)** ✅ 2026-10-02 — `Math3D.h`, `tst_math3d`,
  campos `mesa3d`/`cam*`/`kfCam*`/`mesaZ`/rot, serialização `.Blanc`, flag lida
  no `MesaRenderer`. Aceite: projetos antigos = default 2D.
- [ ] **Fase 1 — Câmera e layers (0.8)** — projeção perspectiva (FOV, camZ),
  câmera POI (lookAt), transform 3D das camadas, depth sort por Z, UI sliders,
  GraphEditor (`GPropMesaz/CamZ/CamFov/CamPoi*`), preview=export. **Aceite:**
  parallax com Z, FOV animado, paridade, sem `mesa3d` = 2D.
- [ ] **Fase 2 — Luzes (0.9)** — parallel/point, UI "add light layer",
  `acceptsLights`, shading lambert em CPU, export mesmo renderer.
- [~] **Fase 3 — Malhas estáticas (0.9)** 🟡 MVP parcial — loader OBJ +
  `Track::meshPath` + desenho + menu ✅; falta glTF, texturas/materiais.
- [ ] **Fase 4 — Polish 3D (1.0)** — gizmos XYZ, pré-comp Mesa 3D, docs,
  benchmark, testes.

**Versionamento:** 0.8 = Fase 0+1; 0.9 = Fase 2+3; 1.0 = polish + docs.

---

## Cor — status (2026-10-02)

- [x] LGG clássico · Lumetri Basic (`colorgrade::applyToImage`) · Curvas RGB ·
  Vinheta nativa · LUT `.cube` (trilinear) · mix `cgBlend` · UI Lumetri ·
  Scopes (waveform/histograma/vectorscope).
- [ ] RGB parade no waveform · HSL Secondary · Color match · Keyframes de grade
  · Curvas desenháveis · Scopes embutidos no diálogo de cor.

## UI — status (2026-10-02)

- [x] Docks + workspaces nomeados · Header de faixa · Program Monitor · Source
  dock · Inspector dock · Tools docável · Exibir agrupado · Presets de
  workspace · Densidade · Escuro 3 níveis · Mesa no FEATURES.
- [ ] Source/Program no mesmo central (Program segue central; Source é dock) ·
  Registry `PanelDef` · Curvas desenháveis / scopes no diálogo de cor.

## Efeitos nativos — inventário (2026-10-02)

Detalhe: `Arquivos/Relatorios/Relatorio-Efeitos-Nativos.md`.

- [x] Brilho/contraste/sat, blur, grayscale, chroma key, masks, LGG+Lumetri,
  LAINKA, motion blur, EQ/Reverb/Denoise + hosts frei0r e OFX.
- [ ] Extrair `NativeFx.h` — chroma/blur/eq/grayscale/masks no kernel (paridade
  por construção; hoje inline em `PreviewWidget.cpp`).
- [ ] `tst_audiofx_parity` — Rust vs fallback C++ no mesmo buffer.
- [ ] Efeitos de look (Posterize, Find Edges, Tint…) — nativos novos ou
  catálogo frei0r curado.
- [ ] Warp Stabilizer / compressor por clipe — P2 (caros).

## Editor de Velocidade (dock) · 2026-10-02

- [x] Dock `velocityDock` (canvas velocidade×tempo, keyframes arrastáveis,
  base 0,1–4×) + menu do clipe "Editor de velocidade". Banda na timeline
  **removida em 2026-10-03** (atrapalhava o arraste); a edição segue no dock.
  Modelo/export prontos (`kfSpeed` + `clipSrcTime`).
- [ ] Diamantes de `kfSpeed` na lista de keyframes do GraphEditor
  (`GPropSpeed`).
- [ ] Áudio com envelope (usa `speed` base).
- [ ] LAINKA/OFX com envelope (usa `speed` base).

## Máquinas mais fracas (2026-10-03)

Anotado para depois (fora do caminho crítico; não entra no escopo do 0.8).
Contexto: tester em máquina fraca relatou crash e vídeo ausente no viewport —
bug de latência, não de correção.

- [ ] **Ladder de degradação, não degrau** — prefetch → motion blur → largura de
  decode → por último software; cada degrau visível na UI.
- [ ] **Degradação nunca silenciosa** — indicador quando o preview cair para
  software.
- [ ] **Paridade preview↔export mantida na queda** — se o preview degrada, o
  export degrada junto.
- [ ] **Auto-detect por medição** — usar o `PreviewProfiler`, não chute.
- [ ] **Proxy como lever principal** — VAAPI é o maior ganho de CPU; não
  desligar primeiro.
- [x] **Auditoria de decode síncrono na UI** — unificado em
  `uidecode::decode()` (`src/ui/UiDecode.*`): guarda `isVisible()` (dock
  oculto não decodifica), decoder persistente reaproveitado (antes o Pivot
  abria um `FFmpegDecoder` novo por seleção de clipe) e `releaseBuffers()`
  pós-frame. `PivotCanvas` ganhou `showEvent` para recarregar ao exibir;
  `PantaloneWidget::loadFrame` passou a usar o mesmo ponto único.
- [x] **GIF/WebP animado em loop** — `FFmpegDecoder` detecta mídia animada
  (`isAnimatedImage`) e embrulha o tempo pedido com `fmod` sobre a duração
  real, repetindo a animação enquanto o clipe durar (paridade com o export,
  que usa `-ignore_loop 0` no demuxer). Inserção na timeline usa a duração
  real do arquivo em vez de 3s fixos.
- [ ] **Build stamp no binário** — commit + data em `version.h` via CMake, no
  título/About/crash report (todo build mostra "0.8" hoje).

## Laartman Express — ❌ cancelado (2026-12-25)

> **Cancelado:** a **v0.5** ficou superior ao que o Express prometia — VAAPI em
> runtime sem restart, waveform contínua (peaks por bucket) e contratos L0–L3
> congelados com testes de fachada, tudo dentro do escopo atual. A migração
> (lib separada + repo próprio) mudaria o embasamento sem ganho correspondente.
> Referência: IS-PRT-003.

<details>
<summary>Planejamento original (arquivado)</summary>

Objetivo: extrair o Laartman como biblioteca independente (`liblaartman`),
estabilizar a API pública (`laartman/Decoder.h` + `MediaReader`) e só então
migrar para um repositório separado.

- [ ] **Fase 1 — Biblioteca interna** — manter `src/laartman/` no Pierrot,
  remover exceções que incluem `core/FFmpegDecoder.h` fora de `src/laartman/`,
  cobrir decode/áudio/seek/VFR/GIF com testes.
- [ ] **Fase 2 — Lib estática/shared** — compilar Laartman como
  `liblaartman` no CMake e fazer o app linkar a lib, forçando a fronteira.
- [ ] **Fase 3 — Repo separado** — migrar para repositório próprio apenas
  quando a API estiver estável e reutilizada em outro binário.
- [ ] **Escopo do repo separado** — apenas `Decoder.h`, `core/`, `io/`,
  testes e docs. Sem UI, timeline, render ou export.
- [ ] **Escopo que fica no Pierrot** — `SourcePool`, `FrameCache`,
  `FramePipeline`, `MesaRenderer`, `ProjectExporter` e adapters Qt.
- [ ] **Regra** — Laartman só decodifica; playback fica em `src/playback/`;
  VAAPI policy e indicadores ficam no Pierrot.

</details>