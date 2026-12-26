# Relatório de Análise de Engenharia — Pierrot

**Autor:** engenheiro de software (papel assumido)  
**Data:** 2026-11-27  
**Escopo:** análise estrutural, arquitetural e de produto do repositório Pierrot (`feature/vegas-tracks-visual`, 276 commits na data da análise → 297 em 2026-12-07, ~78 kLOC C++/Qt na data → ~86 kLOC em 2026-12-07, + 1,1 kLOC Rust).  
**Referências de produto:** Sony Vegas Pro 23 (workflow, aparência, velocidade) e Final Cut Express 2003 (simplicidade, edição direta).

---

## 1. Veredito executivo

O Pierrot é um projeto **ambicioso e tecnicamente sério** para um único desenvolvedor: tem arquitetura em camadas (Laartman → Colombina → UI), suíte de testes, CI, crash reporter, proxy workflow, composição 2D/3D, hosts OFX/frei0r, multicâmera, automação de áudio. Isso é raro num editor pessoal para Linux.

Mas há uma **contradição de identidade** que precisa ser resolvida antes de qualquer feature nova:

> O `README.md` diz "editor de vídeo **simples**, workflow rápido, **sem complexidade**". O código diz "NLE profissional com OFX, Mesa 3D, motion graphics, multicam, automação, Rust DSP".

Essas duas frases não podem coexistir. Vegas Pro 23 e Final Cut Express **não são a mesma coisa**: o Vegas é um NLE denso e extensível; o FCE é um editor direto e limitado. O Pierrot hoje tenta ser os dois ao mesmo tempo e corre o risco de ser nenhum.

**Nota por área (0–10):**

| Área | Nota | Comentário |
|---|---|---|
| Arquitetura em camadas | 8 | Boa separação Laartman/Colombina/UI; fronteiras respeitadas. |
| Modelo de dados | 5 | `Project.h` é um god-header; `Clip` é um god-struct. |
| Paridade preview↔export | 6 | Existem testes, mas o risco é estrutural e cresce com features. |
| Estabilidade/recuperação | 7 | Backup rotativo, save atômico, crash reporter; falta auto-recovery. |
| Performance de playback | 6 | Muitas otimizações pontuais; falta medição sistemática e ladder de degradação. |
| Testes/CI | 6 | 22 testes; cobertura do kernel baixa (relatado 15%); links manuais frágeis. |
| UX/UI | 5 | Reestruturação visual em andamento; risco de hit-test. |
| Escopo/produto | 4 | Feature creep contra a promessa de simplicidade. |

**Recomendação central:** congelar features por 60–90 dias e executar um **hardening sprint** (estabilidade + paridade + performance + DX). Só depois voltar a feature. O roadmap já diz isso ("não perder trabalho" primeiro); o código ainda não obedece.

---

## 2. O que está genuinamente bom (não mexer sem motivo)

1. **Camadas físicas no CMake** (`laartman` → `colombina` → `pierrot`). A barreira "colombina não pode incluir `src/ui`" é estrutural e está sendo respeitada (0 includes de `ui/` em `colombina/`). Isso é o que permite testar o kernel sem Qt Widgets.
2. **Laartman como motor de codecs substituível** com fachada congelada (`Decoder`), contrato tipado por frame (`Ok/Eof/Cancelled/Error`) e cancel cooperativo. Isso é engenharia de verdade, não improvisação.
3. **Save atômico + backup rotativo + save assíncrono** (`QSaveFile`, worker `QtConcurrent`, `makeBackupCopy`). Diretamente alinhado com a promessa "não perder trabalho".
4. **Paridade preview↔export verificada por teste real** (`tst_export_pipeline` roda ffmpeg de verdade e compara com `generatorFrame()`). Esse teste é o ativo mais valioso do repositório.
5. **Schema versionado do `.Blanc`** com recusa de arquivos mais novos e migração versionada. Raro em projetos desse porte.
6. **Proxy workflow + thumbnail cache em disco** com hash por mtime+size. Bom para 4K.
7. **Crash reporter com inventário de threads** e `tst_crashreporter` (fork + SIGSEGV real). Isso detectou bugs que só aparecem com crash real.
8. **Internacionalização real** (PT/EN/JA) com pipeline de extração (`tools/i18n/`), não strings soltas.
9. **Separação de testes por alvo** (22 executáveis Qt Test). Cobertura fraca, mas a *infraestrutura* de teste existe e é usada.

---

## 3. Riscos estruturais (críticos, em ordem de severidade)

### 3.1 `Project.h` é um god-header de 1244 linhas (era 1174 na data desta análise)

Todo o modelo (`MediaItem`, `Clip`, `Track`, `TrackGroup`, `MesaComposition`, `Mask`, `Keyframe`, `kfValue`, `clipSrcTime`, etc.) vive num único header incluído por **toda** a UI e por **todos** os testes. Consequências:

- **Tempo de compilação** inflado (mudar um campo recompila ~200 arquivos).
- **Acoplamento invisível**: qualquer arquivo que inclui `Project.h` tem acesso a toda a lógica de interpolação de keyframes, velocidade, máscaras.
- **Impossível testar o modelo isoladamente** sem puxar Qt Gui inteiro (os testes já linkam `Qt::Gui` por causa disso).
- **Diff reviews** gigantes quando o modelo muda.

**Ação severa:** quebrar `Project.h` em headers por domínio (`models/Clip.h`, `models/Track.h`, `models/Mesa.h`, `models/Keyframes.h` com `kfValue`/`clipSrcTime`), mantendo um `Project.h` agregador por compatibilidade. Fazer incrementalmente, um struct por PR, sem mudar ABI de serialização.

### 3.2 `Clip` é um god-struct com ~120 campos

`Clip` mistura: identidade, timeline (pos/in/dur), texto, volume/opacidade, transform 2D/3D, pan/crop, cor (Lift/Gamma/Gain + Lumetri completo + LAINKA + MotiOn), áudio FX, multicam, máscaras, mesh/warp, keyframes (≈30 vetores), OFX, frei0r, fromFxTrack. Isso é o mesmo padrão do `Track` (≈60 campos).

Problemas:
- **Serialização manual** (`toJson`/`fromJson` em `Project.cpp`) tem que lembrar de cada campo. O `tst_serialization` cobre round-trip, mas não cobre *novos* campos esquecidos.
- **Copiar um `Clip`** (undo, clipboard, drag) copia 120 campos — caro e frágil.
- **Comparação de igualdade** (dedup de undo `back() == snap`) é O(n) em todos os campos e pode engolir edições legítimas.

**Ação severa:** agrupar em sub-structs por domínio (`ClipTransform`, `ClipColor`, `ClipAudioFx`, `ClipLainka`, `ClipMulticam`, `ClipMasks`) com seus próprios `toJson`/`fromJson`. O `Clip` vira agregador. Isso reduz o risco de esquecer campo na serialização e torna o diff de undo mais barato (comparar ponteiros/ids em vez de tudo).

### 3.3 Dois caminhos de render que *precisam* concordar

Preview = CPU `QPainter`/`QImage`; export = `ffmpeg` + `filter_complex`. Toda feature exige os dois lados. O roadmap diz "regra de ouro: nenhuma feature entra sem paridade", mas:

- `FrameFx` (snapshot de efeitos para o worker) já é um segundo modelo paralelo ao `Clip`.
- `LainkaRenderer`, `OfxExportRenderer`, `PreRenderSession` são caminhos de export separados.
- Efeitos nativos (chroma/blur/eq/grayscale/masks) ainda estão **inline em `PreviewWidget.cpp`** (o roadmap pede extração para `NativeFx.h`, ainda não feito).
- A ordem de invert/denoise **difere** entre preview e export (documentado em `Relatorio-Audio.md`).

**Ação severa:** criar um **avaliador único de efeitos** (`NativeFx.h/cpp`) que gera tanto a imagem preview quanto os argumentos ffmpeg, em vez de dois códigos que "devem" coincidir. Enquanto isso não existir, cada feature nova multiplica o risco de divergência. O teste `tst_export_pipeline` deve ser expandido para cobrir *todos* os efeitos nativos, não só geradores.

### 3.4 `findMedia`/`findMesa`/`findMesaForTrack` são O(n·m)

Chamados em hot paths (paint, drag). Em projetos grandes (muitas mídias/faixas) isso vira O(n²) por frame. O roadmap (P1) pede `QHash`, ainda não feito.

**Ação:** indexar por id com `QHash<QString, int>` (ou ponteiros) mantido em sincronia em `addMedia`/`removeTrack`. Baixo risco, alto ganho. Fazer antes de "projetos grandes" (Fase 0 do roadmap).

### 3.5 Testes linkam subconjuntos de fontes manualmente

Cada `add_executable(tst_*)` lista na mão os `.cpp` do kernel que precisa. Exemplo: `tst_exporter` lista 14 arquivos. Se alguém adiciona um `.cpp` novo ao kernel e esquece de listá-lo no teste, o teste compila mas não cobre o código novo (ou falha de link). Isso é **drift de build**.

**Ação severa:** criar um target `colombina_core` (biblioteca estática intermediária) com os fontes de modelo + render + export mínimos, e fazer os testes linkarem ela. Um alvo, uma lista, zero drift. (O `colombina` completo depende de FFmpeg e é pesado; um alvo "headless" menor para testes é o ideal.)

### 3.6 Dois DSPs de áudio (Rust vs C++)

`PIERROT_ENABLE_RUST` OFF por padrão; o DSP existe em Rust (`src/rust/pierrot_audiofx`) e em C++ (`AudioFxDsp`). O roadmap pede `tst_audiofx_parity`, ainda não feito. Resultado: **nenhum dos dois é a fonte da verdade**; bugs podem aparecer em um e não no outro, e o usuário pode estar usando o "errado".

**Ação severa:** decidir **uma** implementação como canônica (recomendação: C++ enquanto o Rust não tiver paridade testada; Rust só vira padrão quando `tst_audiofx_parity` estiver verde e o build Rust for padrão). Extrair `AudioFxFallback` com interface única e testar os dois no mesmo buffer. Não manter dois caminhos "quase iguais" indefinidamente.

### 3.7 `Project.h` inline contém lógica pesada (`kfValue`, `clipSrcTime`, `angleAt`)

Funções inline de 80+ linhas em header. Isso:
- Infla o binário (cada TU que inclui o header recompila a lógica).
- Impede debug/profiling limpo (sem símbolo nomeado).
- Dificulta testar a lógica isoladamente (já existe `tst_keyframes`, mas só cobre parte).

**Ação:** mover `kfValue`, `clipSrcTime`, `clipSpeedAt`, `angleAt` para `Project.cpp` (ou `KeyframeEval.cpp`), mantendo declarações no header. Ganho de compile time + testabilidade.

### 3.8 Cobertura do kernel: 15% (medido)

`MesaRenderer` 0%, `ProxyManager` 0%, `FFmpegDecoder` 2,3%. Sem infraestrutura de coverage no CI (roadmap P6). Sem coverage, a "regra de ouro" de paridade é verificada por esperança, não por evidência.

**Ação:** adicionar gcov/lcov ao CI com relatório por módulo e threshold (≥50% no kernel). Bloquear PRs que *reduzam* cobertura de um módulo já coberto (ratchet).

### 3.9 Fuzz do parser `.Blanc` inexistente

`fromJson` é defensivo mas não tem limite de tamanho/recursão nem corpus de JSONs malformados. Um arquivo hostil pode travar ou crashar o app. Para um formato de projeto que o usuário pode receber de terceiros (intercâmbio EDL/FCPXML no roadmap), isso é inaceitável.

**Ação:** adicionar fuzz (libFuzzer ou harness manual) com corpus de JSONs malformados; limitar tamanho de arquivo e profundidade de recursão; testar que `fromJson` nunca crasha.

### 3.10 Auto-recovery pós-crash inexistente

O CrashReporter grava o caminho do `.Blanc` ativo, mas a próxima abertura não pergunta "restaurar sessão?". O backup rotativo existe, mas o usuário precisa saber que existe e onde está.

**Ação:** na abertura, se houver crash report recente, oferecer restaurar o backup rotativo mais recente. Isso é o item de maior impacto na promessa "não perder trabalho" e é barato.

---

## 4. Análise por camada

### 4.1 Laartman (codecs) — nota 8/10

Bem desenhado: fachada `Decoder`, contrato tipado, PacketReader com buffer limitado, áudio independente do vídeo, VAAPI com auto-cura, cancel cooperativo. É a parte mais madura.

**Pontos de atenção:**
- `FFmpegDecoder` é "quase todo serializado" (roadmap). Serialização global de decode mata paralelismo. O `warmTracks()` paralelo ajuda, mas o mutex do decoder pode virar gargalo em 4K multicam.
- `audioPeaks` foi recentemente refeito (PKS1→PKS2). Bom, mas mostra que o cache de peaks tinha bug latente por muito tempo. Precisa de teste de regressão permanente (já tem `tst_decoder_api::audioPeaksCoverEveryBucket`).
- **Recomendação:** medir com `PreviewProfiler` o tempo de decode por faixa em 4K60 antes de otimizar. Não otimizar por chute.

### 4.2 Colombina (kernel) — nota 6/10

Modelo + render + export + OFX + mesh. É o coração e o maior risco.

**Pontos de atenção:**
- `MesaRenderer` 100% CPU, sem teste direto. É o maior buraco de cobertura.
- `ProjectExporter` gera `filter_complex` gigante. Qualquer mudança em efeito exige mexer na string de ffmpeg. Isso é frágil e difícil de revisar. Considerar gerar o comando via estrutura intermediária (lista de filtros) em vez de concatenação de strings.
- `OfxHost`/`OfxRenderer` carregam plugins via `dlopen`. Sem sandbox. Um plugin mal-comportado derruba o app. Aceitável para uso pessoal, mas documentar.
- **Recomendação:** extrair `NativeFx` (efeitos nativos) para o kernel, com paridade por construção. Isso é o item de maior ROI técnico do roadmap.

### 4.3 UI (casca) — nota 5/10

A UI é o que mais muda e o que mais quebra. `TimelineWidget` (1623 linhas), `PreviewWidget` (524 linhas de header), `MainWindow` (1202 linhas) são monolitos, apesar do refactor "fragmenta os 8 maiores monolíticos" (commit `d308cb6`).

**Pontos de atenção:**
- A reestruturação visual das faixas (Vegas 23) em `feature/vegas-tracks-visual` é grande e arriscada. O plano (`Arquivos/Arquitetura/Tracks-Vegas23-Plano.md`) é bom, mas a Fase 0 (coleta de referência) está incompleta. **Não avançar para Fase 2 sem screenshots.**
- Hit-test e paint estão acoplados aos valores de geometria. A proposta de `TrackGeometry` como fonte única é correta e deve ser priorizada antes de qualquer mudança visual.
- Docks: 12+ docks, layout persistido. O bug "dock no hover" foi diagnosticado como decisão de produto, não bug. OK, mas documentar para não virar "issue" eterna.
- **Recomendação:** manter o toggle "Vegas/Premiere" nas settings até a reestruturação visual ser validada. Rollout gradual.

---

## 5. Vegas Pro 23 vs Final Cut Express: o que copiar de cada

### 5.1 De Vegas Pro 23 (copiar)

| Aspecto | Por quê | Como no Pierrot |
|---|---|---|
| **Velocidade de edição** (trim, split, ripple, roll, slip, slide) | É o diferencial do Vegas. O Pierrot já tem ferramentas de trim (B, ripple delete). | Manter e polir; adicionar Expanded Edit Mode (hoje só `TrimmerDialog`). |
| **Track-based everything** (sem node graph) | Simples de entender; FCE também. | Já é assim. Não virar node-based. |
| **Color correction por clipe + scopes** | Vegas tem Color Corrector + Video Scopes. | Já tem LGG + Lumetri + scopes. Falta HSL Secondary, color match. |
| **Audio automation (Touch/Write/Latch)** | Vegas é forte em áudio. | Já implementado. Falta editar a curva na timeline. |
| **Velocity envelope (time remapping)** | Vegas tem Velocity. | Já implementado. Falta UI no clipe e áudio/OFX com envelope. |
| **Multicam com teclas 1..N** | Vegas tem multicam. | Já implementado. Falta sync por áudio. |
| **Track display color + colapso** | Visual. | Em andamento (`feature/vegas-tracks-visual`). |
| **Open Format Timeline** (fps/resolução mistos) | Vegas aceita qualquer mídia na mesma timeline. | Hoje fps/resolução são manuais. Considerar auto-detect (com fallback). |

### 5.2 De Final Cut Express 2003 (copiar a *simplicidade*)

| Aspecto | Por quê | Como no Pierrot |
|---|---|---|
| **Edição direta, sem abstração** | FCE é "selecione e faça". | Manter. Evitar wizards/modos. |
| **Bin simples (Media Pool)** | FCE não tem Media Management complexo. | Media Pool já é simples. Não adicionar Project Manager. |
| **Timeline de 1 vídeo + N áudio (básico)** | FCE é linear. | Já suporta. |
| **Transições por arraste entre clipes** | FCE: arrastar transição entre dois clipes. | Já tem transições por sobreposição. OK. |
| **Títulos básicos** | FCE tem titler simples. | Texto já existe. Não adicionar MOGRT/STT (fora de escopo). |

### 5.3 De NEITHER (evitar)

- **Não** portar funcionalidades de Resolve (Fusion, Fairlight, color pages separadas, node graph).
- **Não** virar "AE killer" (Mesa 3D, motion graphics, text animators são legais mas são escopo de *composição*, não de edição). Manter como **módulo opcional**, não como promessa central.
- **Não** adicionar scripting Lua/Python, AAF/OMF, SDI/NDI antes do core estar sólido. São features de ecossistema que multiplicam superfície de bug.
- **Não** perseguir "indistinguível do Vegas 23" em pixel antes de estabilidade. Aparência é importante, mas perda de trabalho é inaceitável. O plano de faixas já prevê toggle; usar.

---

## 6. Plano de reestruturação (severo, mas executável)

### Fase A — Congelamento e diagnóstico (2 semanas)
1. Congelar `main`/`develop`: nenhuma feature nova; só bugfix e hardening.
2. Rodar sanitizers (ASan+UBSan) em toda a suíte; corrigir todos os findings.
3. Medir cobertura real (gcov/lcov) e publicar relatório.
4. Medir tempo de abertura/salvamento de projeto 4K sintético (benchmark).
5. Listar todos os warnings (`-Wall -Wextra`) e zerar.

**Critério de saída:** 0 crash em sanitizer, cobertura kernel ≥30%, benchmark documentado.

### Fase B — Modelo e testabilidade (3–4 semanas)
1. Quebrar `Project.h` em headers por domínio (incremental).
2. Mover lógica inline (`kfValue`, `clipSrcTime`, etc.) para `.cpp`.
3. Agrupar campos de `Clip`/`Track` em sub-structs por domínio.
4. Criar target `colombina_core` (headless) para testes; migrar os 22 testes.
5. Indexar `media`/`mesas` por id (`QHash`).
6. Mover lógica de efeitos nativos para `NativeFx.h` (preview e export compartilham).

**Critério de saída:** compile time reduzido ≥30%, zero drift de build em testes, `NativeFx` coberto por teste de paridade.

### Fase C — Estabilidade e recuperação (2 semanas)
1. Auto-recovery pós-crash (oferecer backup rotativo).
2. Fuzz do parser `.Blanc` (tamanho + profundidade + corpus).
3. Watchdog de export (filho ffmpeg morreu → abortar limpo, sem `.tmp` final).
4. Save/load assíncrono (load hoje é síncrono).
5. Tela "mídia faltando" + relink em lote.

**Critério de saída:** nenhum crash em 1h de uso fuzz, recovery testado.

### Fase D — Performance (2 semanas)
1. Ladder de degradação (prefetch → motion blur → largura de decode → software), visível na UI.
2. Auditoria de buffers em 4K (`FrameWorker`/`MediaCache`).
3. Double-buffer no `AudioMixer`.
4. Cache de mix sources (topologia vs valores por tick).
5. Toggle proxy/original por faixa (`Track::proxyPreview`).

**Critério de saída:** playback 1080p60 sem picos >50ms em máquina média; 4K30 estável com proxy.

### Fase E — Paridade e áudio (2 semanas)
1. `tst_audiofx_parity` (Rust vs C++ no mesmo buffer).
2. Decidir implementação canônica; remover a outra (ou marcar como fallback).
3. Corrigir ordem invert/denoise preview↔export.
4. Expandir `tst_export_pipeline` para todos os efeitos nativos.
5. LUFS + normalização + limiter no export.

**Critério de saída:** 100% dos efeitos nativos com teste de paridade verde.

### Fase F — Visual Vegas (paralelo, com gate) (3–4 semanas)
1. Completar Fase 0 do plano de faixas (screenshots + métricas). **Bloqueio:** sem isso, não avançar.
2. Implementar `TrackGeometry`/`TrackHitTest` como fonte única (refactor puro, aparência idêntica).
3. Reescrever header/eventos por fase (Fases 2–6 do plano).
4. Manter toggle Vegas/Premiere.
5. Testes unitários de rects + golden screenshots (manual).

**Critério de saída:** header full/minimal/collapsed idênticos ao Vegas 23 dark; hit-test 100%.

### Fase G — Edição core (depois de A–E) (4–6 semanas)
1. Máscaras animadas (paridade).
2. Track Motion (reaproveitar transform da Mesa).
3. Expanded Edit Mode / Trim Start–End.
4. Multicam sync por áudio.
5. Timeline aninhada (projeto como mídia).

### Fase H — Ecossistema (só depois de G)
1. EDL/FCPXML import/export (AAF/OMF por último).
2. Scripting (Lua ou Python) — **só se houver demanda real**.
3. Docs/comunidade (tutorial, guia de plugins, presets).

**Mesa 3D:** manter como módulo experimental. Não prometer "Classic 3D" em 1.0 a menos que haja tempo após Fase G. O risco de scope creep aqui é alto.

---

## 7. Prioridades imediatas (próximos 30 dias)

Ordem sugerida (maior impacto / menor risco primeiro):

1. **Auto-recovery pós-crash** (1–2 dias, alto impacto).
2. **Indexação O(1) por id** (2–3 dias, baixo risco).
3. **Mover lógica inline de `Project.h` para `.cpp`** (3–5 dias, baixo risco).
4. **`NativeFx.h` para efeitos nativos** (1 semana, alto impacto em paridade).
5. **`tst_audiofx_parity` + decisão de DSP canônico** (1 semana).
6. **Completar Fase 0 do plano de faixas** (depende do usuário fornecer screenshots).
7. **Cobertura + sanitizers no CI** (3–5 dias).

**Não fazer nos próximos 30 dias:** novas features de edição, Mesa 3D, scripting, AAF/OMF, novos efeitos.

---

## 8. Métricas de sucesso (para saber se o "norte" está certo)

| Métrica | Hoje | Alvo (90 dias) |
|---|---|---|
| Crash em uso normal (por hora) | ? (medir) | 0 |
| Cobertura do kernel | 15% | ≥50% |
| Warnings com `-Wall -Wextra` | ~80 | 0 |
| Tempo de abertura de projeto 4K | ? (medir) | < 3 s |
| Tempo de salvamento de projeto 4K | ? (medir) | < 1 s (async, não bloqueia UI) |
| Efeitos nativos com teste de paridade | parcial | 100% |
| Tempo de compilação (clean, release) | ? (medir) | −30% |
| Testes verdes no CI | ? | 100% (incl. sanitizers) |
| Auto-recovery após crash | não | sim |

**Regra:** se uma métrica não for medida, ela não existe. Adicionar medição antes de otimizar.

---

## 9. Anti-padrões a evitar (lições do próprio roadmap)

1. **"Feature entra, teste depois"** — o roadmap diz "nenhuma feature sem teste e sem paridade". Cumprir.
2. **Dois caminhos de render "quase iguais"** — extrair avaliador único.
3. **Dois DSPs "quase iguais"** — decidir canônico.
4. **Header god com lógica inline** — quebrar.
5. **Testes que listam fontes na mão** — alvo headless.
6. **Otimização por chute** — medir primeiro (`PreviewProfiler`, benchmark).
7. **Pixel-perfect antes de estabilidade** — usar toggle e rollout gradual.
8. **Scope creep na Mesa/composição** — manter experimental.
9. **Ignorar a promessa do README** — ou atualizar o README para refletir o que o app realmente é. Recomendação: atualizar o README ("editor não-linear para Linux, workflow rápido estilo Vegas") em vez de fingir simplicidade.

---

## 10. Conclusão

O Pierrot tem **fundação técnica acima da média** para um projeto pessoal: camadas, testes, crash reporter, paridade testada, schema versionado. O que falta não é mais feature — é **disciplina de engenharia**: congelar escopo, fechar os buracos de cobertura/paridade/performance, e só então voltar a construir.

O "norte" não é "ser o Vegas Pro 23 no Linux" nem "ser o Final Cut Express". É:

> **Ser o editor não-linear mais rápido e mais confiável para Linux, com workflow estilo Vegas, paridade garantida entre preview e export, e zero perda de trabalho — numa base de código que um desenvolvedor consegue manter.**

Se o projeto mantiver essa frase como filtro de decisão, as escolhas ficam fáceis: o que aumenta confiabilidade e velocidade entra; o que aumenta superfície de bug (Mesa 3D como promessa, scripting, AAF, SDI) fica para depois ou não entra.

**Próximo passo concreto:** iniciar a Fase A (congelamento + sanitizers + cobertura) e, em paralelo, coletar as 12 screenshots do Vegas Pro 23 para destravar a Fase F. Sem as screenshots, a reestruturação visual fica em placeholders e vira retrabalho.

---

*Gerado com base na leitura do repositório em 2026-11-27 (branch `feature/vegas-tracks-visual`). Documentos de referência: `ROADMAP.md`, `FEATURES.md`, `Arquivos/Relatorios/*`, `Arquivos/Arquitetura/Tracks-Vegas23-Plano.md`.*