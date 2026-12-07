# Playback — estudo de referência (schneidi v0.27.0) e plano do motor próprio

**Data:** 2026-12-03 · **Status:** encerrado como plano vivo (2026-12-07)

> **Como terminou:** executado em parte por **método próprio** (medir → fix →
> validar), não pela sequência de fases. A Fase F (sistema magnético) e os
> fixes de paridade/cadência saíram daqui; as fases B–E (render cache,
> transporte, memória) **não foram seguidas** — os problemas que elas
> resolveriam foram atacados direto na medição (proxies, fatia de viewport,
> warm por corte). Este documento fica como **referência histórica**: as
> Regras da §5 continuam em vigor e a Fase F guarda as métricas de base.

Estudo do motor de reprodução do [schneidi](https://github.com/OnkelTheorie/schneidi)
(v0.27.0, 2026-12-01) como **referência de design**, e proposta do motor próprio
do Pierrot. O schneidi é **AGPL-3.0-only** e o Pierrot é **GPL-3.0**: este
documento descreve *conceitos e decisões de arquitetura* nas nossas palavras —
**nenhum código do schneidi foi ou será copiado**. Ideas não têm dono; código
tem licença.

> Referência de contexto: `../Relatorios/Relatorio-Performance-Playback.md`
> (10 fixes, 7 feitos) e `ROADMAP.md` §Performance de playback.

---

## 1. Números

### O que foi estudado (schneidi v0.27.0)

| Peça | Arquivo | Tamanho | Papel |
|---|---|---|---|
| Frame pump | `engine/picture/Pump.{h,cpp}` | ~31 KB | Renderiza à frente, mostra pelo relógio do som |
| Renderer | `engine/picture/Renderer.{h,cpp}` | ~216 KB | Avalia a timeline para 1 frame, thread-safe |
| Decoder de vídeo | `engine/video/Reader.{h,cpp}` | ~90 KB | Thread própria de decode, ahead/behind, hiberna |
| Relógio + transporte | `engine/audio/Player.{h,cpp}` | ~66 KB | Mixa à frente em ring buffer; **o relógio é o som** |
| Engine (fachada UI) | `engine/Engine.{h,cpp}` | ~73 KB | Único ponto de contato da UI com o motor |
| Render cache | `engine/RenderCache.{h,cpp}` | ~26 KB | Pré-renderiza clipes caros em ProRes (estilo DaVinci) |
| Medidor de playback | `core/PlaybackMeter.h` | ~3 KB | Detecta máquina lenta → oferece proxy |
| Memória ociosa | `engine/MemoryRelease.{h,cpp}` | ~4 KB | Devolve heap ao SO quando nada renderiza |

O schneidi é jovem (1º commit set/2026) mas declara **playback "stable" desde a
0.15**, com `BENCHMARKS.md` (toda corrida registrada, inclusive regressões), ~250
testes em CI rodando **com e sem caminho GPU**, e medições públicas (59/60 fps
de 1080p60 em proxies num Raspberry Pi Zero 2 W de 512 MB). A maturidade vem da
medição, não da idade.

### Nossas peças hoje (Pierrot)

| Peça | Arquivo | Papel |
|---|---|---|
| Transporte/relogio | `ui/monitor/PlaybackEngine.{h,cpp}` | QTimer 8 ms no thread da UI → `tick()`; relógio wall + drift do sink |
| Pipeline de frame | `ui/monitor/PreviewFrames.cpp` | `updateFrame` → caches → `requestFrame` → `FrameWorker` (1 worker) |
| Decode off-thread | `ui/monitor/FrameWorker.{h,cpp}` | `decodeOne` via `QMetaObject::invokeMethod` |
| Prefetch L4 | `colombina/ffmpeg/FramePipeline.{h,cpp}` | lookahead em background |
| Pool de decoders | `colombina/ffmpeg/SourcePool.{h,cpp}` | decoders quentes por caminho |
| Cache de frame | `colombina/ffmpeg/FrameCache.{h,cpp}` | LRU por decoder |
| Proxy | `colombina/ffmpeg/ProxyManager.{h,cpp}` | gera/lê proxy |
| Efeitos | `ui/monitor/PreviewEffects.cpp` | crop+efeitos básicos já no worker (snapshot `FrameFx`); LAINKA/MotiOn/OFX ainda na UI |
| Composição | `ui/monitor/PreviewRender.cpp` | `paintEvent`, alocando buffer por paint (Fix 3 pendente) |
| Áudio | `ui/audio/AudioMixer.*` | mutex segurando o chunk inteiro (Fix 5 pendente) |

---

## 2. Como funciona o motor do schneidi (entendimento, nas nossas palavras)

### 2.1 O relógio é o som — e a imagem o segue

O `Audio::Player` mistura a timeline **à frente** num ring buffer; o callback do
dispositivo (tempo real: sem lock, sem alocação) só copia e faz fade. A posição
do relógio = amostras que o dispositivo **realmente** consumiu menos o buffer —
ou seja, o relógio mente para menos nunca: se o som parou, a imagem para junto.

Mudanças de estado (play/pause/jump/velocidade) são **gerações**: o callback
feda o som antigo em 5 ms, descarta o resto e traz o novo. O play começa **mudo**
até a imagem estar pronta (`release()`) ou 0,3 s — a imagem nunca começa antes
do som, e o som nunca espera a imagem mais que um teto.

### 2.2 O pump: renderizar à frente, mostrar no relógio

O `Picture::Pump` é o coração. Três coisas acontecem em paralelo:

- **N workers** (`idealThreadCount/3`, entre 2 e 4) ficam pedindo "qual é o
  próximo frame a renderizar?" e renderizam **à frente do que será mostrado**,
  na direção do playback (inclusive para trás, no shuttle reverso).
- **1 thread de show** pega o frame na ordem e o entrega quando o relógio do
  som chega nele. Frame atrasado = mostra na hora; frame cujo tempo passou
  enquanto um mais novo já está pronto = **descarta** (skip, não stutter).
- **Catch-up jump**: se a imagem está >100 ms atrás do som e renderizar não
  recupera sozinho, o pump **pula** para onde o relógio estará quando o custo da
  pulada terminar. O custo (medido a cada pulada, mediana das últimas 5, teto
  5 s) determina o alvo — uma imagem que espera um pouco pelo relógio vence uma
  que chega atrasada. Em máquina rápida o custo é ~0 e não pula nunca.

**Invalidação por duas gerações** (o detalhe sutil que evita bugs fantasma):

- `generation` +1 quando o **conteúdo** muda (modelo, bypass, tamanho): renders
  da geração antiga são descartados no fim;
- `serial` +1 a cada seek/troca de velocidade: um frame **entregue** antes da
  mudança nunca aparece depois dela (a entrega revalida o serial sob o lock).

**Scrub** (parado): primeiro um frame *próximo* (`nearest` — o decoder entrega o
último que ele já tem no caminho), depois sempre o **exato** — um stand-in nunca
fica parado na tela. Renders em voo de posições antigas são **cancelados** via
`std::atomic<bool>` por posição (o seek mais novo vence).

**Frames recentes**: o que foi mostrado fica num LRU com **budget em bytes**
(1/16 da RAM da máquina, entre 16 e 192 MB — derivado de `SystemMemory`,
incluindo limite de cgroup). Voltar a agulha, J-K-L em volta do playhead e
repassar um trecho leem daí em vez de renderizar. Descartado quando o conteúdo
muda.

**Idle**: quando não há frame a renderizar, o worker ocioso faz duas tarefas
agendadas — `prepare()` (abrir decoders de clipes que começam em breve) a cada
250 ms, e `trim()` (fechar decoders não usados) a cada 10 s.

### 2.3 O decoder (Reader)

Thread própria decodificando **6 frames à frente / 4 atrás** da última
requisição (workers pedem fora de ordem). Seek: volta ao keyframe anterior se
for para trás ou >64 frames à frente; mantém uma **janela de bytes** dos frames
percorridos no caminho (passos pequenos para trás respondem sem re-seek).
Decoders ociosos **hibernam** (4 s fora dos 4 mais recentes → fecha). Existe
pool de leitores **pré-abertos**: o startup abre os arquivos do primeiro frame
em thread auxiliar enquanto a janela é construída (`prepare()`, janela de 8 s).

### 2.4 O Renderer

Snapshot **imutável** da timeline (`shared_ptr`, trocado por `update()` barato);
`render(frame)` é thread-safe e roda em vários frames ao mesmo tempo. Avalia
frame a frame **de cima para baixo**, pulando camadas cobertas por uma opaca de
tamanho cheio (**oclusão: o clipe coberto não é nem decodificado**). Buffers
vêm de pool (RGBA, alpha reto). Caminho GPU compõe numa draw list; o que a
placa não desenha cai no código CPU — que **é a referência** (testes comparam os
dois).

### 2.5 Render cache (estilo DaVinci)

Clipe com efeitos caros é pré-renderizado **em background** para um arquivo
ProRes rápido de decodificar; o preview toca o arquivo em vez de original+
efeitos. Chave = hash de tudo que determina a imagem do clipe → qualquer
mudança invalida, **mover não**. LRU de 20 GB em disco. Render **pausa durante
o play** (e durante export). Faixas vermelhas/azuis acima da timeline mostram o
que falta. Export e stills sempre vão dos originais.

### 2.6 Medidor → proxy automático

`PlaybackMeter`: janela de 4 s com warmup de 1,5 s, fatiada por segundo; só
conta como "lenta" quando a maioria dos segundos (<70% do fps) foi lenta — uma
queda curta (transição cara, pulada) não é máquina lenta. Se a janela fecha
lenta, a janela principal **oferece gerar proxies**.

### 2.7 Memória

`MemoryRelease`: pools de frame + `malloc_trim` devolvidos ao SO **somente
quando nada renderiza** (não no play, não no export, não no render cache —
encheria de novo). Pressão de memória (<1/10 livre) fecha até decoders
mantidos quentes.

---

## 3. Gap vs. Pierrot

| Conceito | schneidi | Pierrot hoje | Status |
|---|---|---|---|
| Relógio = som, imagem segue | Player próprio, ring buffer | `audioClockSec()` + drift no `PlaybackEngine` | ✅ mesmo princípio |
| Render à frente com N workers | Pump, 2–4 workers + thread de show | 1 `FrameWorker` + `FramePipeline` (prefetch) | ⚠️ parcial |
| Entrega no relógio / skip de atrasado | thread de show dedica | `tick()` 8 ms na UI decide por frame | ⚠️ parcial |
| Cancelamento por posição (seek mais novo vence) | `atomic<bool>` por frame | coalescing de requests (L2, parcial) | ⚠️ parcial |
| Scrub nearest → exato | `Want::nearest` no Reader | não existe (tenta o exato sempre) | ❌ |
| Frames recentes com budget em bytes | LRU por RAM (16–192 MB) | LRU por contagem (120 entradas) | ⚠️ parcial |
| Oclusão de camadas (não decodificar coberto) | sim, no Renderer | não; `requestLowerLayers` limita a 1/tick | ❌ |
| Snapshot imutável da timeline p/ render | `shared_ptr` trocado | `FrameFx` snapshot só dos efeitos | ⚠️ parcial |
| Efeitos pesados fora da UI | tudo no worker | LAINKA/MotiOn/OFX ainda na UI (Fix 1) | ❌ **pendente** |
| Buffer de compositing reutilizado | pools | alocado por paint (Fix 3) | ❌ **pendente** |
| Double-buffer do mixer | ring buffer sem lock no callback | mutex no chunk inteiro (Fix 5) | ❌ **pendente** |
| Render cache de preview | ProRes em background, LRU 20 GB | não existe | ❌ |
| Medidor → oferece proxy | `PlaybackMeter` | não existe (temos `ProxyManager` só) | ❌ |
| Memória devolvida no idle | `IdleRelease` + `malloc_trim` | não existe | ❌ |
| Pool de leitores pré-abertos no startup | `Reader::prepare` (8 s) | `warmPlayhead` (debounce 180 ms por clipe) | ⚠️ parcial |
| Benchmark/medição contínua | `BENCHMARKS.md` em toda corrida | `PreviewProfiler` no tick; sem série histórica | ⚠️ parcial |

---

## 4. Plano — nossa própria versão

Ordem por alívio/esforço. **Nada aqui requer copiar código**: são decisões de
arquitetura reescritas para o nosso modelo (QPainter/QImage, `PlaybackEngine`
por tick, Laartman só-decode em L3, Colombina em L4).

### Fase A — capitalizar os pendentes (esforço baixo/médio, já mapeados)

Os 3 fixes restantes do Relatorio continuam sendo a base — sem eles, qualquer
arquitetura nova herda o gargalo:

1. **Fix 1 restante** — LAINKA/MotiOn/OFX/frei0r no worker com paridade
   preview↔export (snapshot `FrameFx` estendido; o caminho básico já existe).
2. ~~**Fix 3** — buffer de compositing pré-alocado~~ — **já estava feito**
   (`m_compositedCache` reaproveitado; verificado em 2026-12-03).
3. **Fix 5** — double-buffer no `AudioMixer` (staging + swap atômico; o lock
   sai do caminho do callback).
4. ~~**Fix 6** — cache de mix sources~~ — **CÓDIGO APLICADO** 2026-12-03
   (`mixSourcesCached`/`warmSourcesCached`); compilar/medir pendente.

### Fase B — medir antes de mudar (esforço baixo)

- **Série de benchmarks de playback** no estilo `BENCHMARKS.md`: cenário fixo
  (projeto 1080p60 pesado), métricas por corrida (fps efetivo, p95 do decode,
  frames descartados, bytes de memória), registradas em documento com data —
  para que otimizações futuras tenham contra-qual se piorar.
- **Medidor de playback** (conceito `PlaybackMeter`): janela com warmup,
  julgamento por maioria de segundos, sinal de "máquina lenta". Hoje o
  `PreviewProfiler` já coleta os dados — falta a janela e o veredito.
- **Oferta automática de proxy**: medidor lento → diálogo "gerar proxies?"
  (o `ProxyManager` já gera; falta a política).

### Fase C — render cache de preview (o maior alívio estrutural)

Novo módulo em `colombina/ffmpeg/` (ou `colombina/render/`):

- **O que**: clipe com efeitos caros (LAINKA/OFX/frei0r, speed) pré-renderizado
  em background num formato intra-frame rápido (ProRes-like via ffmpeg), e o
  preview lê o arquivo em vez de rodar o efeito por frame.
- **Chave**: hash de tudo que determina a imagem (efeitos + transform + mídia
  + tamanho do projeto) — mudar valores invalida, mover clipe não.
- **LRU em disco** com budget (começar modesto, ex. 5 GB) + faixas
  vermelhas/azuis na timeline (o `MonitorScrubBar` já desenha; acrescentar
  spans).
- **Pausa no play/export** (só pré-renderiza parado ou ocioso).
- **Paridade preview↔export é lei** (rei do KERNEL.md): o cache é renderizado
  pelo **mesmo** caminho do export, então ler o cache não muda a imagem.
- Isso também **resolve por consequência** o Fix 1 remanescente para o caso
  pesado: o efeito roda uma vez no cache, não 30×/s no play.

### Fase D — estrutura do transporte (esforço alto, só depois de A–C)

A diferença estrutural real: o schneidi tem **thread de show dedicada**; nós
decidimos no `tick()` de 8 ms na UI. O plano (quando A–C estiverem medidos):

- **Extrair o "mostrar" do tick**: o `PlaybackEngine::tick()` passa a ser só
  relógio + transporte; a entrega do frame vira uma fila ordenada consumida pelo
  relógio (thread do áudio ou curto timer dedicado), com skip de frame atrasado
  — a UI só recebe o que está na hora.
- **N workers de render** em vez de 1 `FrameWorker` (respeitando a regra de
  camadas do Laartman: workers na L4, `laartman` continua só-decode; usar o
  `SourcePool` existente).
- **Cancelamento por posição** com `atomic<bool>` por request (o coalescing
  atual substitui por tempo; o cancelamento por posição é mais forte — o seek
  mais novo cancela o antigo explicitamente).
- **Scrub nearest→exato**: estender `Laartman::Decoder::frameAt` com modo
  "último frame já decodificado serve" para o caminho de scrub (a janela
  `behind` do nosso decoder já guarda os vizinhos).
- **LRU de frames recentes por bytes** em vez de contagem de entradas.
- **Oclusão de camadas**: avaliar de cima para baixo e não pedir camadas
  cobertas por opaca de tamanho cheio (o snapshot `FrameFx` facilita: saber o
  bbox opaco antes de pedir).

### Fase E — higiene de memória (esforço baixo, fecha o ciclo)

- **`IdleRelease` próprio**: após N segundos sem render (não no play/export),
  devolver pools + `malloc_trim` (Linux). Pressão de memória → fechar decoders
  ociosos do `SourcePool`.
- **Pool de leitores pré-abertos** no startup, no espírito do `Reader::prepare`
  (o `warmPlayhead` já faz por clipe; generalizar para o primeiro frame do
  projeto enquanto a janela monta).

### Fase F — Sistema magnético V1: N bobinas de decode de camada (in-process)

**Sintoma que motiva** (medido 2026-12-05, projeto "teste de reprodução
05-12"): o clipe de baixo servido como camada inferior atualiza a ~7.5 fps
(re-decode a cada 133 ms) enquanto sem clipe acima anda a 30 fps — e com o
topo animado (LAINKA+kf) a latência do worker de camada sobe (lay p95=63 ms,
max=517 ms medido). O H3 deu **um** worker dedicado para **todas** as camadas
inferiores: com 3+ faixas empilhadas elas serializam nele.

**O que é**: generalizar de 1 worker de camada fixo para **N bobinas** (cada
bobina = `QThread` própria + `FrameWorker` próprio), com o `kickFrameWorker`
preenchendo **todas** as bobinas livres no mesmo tick. Topo mantém prioridade
absoluta na bobina principal.

- **Config**: `PIERROT_LAYER_COILS` (1–10, padrão **2**). `=1` reproduz o
  comportamento H3 puro → **A/B no mesmo binário** (baseline vs. magnético).
  Teto 10 desde 2026-12-05: projeto real usa 5–8 camadas de vídeo e com N=4
  as faixas após a 4ª eram starvadas (teto por tick em ordem fixa). Acima de
  10 o ganho é nulo (pool de decoders = 10 por padrão, `PIERROT_DECODER_POOL`)
  e as threads extras só disputam CPU com o topo.
- **Dispatch**: `kickFrameWorker` itera bobinas livres e despacha pedidos de
  camada (nunca do topo — regra do H3 mantida); teto de decodes novos por
  tick em `requestLowerLayers` passa de 2 para **N** (uma bobina absorve um).
- **Slot quente**: bobinas compartilham o papel `WarmLayer` (o `warmKey` é
  `(path, papel)`); no corte, a primeira bobina leva o warm, as demais caem no
  `acquire()` — aceitável no V1, documentado como limitação.
- **Estado**: `m_layerBusy`/`m_layerInflight`/`m_perfLayerStartNs` viram
  vetor por bobina; `handleFrameReady(fromLayer, coil)` zera só a bobina que
  entregou.
- **Métricas**: `lay` (latência por bobina) passa a refletir a bobina que
  entregou; série verbose permite comparar `lay`/`wrk`/`stall` entre
  `PIERROT_LAYER_COILS=1..10`. **Régua por bobina no JSON de resumo**
  (medição 2026-12-05): bloco `coils` com `configured`, `dispatches[]`,
  `deliveries[]` e `latencyMs[]` (n/p50/p95/max por bobina) — sem isto o
  A/B só tinha `lay`, que conta 1 valor por tique e subestima com N
  bobinas entregando juntas. Série verbose ganhou `cmask` (bits das
  bobinas que entregaram no tique → paralelismo real por tick).
  `dispatches − deliveries` = pedidos ainda em voo no fim da sessão.

**Limitação conhecida (V1)**: camadas do **mesmo arquivo** compartilham a
instância do `SourcePool` (chave = path) e serializam no `m_mutex` do próprio
`FFmpegDecoder` — o ganho de paralelismo aparece entre arquivos distintos.
V2 (se medido necessário): instância de decoder por bobina.

**Fix C — folga da camada por índice de quadro** (medido 2026-12-05,
perf-10b): a folga do cache da camada era testada no domínio temporal
(`fabs(t − srcT) < 1/fps`). Com o playhead em quanta de 30 fps o delta caía
exatamente na fronteira e o arredondamento de ponto flutuante dava "pouco
menos que 1/fps" em ~70% dos quadros → a camada passava por fresca em F+1 e
só re-decodificava em F+2. Cadência medida: **p50 = 67 ms (15 fps)** com
tiques a 18,7 ms; sessão inteira = **25,0 de 30 fps (83%)** no clipe de
baixo. Fix: comparar **índices de quadro de origem** (`llround(t·fps)`,
`|Δíndice| < tolFrames`) — imune a arredondamento, mesma semântica do
Fix A (vídeo 1 quadro / imagem 3), paridade intacta. Pós-fix esperado:
cadência 33 ms (30 fps), eficiência ≈ 100%.

**Medição obrigatória** (regra 4): projeto sintético com 3–4 faixas de vídeo
(arquivos distintos, gerados com `testsrc`), harness `--autoplay` com
`PIERROT_PERF_VERBOSE=1`, comparar `lay`, `wrk`, `stall` e cadência de
entrega da camada com `PIERROT_LAYER_COILS=1` (baseline) vs `2/4/10`.
Paridade preview↔export não muda: só a **entrega** acelera, a composição é a
mesma (lei do KERNEL.md).

**Riscos**: +N−1 threads de decode no processo; memória por bobina
(decoder adotado + `m_ready` pipeline); se o CPU não couber, bobinas extras
não ganham throughput (medir — se `lay` piorar com 4, o número certo é 2).

---

## 5. Regras

1. **Licença**: schneidi é AGPL-3.0; este documento é design. Nenhum código,
   comentário ou string de lá entra no Pierrot.
2. **Paridade preview ↔ export é lei** — vale para o render cache também.
3. **Laartman só-decode** (L3): o pump/workers/cancelamento vivem na L4
   (Colombina/UI), nunca invertendo a dependência.
4. **Medir antes e depois**: toda fase B–E atualiza a série de benchmarks; se
   piorar, fica registrado (disciplina do `BENCHMARKS.md`).
5. **Um fix por vez, com teste** — a mesma disciplina dos 10 fixes do
   Relatorio-Performance-Playback.
6. **Medições nunca no `/tmp`** — JSONs de sessão (`PIERROT_PERF_JSON`),
   A/B e diários de teste vão para **`~/Pierrot-medicoes/`** (fora do
   repo — os JSONs têm MBs; o repo recebe só os NÚMEROS extraídos, no
   CHANGELOG/relatórios). O `/tmp` é limpo pelo sistema: dois arquivos
   já se perderam assim (2026-12).
