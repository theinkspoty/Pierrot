# Relatório: Performance de Reprodução de Vídeo

**Data:** 2026-09-28 (atualizado 2026-10-17 · status consolidado 2026-12-07)  
**Status:** fixes **2/3/4/6/7/8/9/10 + M2 FEITOS**; **1** parcial (crop+efeitos
básicos no worker via `FrameFx`; falta LAINKA/MotiOn/OFX/frei0r) e **5**
pendente — ver ROADMAP §"Performance de playback".  
**Arquivos analisados:** PlaybackEngine.cpp/h, PreviewWidget.cpp/h, FFmpegDecoder.cpp, AudioMixer  
**Referência externa:** `../Arquitetura/Playback-Plano.md` (estudo do schneidi
v0.27.0 — **plano aposentado em 2026-12-07** como referência histórica;
fases B–E não foram seguidas, ver o próprio doc)  
**Nota 2026-12-07:** os `arquivo:linha` deste relatório deslocaram com os
refactors (extração do `AudioMixer`, `PlaybackEngine` → `src/playback/`,
refatoração da UI) — vale o STATUS, não a coordenada.

---

## 1. Pipeline completo: tick() → paintEvent()

```
QTimer (8ms, Qt::PreciseTimer)
  └─ PlaybackEngine::tick()                          [UI thread]
       ├─ Relógio de áudio + drift correction
       ├─ Frame-skip detection (m_droppedFrames)
       ├─ Loop boundary check
       ├─ applySeekInternal(t) → onSeek(t)
       │    └─ PreviewWidget::applySeekVisual(t)     [UI thread]
       │         ├─ desengasga() se habilitado via env (padrão: desligado)
       │         ├─ updateFrame()                     [UI thread]
       │         │    ├─ clipAt(m_playhead)           [UI thread, O(tracks*clips)]
       │         │    ├─ tryRenderMesa() se Mesa track
       │         │    ├─ Check prefetch cache hit
       │         │    ├─ Check same-frame cache
       │         │    ├─ requestLowerLayers(decW)     [UI thread]
       │         │    └─ requestFrame() → kickFrameWorker()
       │         │              └─ QMetaObject::invokeMethod("decodeOne") → worker thread
       │         └─ update() → paintEvent()           [UI thread, deferred]
       ├─ onPrefetch() → updatePrefetch()             [UI thread]
       │    └─ QMetaObject::invokeMethod("decode") → BgPrefetchWorker thread
       └─ onMixAudio(t) → updateMixAudio()            [UI thread]
            ├─ buildMixSources()                       [UI thread, itera todos os clipes]
            ├─ buildWarmSources()                      [UI thread, itera todos os clipes]
            └─ AudioMixer::updateSources()             [UI thread, adquire m_mutex]

Worker thread (FrameWorker::decodeOne):
  ├─ Check m_ready (1-frame-ahead hit) → instantâneo
  ├─ Check m_pReady (prefetch-swap hit) → instantâneo
  └─ FFmpegDecoder::frameAt()
       ├─ LRU cache lookup (O(n) index rebuild)
       ├─ Seek se necessário (av_seek_frame + flush)
       ├─ Decode loop (av_read_frame + avcodec_send/receive)
       ├─ sws_scale (conversão de formato + resize)
       └─ Store in LRU cache
  └─ emit frameReady → UI thread (QueuedConnection)
  └─ Pre-decode next frame into m_ready

UI thread: onFrameReady()
  ├─ Adaptive quality monitor
  ├─ Store in m_frameFull
  ├─ applyCrop()                                      [UI thread]
  │    ├─ QImage::copy() (DEEP COPY de frame inteiro)
  │    ├─ LAINKA effects (per-pixel)
  │    ├─ Motion blur (QPainter compositing)
  │    ├─ applyBasicEffects()                          [UI thread]
  │    │    ├─ applyMasks() (float vector w*h, per-pixel)
  │    │    ├─ Chroma key (aloca QImage novo, per-pixel)
  │    │    ├─ Box blur (aloca QImage temporário, 2-pass)
  │    │    ├─ Grayscale (per-pixel)
  │    │    └─ Brightness/contrast/saturation (per-pixel)
  │    └─ OFX effects (OfxRenderer::applyOfxEffects)
  └─ update() → paintEvent()

paintEvent():
  ├─ Multi-layer compositing (se >= 2 layers)
  │    ├─ QImage acc(canvas.size(), ARGB32) [alocação grande]
  │    ├─ Para cada layer: drawLayer() com QPainter
  │    │    └─ Se alpha < 1.0: COW → deep copy forçado
  │    ├─ Text rendering (QPainterPath)
  │    └─ Cache em m_compositedCache
  └─ Single-layer: drawLayer() diretamente no QPainter
```

---

## 2. Fontes de latência

### CRÍTICO

| # | Problema | Local | Impacto |
|---|----------|-------|---------|
| C1 | `waitReadyBeforeSink()` bloqueia UI thread até 300ms | PreviewWidget.cpp:1301 | **RESOLVIDO** — removido. O mixer já inicia sem aguardar e o conform é aquecido em background; adição do pré-aquecimento do sink e do warm do playhead reduziu o freeze do 1º play. |
| C2 | `applyCrop()` faz deep copy de frame inteiro (8MB 1080p / 33MB 4K) | PreviewWidget.cpp:3411 | ALTO — ainda na UI. Há uso de `ImgPool` local para chroma/desfoque/MotiOn, mas o caminho de efeitos como LAINKA/OFX/frei0r ainda pode rolar na UI em alguns casos. |
| C3 | Efeitos (masks+chroma+blur+color) itera pixels na UI thread | PreviewWidget.cpp:3497 | ALTO — o caminho rápido (crop+efeitos básicos+máscaras) foi movido ao worker para clipes sem LAINKA/MotiOn/OFX/frei0r, com snapshot `FrameFx` (Fix 1 parcial). Faltam mover LAINKA/MotiOn/OFX/frei0r para o worker com paridade preview↔export. |
| C4 | `QAudioSink` criado na UI thread a cada play | PreviewWidget.cpp:3230 | **RESOLVIDO** — o sink é reutilizado entre play/stop. A 1ª criação foi pré-aquecida no startup (`prewarmAudioSink`) via `QTimer::singleShot(0)`, eliminando o freeze de ~1s no 1º play. |

### ALTO

| # | Problema | Local | Impacto |
|---|----------|-------|---------|
| H1 | Compositing aloca QImage cheia a cada paint (8-33MB) | PreviewWidget.cpp:1890 | 2-5ms/frame |
| H2 | `drawLayer()` deep copy via COW para alpha < 1.0 | PreviewWidget.cpp:1727 | 1-3ms/layer |
| H3 | Camadas inferiores competiam com o topo num worker só | PreviewWidget.cpp:3012 | Trava frame do topo — **RESOLVIDO**: sistema magnético com N bobinas (2026-12) |
| H4 | `buildMixSources()` + `buildWarmSources()` itera todos clipes a cada tick | PreviewWidget.cpp:2412 | 0.5-2ms/tick — **RESOLVIDO** (Fix 6: cache por `revision`; medido 0,085 ms/tick) |
| H5 | `AudioMixer::readData()` segura mutex por 10ms (480 samples) | PreviewWidget.cpp:797 | Bloqueia UI |
| H6 | Efeitos de camadas inferiores aplicados na UI thread | PreviewWidget.cpp:3245 | Multiplica C2+C3 — **PARCIAL**: crop+efeitos básicos+máscaras vão p/ o worker via snapshot `FrameFx`; falta LAINKA/MotiOn/OFX/frei0r (Fix 1) |

### MÉDIO

| # | Problema | Local | Impacto |
|---|----------|-------|---------|
| M1 | QTimer 8ms = 3-4 fires por frame a 30fps | PreviewWidget.cpp:1527 | 0.5-2ms overhead |
| M2 | LRU cache index rebuild O(n) a cada decode | FFmpegDecoder.cpp:878 | ~6us/decode — **RESOLVIDO** (LRU intrusivo O(1) com splice; ver CHANGELOG 0.8 "M2") |
| M3 | `releaseBuffers()` a cada 10s causa cold re-seek (50-200ms) | PreviewWidget.cpp:2235 | 1-2 frames stall — **RESOLVIDO** (flush desligado por padrão; ver `desengasgaIntervalMs()`) |
| M4 | `drawClipText()` recria QPainterPath a cada paint | PreviewWidget.cpp:2072 | 0.5-2ms/text |
| M5 | `scopesFrame()` copia+escala frame a cada chamada | PreviewWidget.cpp:1620 | 1-3ms |

### BAIXO

| # | Problema | Local | Impacto |
|---|----------|-------|---------|
| L1 | Seek síncrono durante playback | PlaybackEngine.cpp:56 | 1-5ms/scrub |
| L2 | Coalescing de requests não substitui por tempo | PreviewWidget.cpp:2998 | 2-3 frames intermediários |
| L3 | COW cross-thread copy no frame delivery | FFmpegDecoder.cpp:1067 | 1-10ms |

---

## 3. Sintomas × Causas

| Sintoma | Causas primárias | Severidade |
|---------|-----------------|------------|
| Freeze no play (1ª vez) | **RESOLVIDO** — C1 (`waitReadyBeforeSink` removido) + C4 (1ª criação do sink paga no startup via `prewarmAudioSink()`) + decoder/conform aquecidos (`warmPlayhead`) | RESOLVIDO |
| Video trava mas áudio continua | H3 (lower layers roubam worker) + H6 (efeitos na UI) | ALTO |
| Stall nos pontos de corte | M3 (desengasga cold re-seek) + H3 (novo clipe compete) | MÉDIO |
| Degradação progressiva | M3 (flush do codec a cada 10s) | MÉDIO |
| Multi-track trava | H3 + H6 + H1 (alocação de compositing) | ALTO |
| Scrub com lag | H5 (mutex do AudioMixer) + M1 (timer overhead) | MÉDIO |
| 4K impossível | C2 (33MB copy) + C3 (efeitos em 4K) + L3 (COW cross-thread) | CRÍTICO |

---

## 4. Race conditions e deadlocks

### RC1: Sem deadlock em `m_frameMutex`
Todas as aquisições são na UI thread (via `QueuedConnection`). O worker thread nunca adquire `m_frameMutex` diretamente.

### RC2: Flags `m_workerBusy` / `m_bgPrefetchBusy`
Setadas na UI thread, resetadas quando o sinal do worker chega (também UI thread via `QueuedConnection`). Se o worker crashar, as flags ficam `true` permanentemente → stalling. O destructor limpa, mas falha mid-session não é tratada.

### RC3: Transferência de decoder BgPrefetchWorker → FrameWorker
Segura: `BgPrefetchWorker::decode()` termina antes de emitir `done()` → `done()` é `QueuedConnection` → `warmUpPrefetchDecoder()` também é `QueuedConnection`. Sem race.

### RC4: AudioMixer mutex contention
`readData()` (thread de áudio) e `updateSources()` (UI thread) compartilham `m_mutex`. Sem deadlock, mas `readData()` longo bloqueia `updateSources()`.

---

## 5. Uso de memória

| Buffer | Tamanho | Risco |
|--------|---------|-------|
| `m_frameCacheLru` (FFmpegDecoder) | Até 120 entradas × 8MB (1080p) = 960MB | Alto em 4K (33MB × 120 = 4GB) |
| `m_layerCache` (PreviewWidget) | 1 QImage por layer ativo × 8MB | Médio (10+ tracks = 80MB+) |
| `m_compositedCache` | 1 QImage × 8-33MB | Baixo |
| `AudioConformCache` | 512MB budget | Alto com muitos áudios |
| `drawLayer()` transient QImage | 8-33MB por layer por paint | GC pressure (180 allocs/s a 60fps) |

---

## 6. Fixes recomendados (por prioridade)

| Prioridade | Fix | Esforço | Impacto |
|------------|-----|---------|---------|
| 1 | Mover `applyCrop()` + `applyBasicEffects()` para o worker thread | Alto | CRÍTICO — elimina C2, C3, H6 — **PARCIAL** (crop+efeitos básicos+máscaras no worker via snapshot `FrameFx`; falta LAINKA/MotiOn/OFX/frei0r) |
| 2 | Teto de requests de camadas inferiores por tick | Baixo | ALTO — prioriza frame do topo — **FEITO**: era 1 (`break` fixo); hoje teto = **N = nº de bobinas** (`PIERROT_LAYER_COILS` 1–10, padrão 2) |
| 3 | Pré-alocar buffer de compositing (reutilizar entre frames) | Baixo | ALTO — elimina H1 — **FEITO** (`m_compositedCache` reaproveitado; verificado 2026-12-03) |
| 4 | Usar `QPainter::setOpacity()` em vez de COW manual | Baixo | ALTO — elimina H2 — **FEITO** (`drawLayer()`, ver `PreviewWidget.cpp:2330`) |
| 5 | Double-buffer no AudioMixer (staging + swap atômico) | Médio | ALTO — elimina H5 |
| 6 | Cache de mix sources (reconstruir só na troca de clipe) | Baixo | MÉDIO — elimina H4 — **CÓDIGO APLICADO** 2026-12-03 (`mixSourcesCached`/`warmSourcesCached` em `AudioMixer.cpp`: reconstrói só em edição (`revision`) ou fronteira de playhead; entre isso só vol/pan/mediaPos por tick) — **pendente: compilar e medir** |
| 7 | Tornar `desengasga` adaptativo (intervalo > 10s para clipes curtos) | Baixo | MÉDIO — reduz M3 — **FEITO** (default desligado; env `PIERROT_DESENGASGA_MS` religa) |
| 8 | Pré-criar `QAudioSink` e reutilizar entre play/stop | Baixo | CRÍTICO — **FEITO** (pré-aquecido no startup; reutilizado entre play/stop) |
| 9 | Remover `waitReadyBeforeSink()` do path da UI thread | Baixo | CRÍTICO — **FEITO** |
| 10 | Throttle `scopesFrame()` a 10-15fps | Baixo | MÉDIO — feito (throttle existente) |

---

## 7. Notas de implementação

### Fix 1: Mover efeitos para o worker (maior impacto)

A mudança principal é mover `applyCrop()` + `applyBasicEffects()` para dentro de `FrameWorker::decodeOne()`, antes de emitir `frameReady`. O worker já tem o frame decodificado; adicionar crop + efeitos ali é natural.

**Arquivos afetados:**
- `PreviewWidget.cpp`: `decodeOne()` recebe parâmetros de crop/effects do clipe ativo
- `PreviewWidget.cpp`: `onFrameReady()` recebe frame já processado (sem `applyCrop`)
- `PreviewWidget.h`: novos campos no `FrameReq` ou parâmetros de `decodeOne()`

**Risco:** O clipe ativo pode mudar enquanto o worker decoda. Mitigação: snapshot dos parâmetros no momento do request.
### Fix 9: Remover waitReadyBeforeSink — **FEITO**

O `waitReadyBeforeSink()` existe para evitar áudio mudo nos primeiros 300ms.
Removido do path do play: o mixer inicia direto e o conform é aquecido em
background (aceitamos 1-2 frames de silêncio no warm-up frio).

**Arquivo afetado:** `PreviewWidget.cpp` — `startAudio()` não chama mais
`waitReadyBeforeSink()` (definição em ~1319 permanece, fora do caminho).

### Causa raiz do freeze no 1º play (documentada 2026-10-17)

Evidência com `PIERROT_PLAY_DEBUG=1`:

```
[tick] 1º tick após o play: t=1.233s skip=37   ← freeze de ~1,2 s
FFmpeg+OpenAL failed to initialize FFmpeg audio (0x8000000c)  ← backend de áudio
qt.multimedia.ffmpeg                                             inicializado AQUI
```

A 1ª criação do `QAudioSink` em `startAudio()` custava ~1 s (inicialização do
`qt.multimedia.ffmpeg`). Fix: `prewarmAudioSink()` no startup via
`QTimer::singleShot(0, ...)` + revalidação em `warmPlayhead()`; `startAudio`
só reusa o sink pré-criado (log `[play] startAudio: updateSources=Xms sink=Yms`).
Complemento: `warmPlayhead()` (debounce 180 ms em `applySeekVisual`/`setProject`)
abre+posiciona o decoder do clipe sob a agulha (evita `open()` frio de 500–800 ms)
e chama `conform.request()` (evita "começa mudo").
