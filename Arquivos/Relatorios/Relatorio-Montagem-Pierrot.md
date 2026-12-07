# Relatório de montagem — Pierrot

Data: 2026-11-28
Escopo: arquitetura, camadas, dependências e fluxo de dados do projeto.

---

## 1. Visão geral

O Pierrot é um editor de vídeo (NLE) em C++/Qt com kernel separado da UI. A montagem segue uma arquitetura em camadas, da mais baixa (codecs) à mais alta (interface):

```text
src/
├── laartman/      # L0-L3: motor de codecs (decode)
├── playback/      # transporte (play/pause/seek/loop) — em extração
├── colombina/     # L4-L5: kernel (modelo, cache, render, export, OFX)
├── rust/          # DSP de áudio (pierrot_audiofx)
└── ui/            # L6: widgets, timeline, painéis, monitor
```

Regra estrutural: `colombina/` não pode incluir `ui/`. A UI depende do kernel, nunca o contrário.

---

## 2. Camadas e responsabilidades

### 2.1 Laartman (`src/laartman/`) — motor de codecs
- **L0 (io/)**: `Demuxer`, `PacketReader` (demux, leitura antecipada).
- **L1/L2 (core/)**: `FFmpegDecoder` (decode vídeo/áudio, VAAPI, VFR, sws, seek, GIF, stills).
- **L3 (raiz)**: `Decoder`/`MediaReader` (fachada pública, contrato mínimo).
- **Métricas/erros**: `DecoderMetrics`, `ErrorConceal`.

Características:
- FFmpeg in-process;
- VAAPI com auto-cura;
- cancelamento cooperativo;
- resultado tipado (`DecodeStatus`).

### 2.2 Playback (`src/playback/`) — transporte
- `PlaybackEngine`: play/pause, seek, shuttle JKL, loop, tick, dropped frames.
- `PlaybackHost`: interface para desacoplar do `PreviewWidget`.
- Em transição: hoje ainda herdado por `PreviewWidget`; alvo é composição.

### 2.3 Colombina (`src/colombina/`) — kernel
- **models/**: `Project`, `Track`, `Clip`, keyframes, serialização `.Blanc`.
- **ffmpeg/**: `MediaCache`, `ProxyManager`, `AudioConformCache`, `SourcePool`, `FramePipeline`, `FrameCache`, `FFmpegEncoder` (experimental).
- **render/**: `MesaRenderer` (composição 2D CPU).
- **export/**: `ProjectExporter`, LAINKA, OFX, EDL CMX3600, pre-render.
- **ofx/**: host OFX (plugins de terceiros).
- **frei0r/**, **mesh/**: efeitos/malhas.

### 2.4 Rust (`src/rust/pierrot_audiofx`)
- DSP de áudio (EQ, reverb) via FFI.

### 2.5 UI (`src/ui/`)
- `monitor/`: preview, playback, áudio, frames, ready, render, overlays.
- `timeline/`: widget, drag, paint, comandos, clipboard.
- `panels/`: media pool, effects, color, express.
- `dialogs/`: export, settings, mask editor.
- `audio/`: mixer, FX.
- `motion/`: graph/velocity editors.
- `mesa/`: pantalone/pivot widgets.

---

## 3. Alvos de build (CMake)

- **pierrot**: executável principal.
- **libcolombina**: biblioteca estática do kernel.
- **liblaartman**: motor de codecs (compilado no app).
- **libpierrot_playback**: (em formação) transporte.
- **Testes Qt**: `tst_decoder_api`, `tst_concurrency`, `tst_sourcepool`, `tst_framecache`, `tst_framepipeline`, `tst_audiofx_dsp`, `tst_encoder`, etc.
- **Sanitizers**: opcionais (`PIERROT_SANITIZE=ON`).

Dependências externas:
- Qt5/Qt6 (Widgets, Concurrent, Multimedia, Svg, Test)
- FFmpeg (libavformat/codec/util/swscale/swresample)
- CMake ≥ 3.16, C++17.

---

## 4. Fluxo de dados (preview)

```text
Timeline/Project
   ↓
PreviewWidget (adapter Qt)
   ↓
PlaybackEngine (transporte)
   ↓
FramePipeline / SourcePool / FrameCache
   ↓
Laartman::Decoder (FFmpegDecoder)
   ↓
libav* (decode VAAPI/CPU)
   ↓
MesaRenderer (composição CPU)
   ↓
QPainter → monitor
```

Áudio:
```text
AudioConformCache (PCM 48k)
   ↓
PreviewAudio / AudioMixer
   ↓
sink de áudio
```

Export:
```text
ProjectExporter → filter_complex (ffmpeg CLI) → arquivo final
```

---

## 5. Cache e concorrência

- **SourcePool**: pool global de decoders por caminho (budget `PIERROT_DECODER_POOL`, padrão 10).
- **FrameCache**: LRU intrusivo O(1), budget de bytes (`PIERROT_FRAMECACHE_MB`, padrão 512 MB).
- **FramePipeline**: prefetch/lookahead de frames.
- **AudioConformCache**: PCM S16/48k estilo Olive, até 512 MB.
- **MesaRenderer**: cache de composto (8 frames).
- Workers:
  - worker principal (topo, prioridade absoluta);
  - **N bobinas** `preview-layers-0..9` para as camadas inferiores
    (sistema magnético, 2026-12; `PIERROT_LAYER_COILS` 1–10, padrão 2 —
    era um worker `preview-layers` único até dezembro).

---

## 6. Aceleração

- Decode: VAAPI (Linux), auto-cura após falhas, fallback software.
- Encode export: `h264_nvenc` → `h264_vaapi` (desligado por padrão).
- Composição: 100% CPU (QPainter/QImage) — maior gap vs. Vegas.

---

## 7. Testes e qualidade

- Qt Test (sem dependência nova).
- Sanitizers (ASan/UBSan) opcionais.
- Golden frames/determinismo em `tst_decoder_api`.
- Concorrência em `tst_concurrency` e `tst_sourcepool`.

---

## 8. Pontos de atenção

- `PreviewWidget` ainda é grande (~8k LOC no total do monitor).
- Playback ainda herdado pelo widget (em migração).
- `FFmpegEncoder` experimental (órfão em produção).
- VAAPI global mutável.
- Documentação/versionamento inconsistente (Laartman v0.3 vs v0.4).

---

## 9. Direção de evolução

1. Finalizar desacoplamento do playback (`PlaybackHost` + composição).
2. Limpar código órfão/experimental.
3. Melhorar VAAPI (indicador UI, runtime).
4. Seek index persistido.
5. Aumentar cobertura de testes no motor e no kernel.

---

## 10. Nota

Este relatório reflete o estado após as mudanças recentes:
- VAAPI toggle runtime;
- remoção de artefatos de build;
- `FFmpegEncoder` fora do build principal;
- criação de `src/playback/` e `PlaybackHost`.