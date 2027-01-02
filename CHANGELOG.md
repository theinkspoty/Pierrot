# Changelog

## 0.9.1 alpha — Text Animator + Express (2027-01-02)

**65 commits desde o v0.9.0alpha.**

### Text Animator — animação de texto estilo After Effects / Motion

- **Text Animator** (4418bc9): o que faltava pra chegar no nível AE/Motion.
  Modelo `TextAnimator` + `kfTextOffset` no clipe, com **Range Selector**
  (início/fim/deslocamento) baseado em **caracteres, palavras ou linhas**.
  O render passa a desenhar **unidade por unidade** (glifo/palavra/linha),
  aplicando a propriedade em cada uma — Opacidade, Posição Y, Escala e
  Tracking. Serializado no `.Blanc` (retrocompatível).
- **Preview e export animados**: o export gera **sequência image2** (um
  quadro por frame), mesmo caminho do velocity envelope — um PNG estático
  não anima.
- **8 presets** na categoria *Texto (incompleto)*: Máquina de Escrever,
  Cascata, Fly In, Pop por Palavra, Tracking In, Revelar por Linha,
  Palavras Aleatórias, Saída: Apagar.
- **Editor de texto** com alvo por ID (não ponteiro cru — o restore do
  undo não deixa `Clip*` pendurado), `resyncFromModel`, `flushPendingUndo`
  e coalescência do push de undo (700 ms).

### Correções de regressão

- **Cards da timeline atravessavam a régua** (c4a2c58): `setClipPath` usava
  `Qt::ReplaceClip` e **substituía** a barreira `y >= kRulerH` do
  `renderScene` — com a view rolada, o card cortado no topo era pintado
  por cima da régua e do zoom. Agora `Qt::IntersectClip`.
- **Roda da paleta não descia e ainda ia pro lado** (849506d): a
  `paletteHost` do `fe4e208` igualava o widget à viewport (range zero) e o
  fallback de eixo mandava a roda pro horizontal. Agora a toolbar vai direto
  na `QScrollArea`, orientação vertical fixa e `wheelEvent` padrão do Qt.
- **Posição do vídeo oscilava com clipe de texto por cima** (c7336c1): o
  caminho rápido centralizava com `QRect::center()` (inteiro) e o composto
  com `acc.width()/2.0` (double) — 0,5px de diferença que aparecia exatamente
  quando o texto forçava o caminho composto. Centro em double, uma vez só.
- **Marquee sobrevive a scroll/zoom durante o arraste** (4f4112f); **agulha
  nova e overlays recortados à área de conteúdo** (2906a04); **tinta do
  cabeçalho sempre clara + borda em chevron** (9aa7373).

### Dock de Ferramentas

- Paleta **densa e centralizada** (a80b2c4), travada em **38 px** (87e75b5),
  **com scroll** e eixo que acompanha a forma da dock (0bf2b23), entrada no
  menu **Exibir** (17623a0), roda anti-bug com fallback de eixo morto
  (f8860cd).
- **Seleção múltipla move junto na troca de faixa** (0ef8080): arrastar pra
  cima/baixo leva todos os selecionados com o **mesmo delta de faixa**
  (mantém o intervalo entre si, nada empilha, multicanal continua em faixas
  distintas).

### Express e OFX — a auditoria virou correção

- **Fase 0: o parâmetro editado passa a chegar ao plugin** (dbad0a0) —
  `paramGetHandle` agora resolve a instância (C1), `describe()` materializa
  `tempStorage → props` (C2), `paramIndex = j` (C4), cor lê `fx.params` e o
  scan ganhou default RGB (A5), 2D parseado do `"x,y"` (A6).
- **Fila de exportação passa a exportar com os efeitos** (ExportBake,
  0e83598) — até então a fila chamava só `buildCommand` e exportava **sem**
  bake; gate corrigido pra incluir efeitos **só-nativos** (Wave/TV/Glow/
  VHS/GameBoy…), que ficavam fora.
- **Fase 1**: `dlclose` por **handle aberto** (C3 — matava N× o que abriu1×),
  `propGetString` sem dangling (A12), `paramGetValue` devolve erro honesto
  em tipos não suportados (A10), `rebuildTabs` deleta as páginas (C5).
- **`tst_ofx_plugins`** (c17f7f0): teste de integração com os bundles
  reais, que **prova o C1** — hoje roda com SKIP e aviso "C1 ABERTO".
- **Auditoria versionada**: `Relatorio-Auditoria-Ofx-Express.md` (5 críticos,
 14 altos, plano de fases).

### Recursos novos

- **Dock Fundos** com loops animados bakeados em mp4 (f5651db).
- **Relink de mídia**: tela de mídia faltando + re-apontamento em lote e
  **remover do projeto** o que não se quer (8e2a41c).
- **Teclas D e F** excluem o clipe antes/depois da agulha (configuráveis,
  9086936).
- **Docks experimentais**: Fundos vira opcional (Configurações → Geral);
  Mesa, Velocidade e Pivot escondidas dos usuários (42cf206).
- **Look Peaky Blinders** (e500ca3) · **Editor de Curvas** reformado V1–V6
  (e3eec13) · **Pantalone**: gizmos + losango, zoom, nudge (4c25afe),
  pisos e prioridade na barra inferior (a4abf88) · **Configurações** S1 +
  PJ1/PJ2 (650742e) · **Sobre** com arte fixa e AboutDialog (fe4e208,
  cd02522) · **mascote** na tela de boas-vindas (b02821c).
- **Sons de interface** (0e83598): inicialização, erro na exportação,
  export concluído e mídia não localizada, com toggle em Configurações.

### Visual e identidade

- **Losango** nos thumbs da timeline e cor por propriedade no Pantalone
  (de5ca8c) · **ícones normalizados** (20f0e18) · **faixa de seleção**,
  minimizado Vegas e Slim Pass já na0.9.

### Idiomas e documentação

- **EN a 100%** (869571e) — débito de159 strings quitado; **nenhuma macro
  dentro de `tr()`**, com gate que impede regressão (49d63fe); pares EN/JA.
- README com mascote e lista de recursos, FEATURES em v0.9.1.

### Conhecido e adiado pra0.9.2

- **C1 do OFX ainda aberto** — causa raiz identificada (o plugin passa
  `&inst + 32`, que cai dentro do `QString pluginId`); o teste
  `tst_ofx_plugins` acusa. **Latente**: sem o C1 o parâmetro não chega ao
  plugin, então o A7 (contaminação entre clipes) também não se manifesta.
- Fase 1 restante (A8, A9, A13, A1), Fase 2 (A3, A4, A11, A14 — paridade
  preview × export), Fase 3 (undo no Express).
- Text Animator incompleto: `Blur In`, ligar OFX/Mesa (hoje1 PNG estático).
- Plugin **Lainka é binário Windows** — não carrega no Linux.

---

## 0.9 alpha — Aurora update (2026-12-18)

**41 commits desde o v0.8** — a maior atualização do projeto até aqui
(PR #18 com31 commits +10 na main: versão, documentação, CI e suavidade).

### Aurora — atualização visual (PR #18)

- **Header estilo Vegas** — slider + menu no cabeçalho com **Vol/Pan**
  integrados (4c0f90a); **preview compacto** com header fundido (8517800);
  **minimizado estilo Vegas (36 px)** e **Slim Pass (A+B+C)** (cb1ad50).
- **Mixer reformado em cards** com chip numerado (70e76d3,8517800) e
  **Program Monitor em duas linhas** (70e76d3).
- **Escala tipográfica**, tema sem valores hardcoded, **reforma Tier1**,
  **block view** e **lanes** da timeline (37da223).
- **Dock de efeitos em dois painéis** com arte da thumb (bec2d45) e
  **miniaturas de preview dos efeitos (#23)** + **Slim D** (24d9b8f).
- **Efeitos retrô completos**: **VHS Simulator** (#24, cd8caba) — head
  switch, tracking, wow & flutter, bleed, dropout, OSD — + polimento §7
  da aparência · **Nintendo Game Boy** (#33) e **Fantasma de Fósforo** (#36)
  (8f96201) · **Televisão480i/Interlacing** (#32) e **PlayStation1** (#30,
  quantização `psxBits`3–8 bits + dithering) (77089ca).
- **Technicolor reformado** + mínimo do slider global (78898c6,4c0f90a);
  **faixa selecionada branca** e fix de menus fechando com ação fantasma
  (fbe8f75); **tooltip do ímã** coerente com o arraste magnético (1f9e547).
- **Identidade**: banner do README, ícone novo `pierrot.png` + `.ico`
  multi-tamanho com qrc atualizado (00cd0cf, cdad27e).

### Renderização — Capstano e reparos do export

- **Capstano (F1)** — dono único do ffmpeg: um só `QProcess` por
  aplicação, **watchdog de8 GB** com cancelamento que **preserva segmentos
  já gravados**, **log por segmento** (`Segmento N/15`) com retomada
  (`já gravado — pulado`) e interface única de erro (`EXIT=`) (5bddf4a).
- **Segmentação S3/F2 + F3** — export em segmentos com barra de
  progresso, saneamento de PTS e **capa de áudio** (2de6870,5bddf4a);
  fix do **E2BIG**: `-filter_complex` partido em pedaços de≤96 KB
  (276 clipes =209 KB quebravam o `exec`).
- **Motor único de texto** (a0d51a3) — texto sempre em PNG no export
  (paridade preview×export), **opacidade no alfa** (não no fundo), folga
  de cadeia e fim da **réplica dos5 textos** com bake (22bc344).
- **Empilhamento por faixa, janelas `enable` para fora** e **hold no
  preview** (f42fdf8) — cortes nas bordas não perdem mais camada.
- **Teto de `-filter_threads=8` medido** (default: timeout300 s sem I/O;
 4→68,6 s ·8→53,8 s ·12→49,8 s). Fades em36,2 s e533,7 s confirmados
  como intencionais (f1898ad).

### Suavidade de render (branch `feature/suavidade`, no pacote da0.9)

- **Motion blur no export (A)** — projetos **com animação** renderizam a
  **2× a taxa do projeto** e voltam com **média de pares**
  (`tblend=all_mode=average,fps=FPS`): borrão de movimento e passos de
  posição2× mais finos. Custo:2× só onde há movimento (projeto parado =
  caminho idêntico ao anterior).
- **Grão de posição1 px (E'')** — os9 `overlay` recebem `format=rgb`
  (o `normalize_xy` do ffmpeg não mascara mais o bit de chroma;
  `vf_overlay.c:89-94`, ticket #7819) e a posição passa de nearest-even
  (`2*floor`, erro≤1 px) para `floor(v+0.5)` (inteiro mais próximo,
  erro≤0,5 px) — inclusive nos slides.
- **`numV()` — precisão da curva** — valores de keyframe com6 casas em
  `kfExpr` (antes `num()` de3 casas colapsava o fundo da curva Bezier em
  inclinação zero `0.658+(0.658-0.658)*…` e congelava~8 quadros do zoom
  no meio da animação) + testes em `tst_exporter`.
- **Medição**: baseline em
  `~/Pierrot-medicoes/relatorios/suavidade-baseline-20261217.md`; em teste
  de60 fps o render saiu **3,1× realtime** com pan congelando18,2% (era36%).

### Áudio

- **Reverb LS (plate)** + **Pitch Shift granular** — modelo completo
  (074f414); caminho A do **Reverb EX por convolução** no preview; a
  convolução do EX foi **removida** como base para reestruturação segura
  (revert dc4c62c).
- **Mixer +12 dB** para áudios baixos e **ímã magnético** no arraste de
  clipe (d85f54a).

### Estabilidade e CI

- **SIGABRT ao abrir áudio no Source** —4 defesas no seek (dfb4828).
- **Compatibilidade Qt6.4** (CI ubuntu-24.04): `QVector::assign` não existe
  antes do Qt6.12 → construtor (5 ocorrências no Reverb LS) e **underflow
  de `size_t`** no `tst_lynxdsp` (loop iniciava em `i=1` e lia `buf[i-2]`)
  — a CI vermelha desde14/12 volta a verde.
- **Worker do conform** descarta pedido de arquivo inabriível; **dedupe**
  do aviso de plugin OFX quebrado.

### Documentação

- **README revisão1.1** — inspirações de hardware declaradas (VHS,
  Game Boy, PS1, TV480i), **Laartman v0.5** (versão real + correções),
  **Capstano** documentado (origem no capstan do VCR: transporte preciso),
  seção de efeitos (nativos `.ofx` + hardware) e origem das inspirações
  ("estudadas para entender, nada foi copiado").
- **IS-PRT-000/001 revisão1.1** + registro do segundo lote; caderno de
  polimento com o bloco pedido pelo dono.

### Versão

- `PIERROT_VERSION` → **0.9**; caixa **Sobre** com versão e link do canal;
  AppImage default atualizado.

---

## 0.8 (2026-10-20)

### Interface — tradução em inglês (2026-10-21)

- **Inglês implementado de verdade** — a opção "Inglês (v0.7.5)" existia no
  combo de idioma desde 0.7.5, mas `savedLanguage()` devolvia `"en"` e
  `main.cpp` não instalava tradutor nenhum: escolher inglês não mudava nada
  e a UI continuava em pt-BR. Agora há `src/ui/core/EnTranslator.{h,cpp}`
  (mesmo desenho do `JaTranslator`: tabela estática embutida, sem
  lupdate/lrelease) e o tradutor é instalado em `main.cpp` antes de criar
  qualquer janela.
- **Cobertura de 100%** — 1271/1271 strings do código traduzidas
  (verificado por `tools/i18n/check_i18n.py`): menus, painéis, timeline,
  exportador, ajustes, presets Lazzi, textos de decisão, mensagens de
  erro e tooltips.
- **Tooling de i18n consertado** — `tools/i18n/strings.txt` guardava só o
  *primeiro literal* de cada `tr()` concatenado, enquanto o Qt entrega a
  string **concatenada** em runtime. Isso fazia as traduções de textos
  compostos (com `\n`) nunca casarem. Novo `tools/i18n/extract_strings.py`
  extrai o literal cru e concatenado (chave idêntica à do runtime).
- **Separador dos arquivos de pares: `|||` → TAB** — o `|||` era ambíguo com
  chaves que terminam em `|` (ex.: `▶|`), que corrompiam a tabela.
- **Geradores `gen_ja.py`/`gen_en.py` unificados** em `tools/i18n/i18n_common.py`,
  com `EXTRAS` do JA removido (as strings já estão no `ja.part1.txt`) e
  validação relaxada para traduções sem string correspondente no código.
- **`fromUtf8` também no valor** — chaves/traduções com escape de byte `\xHH`
  (ex.: a seta `→` em "Clique direito na timeline") agora usam
  `QString::fromUtf8`; em `QStringLiteral` (u"") o escape viraria code point,
  não byte UTF-8.
- **`check_i18n.py`** — verificação de integridade: `strings.txt` em dia com
  o código, tabelas geradas sincronizadas com os arquivos de pares e
  cobertura por idioma.
- **Combo de idioma** — "Inglês (v0.7.5)" → "Inglês"; a dica agora diz que
  japonês e inglês já estão disponíveis.

### Estabilização (2026-10-21) — campanha "corrija tudo"

- **Sessão longa agora encerra sozinha** — o `quit()` do autoplay morria
  contra um loop aninhado do Qt (pause de áudio/PipeWire) e o loop principal
  seguia vivo (EXIT=124 em toda sessão >~60 s). Fix: thread destacada
  martelando `quit()` a cada 200 ms até o processo morrer.
- **Métrica de cache religada** — o JSON lia `m_frames.back()` (registro do
  último tick, sem carimbo de worker); contadores são cumulativos → agregação
  por MÁXIMO (cacheHits/cacheMisses e droppedTotal). Estresse passou de
  0/0 para 1734 hits / 4877 misses.
- **`t` negativo no frameReady** — projeto com `in: -1,73` (trim além da
  head) viajava negativo e o export mandava `-ss -1.7` pro ffmpeg. Clamp em
  5 camadas: carga (`clipFromJson`), consumidor (`clipSrcTime`), trimmer,
  insert/overwrite e export (`-ss ≥ 0`).
- **Aviso de decode lento com CAMINHO** — `qWarning "[worker] decode LENTO
  >500ms → arquivo"` sempre (antes era métrica anônima); capturou na hora o
  culpado de 1,4 s (arquivo 2048×1152 sem proxy — limiar 2560).
- **Dedupe do aviso de plugin OFX quebrado** (uma vez por sessão).
- **Flake do tst_sourcepool** — testes de LÓGICA (sourcepool, framepipeline,
  encoder) agora rodam com `PIERROT_GPU=0` (o abort só aparecia sob carga de
  GPU mista; 13 rodadas limpas; os testes que cobrem hw seguem com VAAPI).
- **TSan pela primeira vez: código do projeto LIMPO** — 62 relatórios, zero
  com código nosso nos blocos de acesso (todos Qt/libav não instrumentados).
  `tests/tsan.supp` + receita documentada (GPU=0 no concurrency evita um
  CHECK interno do TSan).
- **Harness de scrub** — `pierrot --scrub <projeto> [--seconds] [--json]`:
  saltos determinísticos do playhead (250 ms) espelhando a fiação do mouse,
  com `PlaybackEngine::profileStep()` para o profiler gravar sem playback.
  No estresse: 177 saltos / 161 viradas / 0 pretos.
- **`tst_realmedia`** — fixture de mídia real (VFR, TS, vertical, AV1) em
  `tests/media/` (gitignored; vazio = testes pulam). Lacuna do relatório §6.
- **Migração dos call sites para a fachada**: 22 → 9 arquivos incluem o
  header do motor. Fachada estendida (`frameCacheIndex`, `usesHardware`,
  `audioPeaks`, `MediaInfo.audioChannels`, tipo `FFmpegAudioPeaks` movido
  para `Decoder.h`) sem tocar nos tokens proibidos pelo invariant test.
  Stayers por design: SourcePool/FramePipeline/MesaRenderer (infra do pool),
  MediaCache/FrameWorker/UiDecode/Pantalone/Pivot (gestão de memória).
  SourceMonitor/Trimmer agora injetam `DecodeOptions.hardwareAllowed` em vez
  do setter proibido.

Ver: `Relatorio-Correcoes-2026-10-21.md`, `Relatorio-Stress-Teste-de-Potencia-2026-10-21.md`
e `Relatorio-Testes-Video-Detalhado-2026-10-21.md`.


Release de **fechamento da transição Laartman v0.4** — o motor de codecs agora
só decodifica (núcleo congelado L0–L3; pool/prefetch/posse são política L4 do
Pierrot) —, suporte a japonês, tema Japan 95, 48 presets de animação e correções
de desempenho/robustez. Naipe continua **alpha**.

### Decode — fechamento da transição v0.4 (Fases 3+4)

- **`PacketReader` integrado ao caminho de vídeo (L0)** — o decoder lê os
  pacotes de vídeo via `PacketReader` (thread de I/O à frente, buffer de 32,
  **contexto de demux próprio**) em vez do `av_read_frame` síncrono do demuxer
  compartilhado. Se o disco engasga, o decode continua até esvaziar o buffer;
  o `cancel` cooperativo chega ao `read()` do reader e aborta a espera em
  ~20 ms (antes o decode travava esperando o disco). Imagens (single-frame)
  ficam no demuxer síncrono (um pacote não ganha nada com thread; image2 é
  frágil). Se a abertura do reader falhar, o caminho de vídeo cai no demuxer
  compartilhado (comportamento antigo) — nunca bloqueia o `open()`.
- **Vídeo e áudio em paralelo na mesma instância (Fase 3)** — com o vídeo no
  contexto próprio do `PacketReader`, `decodeAudio()`/`seekAudio()` deixam de
  pegar `m_mutex` no caso comum: só `m_audioMutex` os separa e os dois caminhos
  decodificam sem esperar um ao outro (a cadeia `m_mutex → m_audioMutex` só
  permanece quando o vídeo COMPARTILHA o demuxer — imagens/fallback —, via
  `lockAudio()` com revalidação para não correr com `frameAt`). Novo teste
  `videoAndAudioDecodeConcurrently` (mesma instância, duas threads, seek+PCM)
  trava o CI se houver deadlock.
- `PacketReader.cpp` entrou nas fontes de todos os testes que compilam o
  motor diretamente (CMakeLists).

### Preview — descarta resultado de worker para clipe já inativo

- **Resultados obsoletos do worker são rejeitados no handleFrameReady** —
  um frame entregue depois que o playhead saiu do clipe (corte/scrub no
  meio do decode) era válido para o alvo ANTIGO; agora é descartado (o
  FrameCache L4 guarda o decode por path/t/maxWidth — nada se perde).
  Evita lixo no cache de camadas e pinturas com conteúdo de posição
  vencida. (Ideia da branch `fix/preview-stale-frame` — cujo commit
  apagava o PreviewWidget.cpp inteiro; reimplementada limpa no main.)

### Preview — textos respeitam a hierarquia das faixas

- **Textos entraram na pilha de camadas** — antes eram desenhados num passo
  separado, POR CIMA de todas as faixas, ignorando a ordem: um texto numa
  faixa baixa cobria o vídeo das faixas de cima. Agora cada faixa
  contribui, de baixo para cima, com: clipe de mídia → texto ANEXADO ao
  clipe → texto INDEPENDENTE da faixa; e todo texto ativo força o caminho
  do composto (o rápido não tem hierarquia). Texto continua sempre em
  SourceOver. Validação: projeto com texto embaixo + vídeo em cima loga a
  ordem [TEXT, vídeo] no PIERROT_COMPOSE_DEBUG.

### Pipeline — prefetch de frame0 latest-wins (sem descarte)

- **Pedido de frame0 durante prefetch em voo NÃO é mais descartado** — vira
  o alvo "latest-wins" e é despachado assim que o voo atual terminar
  (`FramePipeline::m_prefetchPending`). O descarte anterior fazia o corte
  pagar open frio: o chamador marcava "requested" e podia não re-pedir no
  próximo tick (o aviso do commit caa9816 diagnosticava exatamente isso).
  O worker continua serial (um frame0 por vez); o alvo converge sempre para
  o corte MAIS PRÓXIMO. `tst_framepipeline` cobre o encadeamento.

- Worker de camadas não rouba mais pedidos do topo (`kickFrameWorker`):
  com o topo lento (animação/efeitos), os clipes de baixo ficavam sem
  quadro porque um pedido do topo parado na fila era mandado ao worker
  dedicado de camadas.

### Preview — mídia gerada + cortes: preto e frames perdidos

- **Mídia do gerador não desaparece mais** — o caminho do sólido no
  `updateFrame` nunca carimbava `m_shownClipId`, então a guarda de posse
  derrubava o quadro: carência de 250 ms e depois **PRETO fixo** em clípes
  gerados (cor/gradiente/checker/noise). Carimbo adicionado + memo
  `generatedFrameCached`: o `generatorFrame` (quadro cheio, UI thread)
  rodava a CADA tick no topo e a CADA rebuild do composto nas camadas —
  agora é memoizado por (id, tipo, cores, células, tamanho) — editar
  qualquer parâmetro invalida sozinho — com teto de 64 entradas (poda total
  ao estourar; evita acúmulo de quadros cheios na sessão).
- **Carência do corte: condição de estado, não prazo** — a janela de 250 ms
  virou "segura o último quadro ENQUANTO o primeiro do clipe novo não chega,
  com teto de segurança de 700 ms" (rede contra decode que falhou de vez).
  O corte fecha quando o frame chega, não no relógio: some o preto em todo
  corte com decode não instantâneo, sem prometer cobertura de pior caso.
- **Primeiro frame de clipe NOVO nunca é rejeitado em reprodução** — a
  tolerância de 3 frames (`handleFrameReady`) jogava fora o frame0 atrasado
  da virada (ele CHEGA atrasado por definição) e pedia decode de novo =
  preto prolongado + frames perdidos. Clipes novos aceitam uma tolerância
  própria de 0,5 s (limitada: o começo atrasado do clipe certo é melhor que
  preto, mas nunca se exibe um trecho muito distante, como no antigo 1,5 s).

### Preview — preto na virada do corte (carência de 250 ms)

- **Último quadro segurado na carência do corte** — a correção de posse
  (só desenhar m_frame quando o clipe do topo é o dono) trocou o "frame de
  outro clipe" por PRETO em toda virada de corte cujo decode do clipe novo
  não chegava no mesmo tick (open frio, disco lento = "tudo preto ao passar
  por um corte"). Agora, por ~250 ms após o topo mudar de clipe, o último
  quadro do clipe ANTERIOR (transform neutro) continua na tela — padrão de
  todo NLE — tanto no caminho rápido quanto na camada do topo do composto;
  após a carência, fundo honesto até o frame chegar.

### Preview — animação: tremida, congelamento e frame stale de outro clipe

- **Cache do composto agora é chaveado pelo playhead EXATO** — a chave era o
  índice de frame (quantum 1/fps), mas a animação (kfValue: opacidade,
  transform, texto) é função do playhead exato de cada paint. Dois paints no
  mesmo quantum desenhavam a fase VELHA da animação e depois pulavam um
  quantum inteiro (tremida); com quadros lentos/repaints, a fase velha
  ficava presa na tela (congelamento de vídeo/imagem/texto animado — o pivo
  relatado no teste). Agora cada playhead re-avalia a animação; o cache só
  serve repaints no mesmo playhead exato.
- **Posse do quadro no fast-path** — `m_frame` só é desenhado quando o clipe
  do topo é o DONO (mesmo `clipId` que o worker entregou, guardado em
  `m_shownClipId`). Na virada de corte, até o decode do clipe novo chegar,
  `m_frame` ainda era o frame do clipe ANTIGO e era exibido com o contexto
  do novo — "a imagem congela e puxa animações/conteúdo de outros clipes".

### Decode — correção de corrupção de heap (issue #11)

- **Defesa contra o estouro do kernel AVX2 do swscale (yuv→rgb)** — em
  larguras não múltiplas de 16 (360, 1080 vertical…), o kernel asm do
  libswscale escrevia **32 bytes de pixels além do fim do QImage**: o glibc
  abortava com `malloc(): corrupted top size` no 2º frame e o app quebrava
  (os "travamentos"/crash do Gumduckk no vídeo AV1 360×360 do issue #11 —
  reproduzido com qualquer codec, o AV1 só tinha a largura certa). Bug
  conhecido do FFmpeg (trac #9331/#10514; medido no FFmpeg 7.1). A defesa
  (`swsScaleToRgba`) dá às linhas do destino sobra alinhada quando a largura
  é ímpar — o estouro cai dentro do buffer — e copia as linhas visíveis;
  larguras múltiplas de 16 (a maioria) seguem sem cópia. `tst_decoder_api`
  ganhou `oddWidthDecodeStaysClean` (fonte 360×240,40 frames + determinismo).
- Nota: os travamentos de *edição* em muitos clipes pequenos do mesmo issue
  são da classe de falha do pool antigo (754 → 0 na 0.8, Fase 1) e já estavam
  corrigidos; esta correção mata a parte de crash/corrupção.

### Projeto — grupos de versão do .Blanc (one-way com Laartman v0.4)

- **`formatGroup` no .Blanc + `schemaVersion` 2** — o arquivo carimba o grupo
  legível (`0.8`; patch versions 0.8.1, 0.8.4… compartilham o mesmo formato)
  além do `schemaVersion` (autoridade máquina). `schemaVersion` 2 marca a
  fronteira do grupo 0.8 / era Laartman v0.4.
- **Projetos antigos (0.7 ou anteriores ao versionamento) são CONVERTIDOS** —
  ao abrir, diálogo: "Seu projeto usa uma versão antiga do Laartman… Deseja
  converter e salvar agora?" (Continuar/Cancelar; cancelar mantém o projeto
  atual intacto). Confirmado, migra e já regrava o arquivo no formato novo —
  o backup rotativo (`~/Pierrot/backups/`) preserva o original. A conversão é
  **one-way**: convertido, não abre mais no Pierrot 0.7.
- **Projetos de grupo MAIS NOVO são RECUSADOS** — `fromJson` devolve `false`
  sem carregar nada (antes era "parse defensivo" com campos ignorados — a
  receita de corrupção silenciosa). Janela explicando o schema/grupo e
  pedindo atualização do app. `tst_serialization` ganhou
  `newerSchemaIsRefused` e `oldSchemaIsAcceptedAndMigrated`.
- Nota: o 0.7.1 já distribuído segue com o comportamento antigo (carrega com
  aviso no log) — binário shipado não se corrige; a recusa vale de 0.8 em
  diante.

### Estrutura — camadas por estabilidade em `src/laartman/`

- **Subpastas por camada** (ver `src/laartman/README.md`): a raiz fica só a
  fachada pública `Decoder.h/.cpp` (L3 — o que mexeremos muito); o motor de
  decode congelado foi para `core/` (`FFmpegDecoder*`, `ErrorConceal`); demux
  e leitura foram para `io/` (`Demuxer`, `PacketReader` — camada mais funda).
  Consumidores incluem `laartman/core/…` hoje; o alvo é todos usarem só a
  fachada da raiz (migração de call sites pendente).

### Interface de leitura (§8.8)

- **A leitura ganhou um contrato substituível.** Novo `MediaReader` no header
  público: a superfície mínima que um leitor de mídia oferece (abrir/fechar,
  identidade, cadência, `frame`/`frameDecoded`, áudio). `Decoder` passa a
  implementá-lo (`class Decoder : public MediaReader`), sem mudar nenhuma
  assinatura usada hoje — os call sites seguem iguais. Guarde um `MediaReader*`
  e a implementação pode trocar sem tocar no Pierrot. A sondagem
  (`probe`/`isAnimatedImage`) fica estática em `Decoder`. Teste
  `decoderSatisfiesReaderContract` prova que ler só pela interface devolve o
  mesmo quadro que o acesso direto.

### Paridade preview↔export (§8.7)

- **O que se vê é o que se exporta, agora com prova automática sobre mídia
  decodificada.** O `tst_export_pipeline` já comparava geradores; agora também
  gera um conjunto fixo de arquivos de origem (h264 e mpeg4, 4:2:0) e exige que
  o frame do caminho de **preview** (fachada + `FrameCache` de L4) e o do
  caminho de **export** (decoder direto, como `ProjectExporter`/`LainkaRenderer`)
  sejam idênticos no mesmo instante e largura. Também confirma que o cache de L4
  (hit no segundo toque) não altera um pixel. Pulado se não houver `ffmpeg`.

### Erro tipado (§8.3)

- **`frame()` deixa de ser ambíguo** — a imagem nula confundia três coisas:
  cancelamento, fim de arquivo e erro. Nova variante `Decoder::frameDecoded()`
  devolve o par `{QImage, DecodeStatus}` (Ok/Eof/Cancelled/Error), sem vazar o
  FFmpeg para a superfície congelada. O motor (`FFmpegDecoder::frameAt`) ganhou
  um out-param opcional `FrameResult*` que a fachada traduz 1:1; os call sites
  existentes não mudam (o parâmetro tem default). `frame()` continua como
  atalho. Teste `typedFrameReportsStatus` cobre Ok/Cancelled/Error.

### DecoderMetrics (§8.5)
- **Instrumentação fora da superfície pública do núcleo** — os contadores de
  open/seek/discard/work eram `static` públicos do `FFmpegDecoder` (estado
  GLOBAL mutável exposto pelo núcleo, contra o invariante 2 do plano v0.4).
  Saíram para `laartman/core/DecoderMetrics.h` (header INTERNO, não a fachada):
  o núcleo só chama `record*()` nos pontos quentes; overlay e profiler leem de
  `DecoderMetrics::instance()`. Fica no núcleo (e não em colombina/L4) porque
  `colombina` depende de `laartman`, nunca o contrário — pôr em L4 inverteria
  as camadas. Custo no caminho quente idêntico (store/fetch_add relaxado).

### FrameCache (§8.4)

- **Budget de memória em bytes** — o `FrameCache` tinha só um teto de
  CONTAGEM (`maxEntries=120`). Em SD isso são ~60 MB, mas em 4K chega a ~4 GB.
  Agora há também `maxBytes` (0 = sem limite): a evicção LRU roda enquanto
  QUALQUER teto for excedido, então o cache não estoura nem em contagem (muitos
  quadros pequenos) nem em memória (poucos quadros gigantes). O teto global é
  dimensionado via `PIERROT_FRAMECACHE_MB` (padrão 512 MB); `bytes()` expõe o
  uso atual para diagnóstico.

### Probe (§8.6)

- **Memo de `probe()` por `(caminho canônico, mtime, tamanho)`** — o probe
  abre o container e chama `find_stream_info` (caro) e a MESMA mídia era
  sondada repetidamente (media pool, proxy, arrasto na timeline, export).
  Agora o resultado fica em cache no processo; a chave inclui mtime+tamanho,
  então editar/substituir o arquivo invalida sozinho. Limite de 512 entradas
  (o working set de um projeto é pequeno). Arquivo inexistente/sem permissão
  não é memoizado (não fixa resultado vazio).

### Preview / lookahead (pós-Fase 8)

- **Warm-ahead em thread própria (L4)** — o `FramePipeline` agora tem DUAS
  threads: `preview-prefetch` (o frame0 do próximo corte, crítico) e
  `preview-warm` (os clipes N+2/N+3, especulativos). Antes os dois slots
  dividiam a mesma thread: um `open()` frio de ~1,3 s no warm atrasava o
  prefetch crítico do corte e o worker acabava pagando o open na thread do
  decode (o stall de 1,3 s da sessão de referência). Agora o warm não bloqueia
  o caminho crítico.
- **Janela de lookahead maior** — `updatePrefetch` dispara o prefetch/warm de
  até 12 s antes do corte (era ≤5 s): o `open()` frio (~1,3-1,5 s medido, mais
  em disco lento) tem folga para terminar ANTES de o corte chegar.

### Decode (F1 do plano Laartman v3)

- **Fachada pública `Decoder` (L3, Fase 0)** — criado `src/laartman/Decoder.h`
  como a superfície congelada do núcleo: `probe/open/close/frame/seekAudio/
  readPcm/audioFinished/fps`, com o resultado de sondagem em `MediaInfo` e as
  decisões de política injetadas via `DecodeOptions` (`audioStream`,
  `hardwareAllowed`). **Sem** `acquire/release/busy/pool/setHardwareDecodeAllowed/
  releaseBuffers` — nenhuma noção de posse no header público. Hoje é uma
  fachada fina sobre o `FFmpegDecoder` (não muda comportamento); as fases 2–6
  passam a consumir só esta API. `tst_decoder_api` cobre a paridade
  fachada↔motor e falha se algum token de posse/política reaparecer no header
  (invariante 2: "o CI quebra se alguém reintroduzir").
- **GIF/WebP/imagens não tentam mais VAAPI** — decodificar um GIF animado com o
  `hw_device_ctx` VAAPI armado estourava SIGSEGV dentro do `libavcodec`
  (`avcodec_send_packet`). Codecs paletados/single-frame não são decodificáveis
  por VAAPI e não ganham nada com GPU; agora `isImagePath()` (png/jpg/gif/webp/
  tif/svg…) força software no `open()` — mesma classe da issue #3.
- **Pool global de decoders** — agora em `src/colombina/ffmpeg/SourcePool`
  (política L4), **sem lease exclusivo nem flag `busy`**: todo acesso é
  compartilhado e o `FFmpegDecoder` serializa internamente. `acquire()` NUNCA
  devolve `nullptr` por "ocupado" — só se o `open()` falhar. Elimina por
  construção a classe de falha "sem slot/ocupado" (quadro vazio por bloqueio):
  na sessão de estresse de ~150 s eram **754 falhas de pool** espalhadas por
  15 arquivos. Budget único (`PIERROT_DECODER_POOL`, padrão 10) + eviction LRU
  de entradas ociosas (`use_count==1`); sai o mapa **ilimitado** de decoders do
  `MesaRenderer` (risco de RAM em projeto com muitas fontes 4K). O antigo
  `laartman/DecoderPool` (lease + `busy`) foi removido; `MesaRenderer`,
  `FrameWorker`, `FramePipeline` e `PreviewWidget` migrados para o novo pool.
- **Pipeline de prefetch extraído para L4 (`FramePipeline`, Fase 2)** — a
  política de lookahead saiu do `PreviewWidget` para
  `src/colombina/ffmpeg/FramePipeline`: é ele o dono da thread de background
  (`preview-prefetch`), da fila de aquecimento à frente e do estado busy/in-flight.
  A UI (L6) só resolve **quais** caminhos/tempos pedir (`prefetchFrame`,
  `setWarmQueue`, `warmNow`) e consome os sinais `framePrefetched`/`prefetchFailed`/
  `warmed`; nenhuma noção de thread, fila ou ocupado sobra no widget. O antigo
  `ui/monitor/BgPrefetchWorker` foi dobrado no pipeline (worker privado no `.cpp`).
  `tst_framepipeline` cobre a fila (substituída, não acumulada), o prefetch de
  frame0 (serial, devolve o par `t`/`t+step`) e o warm (aquece o pool, limpa o
  in-flight).
- **Demuxer extraído para L0 (`Demuxer`, Fase 3)** — criada
  `src/laartman/Demuxer.{h,cpp}` com responsabilidade única de abrir arquivos,
  descobrir streams, ler pacotes e fazer seek. Separa vídeo e áudio e centraliza
  a lógica de seleção de streams (`findBestVideoStream`/`findBestAudioStream`/
  `resolveAudioStreamIndex`). O `FFmpegDecoder` agora faz **todo** o demuxing
  (open/`read_packet`/seek, vídeo e áudio) através do `Demuxer`, que é o dono do
  `AVFormatContext` (`m_ctx` aponta para `m_demuxer->formatContext()`); o header
  público segue sem vazar os tipos do FFmpeg (`Demuxer` é `unique_ptr` com
  forward-declaration). `audioPeaks()`/`probe()` mantêm o open próprio de tiro
  único. Integrado ao build do núcleo (LAARTMAN_SOURCES).
- **`PacketReader` (L0) — leitura de pacotes à frente** — criado
  `src/laartman/PacketReader.{h,cpp}`: thread dedicada que lê pacotes do arquivo
  e os enfileira num buffer limitado (teto padrão 32, configurável), separando
  I/O de disco do decode. `read()` bloqueante com cancelamento cooperativo;
  `seek()` para a produção, descarta o buffer e reposiciona; `close()`
  idempotente. Componente standalone (dono do próprio `AVFormatContext`), pronto
  para substituir a leitura síncrona do decoder. `tst_packetreader` cobre o teto
  de memória, EOF, seek e cancel.
- **VFR + correção de timestamp (Fase 4)** — o decoder detecta **taxa de quadros
  variável** (`avg_frame_rate` ausente ou bem abaixo do `r_frame_rate`) e passa a
  usar o timestamp real de cada quadro na matemática de tempo: a chave do cache
  de quadros vira uma grade de milissegundos (`frameCacheIndex`) em vez do
  número do quadro por fps médio, eliminando o drift/colisão em arquivos VFR.
  `frameSec()` prefere `pts`, cai em `best_effort_timestamp` (que já considera
  DTS/B-frames) e firma timestamps negativos em 0. `tst_decoder_api` ganhou
  `vfrDecodeIsDeterministic` (VFR gerado por concat 30 fps + 10 fps).
- **`ErrorConceal` (L1) — ocultação de erro pelo último quadro bom** — criado
  `src/laartman/ErrorConceal.h`: classifica o resultado de decode e decide quando
  entregar o último quadro válido (`FrameStatus::Concealed`) em vez de "imagem
  vazia" ambígua, distinguindo `Ok/Pending/Eof/Error/Cancelled` (invariante 3,
  "falha é tipo, não silêncio"). Puro/testável. `tst_errorconceal` fixa a tabela
  de decisão com `AVFrame` sintéticos.
- **FrameCache extraído do núcleo para L4 (`FrameCache`, Fase 6)** — o LRU de
  quadros (120 entradas) **saiu do `FFmpegDecoder`** e virou
  `src/colombina/ffmpeg/FrameCache.{h,cpp}`: o motor não promete mais cache, isso
  é política de L4 (o núcleo só expõe a cadência via `FFmpegDecoder::frameCacheIndex`).
  Chave `(bucket de tempo, maxWidth)`, move-to-front O(1) por `splice`, evicção
  LRU, `getOrCompute()` (acerta ou computa+guarda) e `instance()` compartilhada
  (como `SourcePool`). O overlay passou a ler os contadores do `FrameCache`. Os
  caminhos quentes de L4 (`FrameWorker`, `FramePipeline`) consultam o cache antes
  de decodificar; `frameAt()` sempre decodifica. Sem dependência de FFmpeg (só
  Qt). `tst_framecache` cobre miss/hit, move-to-front, evicção, isolamento entre
  chaves, descarte de imagem nula e `getOrCompute`.
- **`FFmpegEncoder` saiu do núcleo (Fase 7)** — o motor de encode in-process
  deixou `src/laartman/` (que fica só com decodificação) e foi para
  `src/colombina/ffmpeg/FFmpegEncoder.{h,cpp}`. Nada no app o usava (o export
  continua no CLI via `ProjectExporter`); só o `tst_encoder`, que agora linka a
  `colombina`. O núcleo Laartman encolhe e fica simétrico: só decode.
- **Aceitação da reestruturação (Fase 8a) medida, 0 drops** — sessão de
  referência de 150 s (`teste de potencia.Blanc`) com `PIERROT_PERF_JSON`:
  **`droppedTotal: 0`, `skippedTotal: 0`**, 8.791 quadros, `tickRateHz: 58.82`,
  0 falhas de pool (classe eliminada por construção na Fase 1). Corrigido no
  caminho um regressão da Fase 6: `FrameWorker::decodePrefetch` chamava
  `SourcePool::acquire()` sempre, o que abria o arquivo de forma síncrona na
  thread da camada de baixo quando ela compartilhava o arquivo do topo — cold
  open de até 2 s (`stallMaxMs` 2045 ms → **18 ms**). Agora reusa `m_decoder`
  quando `path == m_curPath`. O stall residual (~1,3 s, 2 eventos em 149 s) é o
  cold open no corte, alvo do `PacketReader`/L3 — não é regressão.
- **Build sob sanitizers (Fase 8b)** — nova opção CMake `PIERROT_SANITIZE`
  (padrão OFF) liga ASan+UBSan em compile e link (`-fno-sanitize-recover=all`
  faz o UBSan abortar, para o `ctest` falhar visível). Uso:
  `cmake -S . -B build-asan -DPIERROT_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug`, build
  e `ctest --test-dir build-asan --output-on-failure`. `build-asan/` no
  `.gitignore`. `tests/asan.supp` suprime o ruído do driver NVIDIA
  (`libcuda`/`nvidia_drv_video` alocam globais no `cuInit` e nunca liberam) —
  aplicado só a esses módulos, nunca a funções do Pierrot.
- **UBSan achou overflow assinado nos hashes de EQ (Fase 8b)** — os três
  detectores de mudança de `AudioFxDsp.h` (master, `GraphicEq`,
  `ParametricEqDsp`) acumulavam `key = key*31 + …` em `int`; com muitos
  parâmetros estourava (`1775007360 * 31 cannot be represented in 'int'`). O
  hash só precisa mudar quando um parâmetro muda, então viraram `quint64`
  (wraparound definido). Sem mudança de comportamento audível.
- **`tst_crashreporter` compatível com UBSan** — o teste provoca um SIGSEGV
  de verdade (deref de nulo) para exercitar o handler; o UBSan abortava o
  processo antes do handler rodar. O UB deliberado foi isolado num helper
  `crashHere()` com `__attribute__((no_sanitize("undefined")))`; o resto do
  teste segue instrumentado.
- **Worker dedicado para camadas inferiores (H3)** — segundo `FrameWorker`
  (`preview-layers`) em paralelo com o do topo: em projeto multi-track as
  camadas deixam de "roubar slot" do clipe exibido. Medido no projeto de
  estresse (6 cortes, 6 faixas, 30 s): **1 quadro perdido em 1.761**,
  stalls máx. 61 ms.
- **M2 resolvido** — o LRU de frames do `FFmpegDecoder` virou intrusivo O(1)
  (`std::list` + splice) em vez de QList com rebuild do índice a cada acesso.
- **Métrica de latência do worker corrigida** — quadros do worker de camadas
  não devem mais ser medidos com o timestamp do dispatch do topo (poluía o
  p99 do profiler com latências falsas de ~1 s).

### Configurações

- **Limiar de proxy editável** (Configurações ▸ Desempenho): "Gerar proxy a
  partir de (largura)", padrão 2560 px. Fontes 2K (ex.: 2048×1152) ficavam
  sem proxy e o corte pagava ~1 s de decode do GOP original; com o limiar em
  1920/2048 elas ganham proxy e os cortes ficam lisos. Persistido em
  `proxyMinWidth`; `PIERROT_PROXY_MIN_WIDTH` continua sobrescrevendo na
  largada. Baixar o limiar re-enfileira as fontes conhecidas na hora.
- **`PIERROT_PERF_JSON=/caminho` grava o relatório também no fechamento**
  (antes só o harness `--autoplay` gravava — teste manual não deixava
  métricas). Nota: no Qt 6.8+, logs só saem para arquivo com
  `QT_FORCE_STDERR_LOGGING=1`.

### CLI

- **`pierrot projeto.Blanc`** abre direto no editor, pulando a janela de
  boas-vindas (testes e uso avançado).

### Janelas auxiliares

- **Fechar a janela principal fecha tudo**: preview externo e painel técnico
  (janelas de nível superior da Bancada) são encerrados junto no
  `closeEvent` — antes podiam sobreviver ao fecho e deixar o processo "em
  segundo plano".

### Grão de filme

- **Efeito "Grão de filme" por clipe** (estética de película 16/35mm):
  ruído monocromático animado por quadro aplicado por cima do clipe —
  intensidade (0..1) e tamanho do grão (1..4 px). Presente no painel de
  efeitos, no Express (atributo `filmGrain`/`filmGrainAmount`/`filmGrainSize`),
  no Propriedades do clipe e serializado no `.Blanc` (com teste de
  round-trip).
- **Paridade preview ↔ export**: o export gera `noise=alls=<str>:allf=t+u`
  (ruído temporal uniforme em luminância) no `filter_complex`, reproduzindo
  o mesmo grão desenhado no preview.
- Tradução JP dos novos rótulos incluída.

### Importação de mídia (performance + indicadores)

- **Fim do probe duplicado na importação**: `ProxyManager::probeAndQueue`
  ganhou a forma `(path, hasVideo, width)` que reusa o resultado do probe
  que a importação já fez — antes cada arquivo de vídeo era probeado duas
  vezes, a segunda **na UI thread** (travava a importação de mídia em
  disco lento/rede). Re-enfileirar proxies (preferência do projeto) também
  não re-proba: a largura fica guardada em `m_videoSrcs`.
- **Indicador de proxy na statusBar**: novo sinal
  `ProxyManager::progressChanged(pending, running)` → mensagem
  "Gerando proxy: N restante(s)…" com a barrinha de atividade — a
  transcodificação de um 4K (minutos) era a maior etapa da importação sem
  nenhum feedback. A barra agora cobre proxy + thumbs/picos de uma vez
  (`MainWindow::refreshBackgroundBusy`).
- **Barra de importação com contagem**: a barra do Central de Mídias mostra
  "Importando X/N" durante o probe (antes era uma barrinha muda).
- **Cache em disco dos picos de áudio** (`~/.cache/pierrot/peaks/*.peaks`):
  binário min+máx por bucket com hash por fonte+mtime+size+stream e poda
  em 512 arquivos — antes, reabrir um projeto com o LRU de RAM estourado
  re-decodificava o **stream de áudio inteiro** (um WAV de 200 MB era lido
  por completo) só para redesenhar a waveform.

### Tema Japan 95

- **Novo tema claro com vermelho** (Ajustes ▸ Interface ▸ Tema ▸ Japan 95):
  papel off-white, tinta preta e vermelho hinomaru (#C8102E) para tudo que é
  ativo — seleção, playhead, foco de input, botão primário, tab ativa,
  ferramenta marcada, curvas do editor de keyframes. Clipes em papel-manilha
  sobre faixas brancas com borda de seleção vermelha; monitor continua escuro
  (vídeo pede fundo neutro). Referência: gráfica japonesa dos anos 90.
- **Tipografia japonesa no tema Japan 95**: app inteiro usa a pilha de
  gothics japoneses (Noto Sans CJK JP → IPAGothic → TakaoGothic → Hiragino →
  Yu Gothic → Meiryo; sem nenhuma instalada, cai no sans padrão). Menu,
  abas, títulos de dock e de grupo em negrito.

### Tema por paleta (.pierrot-theme)

- **Tema completo de ponta a ponta** (Ajustes ▸ Interface ▸ Tema por paleta):
  um arquivo `.pierrot-theme` define as **cores semânticas** de `ThemeColors`
  (`chave = #RRGGBB`, ~96 linhas). Como **toda** a UI lê dessa paleta —
  inclusive o que é **desenhado por código** (timeline, playhead "agulha",
  monitor, gráficos, docks, botões) — este formato cobre o app inteiro.
  Chaves ausentes herdam do tema embutido escolhido em "Tema:". Botões
  **Importar…**, **Exportar tema atual…**, **Remover** e **Abrir pasta**.
  Requer reiniciar o app.
- **Implementação**: `serializeThemeColors()`/`applyThemeColorText()` e o
  override em `paletteFor()` (`Theme.cpp`) — o arquivo é lido uma vez e
  mesclado sobre a paleta embutida; `flatControlStyleSheet`,
  `globalStyleSheet`, `dialogStyleSheet`, o `QPalette` e os `paintEvent`
  seguem essa paleta.
- **Cabeçalho das faixas passou a seguir o tema**: fundo (`trackLabelBg`),
  texto (`trackLabelText`), separadores (`trackBorder`), chips M/S/R, glifos,
  cadeado, olho/falante, meter e alça de resize deixaram de ser cores fixas
  estilo Premiere e agora leem `themeColors()` — vale também para os temas
  embutidos (antes o cabeçalho ficava sempre escuro).

### Idioma japonês

- **Suporte completo a 日本語** (Ajustes ▸ Interface ▸ Idioma ▸ 日本語): menus,
  diálogos, chips, atalhos e mensagens traduzidos (1174 entradas; `%1`…
  preservados). Requer reiniciar o app. O japonês também troca a fonte da
  interface pela pilha de gothics japoneses, em qualquer tema.
- **Tradutor embutido em C++** (`src/ui/core/JaTranslator`): tabela `QHash` estática
  em `QStringLiteral`, instalada no `main` só quando o idioma salvo é `ja`.
  Não usa `lupdate`/`lrelease`/`.qm` — o build segue sem depender de qttools.
  Texto sem tradução cai no original em pt-BR; funciona também em `tr(variável)`
  (tabelas de atalhos, presets etc.), porque a busca é em tempo de execução.
- **Fonte das traduções versionada** em `tools/i18n/`: `strings.txt` (lista
  extraída do código) e `ja.part1.txt` (formato `origem|||日本語`).
  `python3 tools/i18n/gen_ja.py` regenera o bloco entre os marcadores
  `BEGIN-GENERATED`/`END-GENERATED` do `.cpp`.
- Item **"Inglês (v0.7.5)"** já reservado no seletor (por ora cai no pt-BR).

### Presets de animação

- **48 presets em 6 grupos** (antes 19 em 5): entradas ganham **Bounce de
  Cima** (queda com quique + squash no impacto), **Girar Entrando**, **Cortina
  Vertical**, **Slide Baixo** e **Fade Cinemático**; saídas completam o
  conjunto (**Sair p/ Esquerda**, **Descendo**, **Encolhendo**, **Girando**,
  **Saída em Fade**); novo grupo **Câmera (Ken Burns)** — Push In, Pull Out,
  Pan Direita/Esquerda, Subida Suave e Dr. Holandês (movimento lento na
  duração inteira); idle ganha **Pêndulo**, **Órbita**, **Pulso (latida)**,
  **Deriva Lenta** e **Tremida Leve**; efeitos ganham **Giro 180**,
  **Impacto**, **Flip Horizontal**, **Zoom por Cortes** (Degrau estilo
  vlog/TikTok) e **Stroboscópio**; elásticos ganham **Salto Elástico**
  (antecipação + voo + aterrissagem), **Recoil** (recuo de arma/câmera) e
  **Estalo** (snap elástico).
- **Preset clicado não aplicava quando tinha acento**: `applyPreset`
  comparava `QString == QLatin1String` (bytes UTF-8 lidos como Latin-1) —
  "Pop Elástico", "Flutuação", "Stroboscópio"... nunca casavam e o clique era
  silenciosamente ignorado. Agora `QString::fromUtf8` nos dois lados.
- **Presets de laço perdiam a interpolação do 1º ciclo**: `upsertKeyframe`
  no mesmo instante só troca o valor e preserva a interp do primeiro — o
  seed Linear de t=0 engolia a interp real. **Wiggle** começava retinho,
  **Flicker** fazia fade em vez de corte seco, **Respiração** perdia o
  quique. `setKf` agora substitui a key inteira (seed → key de laço).
- **"Giro 360" saía reto**: a interp Suave estava na última key (inerte —
  a interp do segmento mora na1ª); corrigido.

### Program Monitor

- **Faixa de scrub arrastável** sob o vídeo (novo widget filho): playhead
  arrastável para navegar na sequência direto no monitor, região de loop
  sombreada e **picotes dos marcadores nas suas cores** (mesma paleta do
  marcador da timeline).
- **Timecode com duração**: `00:00:05:12 / 00:01:23:00` (posição / tamanho
  da sequência) — antes só a posição, sem referência do total.
- **Chip de qualidade** (`720p`, `4K`…) no canto superior direito do vídeo:
  lembra quando a imagem não está na resolução cheia.
- **Preferências persistentes**: zoom, qualidade de preview e margens de
  segurança são gravadas no `QSettings` e reabertas no próximo start.
- **Tela vazia caprichada**: ícone de play grande + dica de como começar
  (antes, só "Sem clipe de vídeo aqui" em cinza).
- **Sombra suave** atrás do quadro no letterbox (3 anéis translúcidos,
  custo ~zero) — separa o "programa" do fundo do console.

- **Margens de segurança não somiam mais em projetos com 2+ camadas**: a
  grade era desenhada no fim do `renderFrame`, mas os caminhos do composto
  (cache hit e composição multi-faixa) retornam antes — ela só aparecia no
  caminho de 1 clipe. Agora é um overlay do `paintEvent`, como os badges de
  playback.

### Marcadores

- **Nome automático**: todo marcador novo ganha "Marcador N" (menor N livre)
  — antes o nome vazio era só uma bandeirinha sem legenda.
- **Balão colorido com o nome**, desenhado **dentro da régua** (clipado): o
  texto ia colado na borda e a linha quase encostava na faixa — dava a
  impressão de a cor do marcador vazar para a pista.
- **4 cores escolhíveis** (vermelho, azul, amarelo default, roxo):
  ao criar (submenu "Adicionar marcador" na régua, com amostra de cor) ou a
  qualquer momento (clique-direito **sobre o marcador**: renomear…, cor,
  excluir). A cor já era serializada no `.Blanc` — paleta nova não quebra
  projetos antigos.

### Sincronização AV na edição (ripple)

- **Ripple delete sincronizado** (`TimelineCommands`): o fechamento do vão
  era **por faixa** — só puxava as clipes seguintes nas faixas onde algo foi
  removido. Excluir um clipe **sem áudio** deixava a faixa de áudio sem
  remoção nenhuma e os pares de áudio dos clipes seguintes ficavam para trás
  (o vídeo era puxado, o som dessincronizava). Os intervalos excluídos agora
  são a **união global** (vídeo+áudio) e o deslocamento vale para **todas** as
  faixas (sync lock estilo Premiere). Afeta `Excluir` (Delete com ripple) e
  `Cortar e Excluir` (Ctrl+K com ripple).
- **Ripple Edit (ferramenta B) com sync**: `rippleTrimLeft/Right` também
  mexia só na faixa do clipe. Agora ajustam o **par vinculado** (grupo
  vídeo+áudio, mesmas operações em `pos/in/dur`) e deslocam os subsequentes
  em **todas** as faixas. O snapshot do arraste ao vivo (`m_rippleOrig`) foi
  alargado para as todas as faixas, mantendo o rollback por mousemove.

### Performance de reprodução (freeze no play)

- **Causa raiz identificada**: a primeira criação do `QAudioSink` inicializava
  o backend de áudio do Qt (~1 s) dentro do `startAudio`, travando a UI por
  ~1,2 s no 1º play (evidência: `qt.multimedia.ffmpeg` + primeiro tick com
  `skip=37`).
- **`prewarmAudioSink()`** — cria o sink no startup (`QTimer::singleShot(0)`)
  e revalida no warm do playhead; o play só reusa, sem recriar.
- **Aquecimento do playhead parado** (`scheduleIdleWarm`/`warmPlayhead`,
  debounce 180 ms): ao parar a agulha (ou abrir o projeto) abre+posiciona o
  decoder do clipe sob ela (evita o `open()` frio de 500–800 ms) e antecipa a
  conform de áudio do trecho (evita o "começa mudo").
- **Instrumentação** com `PIERROT_PLAY_DEBUG=1`: `[play] 1º quadro Nms após o
  play` e `[play] startAudio: updateSources=Xms sink=Yms`.

### Estado do transporte do preview

- **`m_playing` começava `true`** (`PlaybackEngine.h`): o timer estava parado
  mas o motor acreditava estar tocando, então o 1º Espaço caía no ramo de
  parar (sincronizava o estado sem dar play — o 2º é que reproduzia), o J/L
  primeiro dobrava a taxa sem tocar nada, os passos ◀▶ disparavam um "pausar"
  fantasma e o monitor externo abria mostrando estado de play. Agora começa
  `false`; todos os caminhos de partida (`togglePlay`/`shuttle`/`playFrom`)
  setam `true` explicitamente.
- **`setProject` para o transporte em qualquer troca** (antes só com
  `p == nullptr`, que nunca acontecia): engasga útil se o projeto for
  recarregado com o play rodando.
- **Abrir/criar projeto não mexia no preview**: `PreviewWidget::setProject`
  só era chamado uma vez (construção da janela, `MainWindow.cpp:221`), então
  `Arquivo → Novo/Abrir` mantinha play, agulha e caches do projeto anterior —
  agulha parada além da duração nova resultava em "Sem clipe" e cache velho.
  `newProject()` e `openProjectFile()` agora chamam
  `m_preview->setProject(&m_project)` + `m_timeline->setPlayhead(0.0)`.
- **Rótulo "Program: <nome>"** atualizado também no `refreshView()` (antes só
  no `setProject`, que roda uma vez): `createProject()` define
  `m_project.name` depois dele e o monitor ficava "Sem projeto".

### Fundação dos motores — branch `feature/vegas-tracks-visual` (2026-11-27 → 2026-12-07)

> A branch nasceu pra "mudança de interface" e virou a **release de fundação**
> do 0.8: dois motores versionados, performance medida e catálogo corrigido.

### Export — escala animada: falha no render final (2026-12-07, issue externa)

- **Sintoma**: `Exportação falhou (código 234)` com `Frame size or format
  changed without filter graph reinitialization` no `unpremultiply` — nada
  gravado no arquivo.
- **Causa dupla**: (1) `scale` **animado** devolve quadros de tamanhos
  diferentes no meio do graph (com rotação o `rotate` amarra, sem rotação
  nada amarrava); (2) keyframe de escala **0** — o `w=0` do ffmpeg significa
  "manter a largura do input" (não zero) → primeiro quadro no tamanho cheio,
  seguintes escalados.
- **Fix** (`ProjectExporter.cpp`, solução fechada em 2026-12-08 com testes
  reais no ffmpeg — espelho da cadeia gerada, T11/T12 ✅):
  1. `scale w=0` vira fator mínimo `if(lt(x,0.001),0.001,x)` (`lt`/`if`
     existem no eval; `min`/`max` não é garantido) e, no estático, 0 →
     epsilon em build time;
  2. o **`unpremultiply` anda para CIMA** (logo após o enquadramento —
     entrada FIXA, aceito) e o `scale` animado vira o **último**
     redimensionamento da cadeia;
  3. logo depois a cadeia é **interrompida**: o conteúdo é composto
     CENTRADO sobre um **canvas lavfi FIXO** (bound = máx do keyframe)
     via `overlay` — único filtro que aceita tamanho variável.
  Iterações descartadas com prova: `pad` depois do scale **rejeita**
     entrada variável (T1 — era o fix anterior, morto aqui); `zoompan`
     estica em z<1 e **zera o PTS** (T7/T9/T10); `iw/ih` não existe no
     contexto do `overlay` (só `main_w/overlay_w`).
  Repro do issue salvo em `~/Pierrot-medicoes/issue-gumduck-render-20261207.log`.

### Export — 3 sintomas de export × preview (2026-12-08)

> Investigação com medições no ffmpeg 8.1.4 (reprodução + isolamento +
> hipóteses rankeadas) — `Arquivos/Relatorios/Relatorio-Export-Sintomas.md`.

- **S1 — piscada preta a cada corte** ✅ (commit `ad81fbc`): `num()` de 3
  casas arredondava **pra cima** na fronteira do corte → o enable do clipe
  de entrada abria depois do frame do corte e o de saída estava em EOF →
  `eof_action=pass` sobre o fundo preto. **1 frame preto em ~1/3 dos
  cortes** em 24/30/60 fps (25 fps nunca). Fix: janelas arredondadas
  **pra fora** (`numFloor3`/`numCeil3`) em todos os pontos de composição
  (5 sites de clipe + 2 de banda Mesa). T17: antes `[255,255,0,…]`, depois
  `[255,255,76,…]`. Teste: `videoCutWindowRoundsOutward`.
- **S4 — animação "resetada"1 frame** ✅ (commit `2bf2e80`): regressão do
  A5 exposta pela MESMA raiz do S1 (`num()` de 3 casas) — o `lt(t,T0)` do
  ramo "antes do 1º key" com T0 arredondado **pra cima** fazia o primeiro
  FRAME da animação cair na base → clip resetado1 frame (padrão n≡2 mod 3
  em 30 fps). Fix: **piso no `lt`, teto no `lte`**. Teste de **classe**
  `keyframeBoundaryRoundsOutwardClass` (key em n≡0,1,2 mod 3 — a rede que
  vermelha se alguém voltar a arredondar pra dentro).
- **S2 — animações "tremidas"** ⏳ diagnóstico fechado: `overlay` arredonda
  x/y pra baixo **ao par** (medido: 11,2→10; `x='10+t*10'` → degrau de 2 px
  a cada 6 frames, p/ baixo) + `scale` com piso + centragem do canvas ao
  par, contra o preview em **double** no QPainter. Amostragem temporal
  **refutada** (ambos amostram em `n/fps`); rotação descartada (canvas
  fixo). Fix por vir (experimentos T18).
- **S3 — tick no áudio / granulado** ⏳ diagnóstico fechado: o preview tem
  de-click (crossfade de 64 amostras, `AudioMixer.h:502-561`) e o export
  **não**; `adelay` em ms (±24 amostras @48 kHz). Granulado = somatório
  **sem teto** após o A2 num master **sem limiter** (o preview satura em
  int16 via `qBound`). Fix por vir — a parte do teto é decisão de som.

### Áudio — paridade preview × export (branch `refactor/audio-sistema`, 2026-12-08)

> Estudo prévio em `Arquivos/Relatorios/Relatorio-Audio-Paridade.md` (commit
> `fc870e7`): 18 divergências entre os dois pipelines de áudio, hipóteses
> H1–H6 rankeadas com medição no ffmpeg da máquina. A branch nasceu com o
> estudo dentro — código só depois do relatório (regra 5).

- **A1 — `volume` com envelope ganha `:eval=frame`** (H1 — causa nº1 do
  "estava baixo na edição e saiu alto na exportação"): o filtro `volume` do
  ffmpeg avalia a expressão **uma vez** (`eval` default `once`) e travava no
  valor do **último keyframe**, enquanto o preview avalia por tick. Ganho
  constante (sem keyframes) segue sem `:eval=frame` — não há o que avaliar por
  quadro. Teste: `tst_exporter.cpp::audioEnvelopeEvaluatesPerFrame` (com
  envelope emite; sem envelope não emite).
- **A2 — `normalize=0` em TODOS os `amix` de somatório** (H2... H3): o
  default do ffmpeg divide o somatório por N — o preview soma **puro**
  (`AudioMixer:585-588`/`:626-632`) — e N é diferente por faixa (voz 1,
  música 3, efeitos 5) = cada faixa com um divisor diferente. Medido no
  ffmpeg antes de mexer (T14): 2 inputs → **−24,1 dB** no default vs
  **−18,1 dB** com `normalize=0` (delta exato do ÷2); 3 inputs somam como
  soma pura. O dry/wet do reverb já tinha `normalize=0`; agora o somatório
  **por faixa** e o **final** também. Teste:
  `tst_exporter.cpp::audioMixSumsWithoutNormalization` (todo `amix=` do
  grafo precisa declarar `normalize=0`).
- **A4 — dedupe de duplicatas no export** (H4) ✅ — commit `259b8b5`: o
  preview descarta por GEOMETRIA (mesmo arquivo+stream com janelas que se
  interceptam, vence o menor id — `AudioMixer.h:162-182`); o export somava
  tudo → até +6 dB e eco. Agora a coleta `aclips` espelha a regra: cópia
  totalmente coberta sai **sem input e sem cadeia**; parcialmente coberta
  ganha **gate por quadro** (`volume='if(between(t,…),1,0)':eval=frame`
  logo após o `adelay`). T15 no ffmpeg:1 peça −6,0 dB exato, 2 peças −3,0
  dB exato. Teste: `audioDuplicateGeometryDeduped`.
- **A5 — base do envelope antes do 1º key + centro do pan** (H6, #22/#6)
  ✅ — commit `a3c4355`: `kfExpr` segurava o valor do 1º key desde o início
  (o preview devolve a **base** — `kfValue: t < first → base`); como é
  compartilhado, o fix vale pra vídeo (escala/rotação/tx/ty), áudio e
  máscaras. Pan com envelope ganhou o caso de **centro = unity** (era
  −3 dB; preview: `|p| ≤ 1e-3 → 1.0`) e o ramo estático passou ao limiar
  1e-3. T16: −27,0 dB (esperado −27,1; controle com a expressão antiga =
  silêncio) e centro −21,1 = baseline exato. Teste:
  `audioEnvelopeBaseAndPanCenter`.
- Pendências da fase A: **A3** ordem `loudnorm` × ganho (decisão de som,
  **pendente do usuário**),
  **B** teste de grafo de áudio rodando o ffmpeg real.
- **Fase D (novo, 2026-12-08) — ferramentas profissionais de áudio**
  (pedido do usuário): analisador de espectro ao fundo do EQ, nós numerados
  + rótulos de faixa (SUB..AGUDOS), tipos LPF/HPF/notch (DSP+export+UI),
  polish de estúdio (A/B, listen, presets) e EQ paramétrico por clipe.
  Base já existe (`EqCurveView`/`ParametricEqPage`/`ParametricEqDsp`);
  detalhamento no `Relatorio-Audio-Paridade.md` §5.

**Motores (versões registradas no `Sobre`):**

- **Laartman 0.4 → 0.5** — VAAPI **em runtime** (`setHardwareDecodeEnabled`:
  liga/desliga sem restart; reativar limpa o auto-cura `s_hwBroken`) e
  **peaks de áudio por bucket** (`frameBuckets`: o min/máx do frame inteiro
  caía num bucket só → waveform "penteira" com buracos; agora contínua).
  Comparativo completo em `src/laartman/README.md`.
- **Colombina 0.1 → 0.2** — transições (`Transition.h`/`TransitionBlur.h`,
  avaliador único card/preview/export), pipeline de proxy/GPU
  (`HwEncode.h`/`ProxyArgs.h`), **warm handoff no corte** (`SourcePool` slot
  quente por papel), exporter +230 linhas, **índices `QHash`** de mídia/mesa
  (era O(n) por id). ⚠️ O commit `c1b8a0b` carrega a maior parte disso com
  mensagem que descreve só parte do conteúdo — este parágrafo é o registro
  completo.

**Preview e playback:**

- **Sistema magnético V1** — N bobinas de decode de camada
  (`PIERROT_LAYER_COILS` 1–10, padrão 2; =1 = baseline H3), despacho para
  bobinas livres, teto de decodes por tick = N. **Métricas por bobina** no
  JSON (`coils.dispatches/deliveries/latencyMs` + `cmask` na série) — régua
  do A/B. Validado em campo: camadas 5+ deixaram de ser starvadas.
- **Fix A/B/C de camada** — folga por tipo de mídia (vídeo 1 quadro / imagem
  3, paridade com o export); re-mira de pedido já enfileirado; **folga por
  índice de quadro** (o teste temporal era borderline por ponto flutuante no
  quanta de 30 fps → camada a 15 fps; medido: gaps **67→33 ms**).
- **Warm/prefetch de corte** — slot quente de handoff no corte, prefetch
  mirando a virada real de topo, warmup 2 s antes do corte, memo do
  `applyCrop` durante o play.
- **Fix 6 medido** — cache de mix: `mixNs` médio **0,085 ms/tick** (era
  esperado 0,5–2 ms).
- **Proxy: limiar 2560 → 1920** — com 2560, bibliotecas só 1080p nunca
  geravam proxy (`sourceUsed: original` medido em toda sessão); agora 1920.
  Decode de camada caiu de p50 9 ms para **0,23 ms** com proxy ativo.
  **Indicador na statusBar**: nome do arquivo, contagem honesta e aviso de
  conclusão/falha.
- **Fatia de viewport na timeline** — o retângulo de clipe longo (`dur×pps`,
  até **144.928 px** medidos no registrador `0x23620`) era renderizado inteiro
  por repaint (pixmap 23 MB + path de 290k vértices) → **SIGABRT no
  `QRasterPaintEngine::fill` durante zoom** e zoom/edição lentos; agora só a
  fatia visível vira pixmap/loop/path, com coordenada lógica cheia e chave de
  cache estável (sem regressão de rolagem).

**Medição e harness:**

- `PIERROT_PERF_VERBOSE=1` — série por quadro (`lower`, `cmask`, `stall`);
- harness `--scrub` — cenário determinístico de movimentação de timeline;
- 5 sessões de JSON de evidência (`~/Pierrot-medicoes/`) com A/B original↔proxy.

**Documentação** — `Playback-Plano` aposentado como referência histórica;
`KERNEL.md` atualizado p/ v0.8 (23.638 LOC); ROADMAP corrigido (15 afirmações
obsoletas: limiar de proxy, teto de bobinas, indexação, CHANGELOG…);
relatórios datados para `archive/`; versões Laartman/Colombina registradas.

## 0.7.1 (2026-10-17)

Release de animação + correções de curvas. Naipe continua **alpha**.

### Animação

- **Dock "Animação"** com presets de keyframes e **miniaturas animadas
  estilo Vegas Pro**: fileiras de 3 colunas sem espremer; a miniatura só
  reproduz com o mouse em cima (repouso = quadro estático representativo).
- Novo grupo **Elásticos**: **Slam Elástico** (queda + squash antifase),
  **Estica e Some** (anticipation + fuga elástica) e **Mola (laço)**
  (bob + twist antifase em loop).

### Curvas (editor de keyframes)

- **KfSmooth (Auto Bezier) corrigido**: controles em `span/3` (a fórmula
  antiga deixava a tangente 3× íngreme — S exagerado que passava dos
  keyframes); par isolado de 2 keys ganha S suave (ease). Desenho do editor,
  animação e exportação usam a mesma fórmula.
- **Varinha só em keys Suave** — Linear/Degrau ficam retos (antes, alças
  "fantasma" convertiam a reta em S ao serem tocadas).

### Correções

- **Texto da aba selecionada** era branco fixo (`#FFFFFF`) — invisível no
  tema Light (aba cinza-clara) e no Japan 95 (aba papel). Agora usa cor do
  tema (`tabSelectedText`).
- **Loop de GIF/WebP animado** na timeline: duração real na inserção;
  exportação com `-ignore_loop 0` respeitando o loop do arquivo.
- Correções do relatório de bugs (B-01…B-17) e versionamento `.Blanc`
  com migração (`kSchemaVersion`).

## 0.7 (2026-10-02)

Release de fluxo Premiere + efeitos + UI. Naipe continua **alpha**.

### Fluxo de edição (Premiere)

- **Source Monitor** (dock): duplo-clique na Central de Mídias abre a mídia;
  In/Out com `I`/`O`; **Insert** (`,`) e **Overwrite** (`.`) no playhead.
- Menu da pool: **Abrir no Source** / **Inserir no playhead**.
- **Multicâmera**: selecione ≥2 clipes de vídeo → **Criar multicam**;
  teclas `1..N` cortam o ângulo no playhead; preview/Mesa/export usam o
  ângulo ativo (`kfAngle`).

### Velocidade (Time Remapping)

- Dock **Editor de Velocidade**: curva velocidade×tempo bezier.
- **Varinha (Curva/B)**: clique na linha cria keyframe; arraste as alças
  entorta a velocidade; **F9** Easy Ease.
- Banda de velocidade desenhada no clipe da timeline (Rápido/Baixo + %).

### Efeitos

- Host **frei0r** (padrão Kdenlive/Shotcut/MLT): painel Efeitos, aba Express,
  export via `frei0r=` no `filter_complex`.
- Host **OFX** já existia (Natron/openfx-misc/purzOS).
- Relatórios: bibliotecas de efeitos e inventário de nativos em
  `Arquivos/Relatorios/`.

### Cor (Lumetri)

- **Color grade** por clipe: exposure, H/S/W/B, sat/vibrance, temperature/tint,
  Lift/Gamma/Gain, curvas RGB, vinheta, LUT `.cube`, sharpen, blend.
- UI com abas Básico / Rodas / Curvas / Vinheta-LUT.
- Export espelha o preview (`eq`, `colorbalance`, `curves`, `vignette`,
  `unsharp`, `lut3d`).

### UI (painéis / Premiere)

- **Workspaces** nomeados + presets Edição / Áudio / Composição / Efeitos.
- **Menu Exibir agrupado** por região (esquerda/direita/embaixo).
- Densidade (paddings mais justos) e **escuro em 3 níveis**.
- **Mini-waveform** no Program Monitor.
- Mesa documentada no FEATURES.

### Outros

- Easy Ease (**varinha**) no Editor de Curvas (`F9`) e no Editor de Velocidade.
- Serialização de multicam, frei0r e campos Lumetri no `.Blanc` e presets.
- Testes: round-trip de multicam/frei0r/grade em `tst_serialization`.

### Conhecido / pendente

- Áudio com envelope de velocidade (ainda usa `speed` base).
- Three-point completo e Expanded Edit.
- Essential Sound / ducking.
- Nesting de sequence (Mesa ≠ nested sequence).
- HSL Secondary, RGB parade, keyframes de grade.
- `tst_concurrency` pode falhar se o ambiente não decodificar a mídia sintética.

---

## 0.6

Versão anterior (alpha): timeline Vegas-style, LGG + scopes, LAINKA, OFX host,
CI, save assíncrono, proxy, etc. Ver `ROADMAP.md` e commits anteriores.
