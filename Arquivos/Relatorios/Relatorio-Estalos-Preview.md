# Relatório: estalos no preview (play / pico / pausa)

**Data:** 2026-12-08 · **Status:** INVESTIGAÇÃO CONCLUÍDA (somente leitura)
**Relato:** "estalo ao dar play, ao passar por pico de áudio, ou dar pausa"
**Hipótese do usuário:** "já estava e deixamos passar (trabalho de madrugada,
volume baixo)" — **CONFIRMADA pelo git**.

---

## Regressão? NÃO (evidência)

- `git log --since=2026-12-05 -- src/ui/audio src/playback src/ui/monitor` →
  **1 commit** (`38c7ce5`, métricas/Fix C): diff **sem nenhuma** linha de
  áudio/sink/mix;
- `a08e44e` (Fix 6, 03/12): cache de `buildMixSources` — **não toca**
  `readData`, de-click, tail nem stop;
- Commits A1/A2/A4/A5 (08/12): **100% exportador**;
- Código do estalo é antigo: de-click/threshold 0,25 FS de `3ae631a` (28/09)
  e `1c5401f` (19/10);
- Resíduo indireto plausível: os commits de bobinas (05–07/12) subiram o
  teto de decode 4→10 → mais contenção de CPU → **possível underrun do
  sink** (gap = estalo), e **não há monitoramento de `error()/state()` do
  `QAudioSink`** em lugar nenhum.

## As3 causas (rankeadas)

### #1 — PLAY:1º chunk "cru"
1. Cada play cria `AudioMixer` novo (`PreviewAudio.cpp:140`) e
   `reseek=true` zera `m_tailXX` (`AudioMixer.h:119`) → o de-click **nunca
   tem predecessor** no primeiro `readData`;
2. `initSource` ancora `srcOutStart = max(clipStart, m_outFrame)`
   (`AudioMixer.h:131-136`) → o primeiro sample já é a onda no playhead,
   **sem fade-in**; proteção só é fallback `|first| > 8192`
   (`:531-536`) — degraus até **0,25 FS passam intocados**, e em `t=0`
   `nem headSeam` existe (exige `srcOutStart > 0`, `:509-510`);
3. `waitReadyBeforeSink` foi removido de propósito (`PreviewAudio.cpp:150-153`):
   com **conform frio**, `readFrames` devolve menos que o pedido e o resto do
   chunk fica **zerado** (`AudioMixer.h:440-443`); quando o sinal volta, é
   com `i0=0` e `srcOutStart < m_outFrame` → `headSeam` **falso** → degrau
   0→onda **sem de-click nenhum**.

### #2 — PAUSA: `QAudioSink::stop()` bruto
- `PlaybackEngine::stopPlaybackInternal` (`PlaybackEngine.cpp:282-295`) →
  `stopAudio()` → `m_audioSink->stop()` (`PreviewAudio.cpp:212`) com o
  buffer **cheio de dado não-zero**: o Qt descarta o que está em voo →
  corte no meio da onda = degrau;
- **Não existe rampa/fade de parada** em lugar nenhum (grep `fade|ramp` em
  `PreviewAudio.cpp`: zero);
- O mixer morre no pause → o play seguinte cai no mecanismo do **#1**;
  `m_tailXX` não é preservado entre play/pause.

### #3 — PICO: clip duro em cascata (sem wraparound)
- Somatório do barramento `qBound` int16 (`AudioMixer.h:585-588`), soma
  master `qBound(-1,1)` (`:626-631`) e `masterVolume` **depois** com novo
  `qBound` (`:637-642`);
- Fader aceita **0..2** (`MixerWidget.cpp:396/603/833`), volume de
  clipe/faixa **0..2** (`AudioMixer.cpp:48`) → um clipe em 1,5× já clipa
  sozinho; **nenhum limiter/headroom** em ponto algum;
- `std::lround` em todos os estágios (sem truncamento/crossover) e
  `std::clamp(-1,1)` na saída dos biquads (`AudioFxDsp.h:461/519/585`) →
  **não há wraparound**: o estalo de pico é **distorção de clip**
  (harmônicos ímpares), não estouro de registrador;
- Corte acontece dentro do `readData`, antes do sink (Int16/48k/estéreo,
  `PreviewDebug.h:41`).

## O que o de-click NÃO cobre (lacunas)

`headSeam` **e** (salto > 0,25 FS vs tail **ou** sem pred e `|first| > 8192`),
crossfade64 amostras:
1. corte de barramento/master por `qBound` (age por fonte, antes da soma);
2. pausa/stop (mixer não é chamado; sink é cortado);
3. play com `|first| ≤ 0,25 FS` e play em `t=0`;
4. retorno de lacuna de conform (`headSeam` falso);
5. costura exatamente na fronteira de chunk (tail só grava se `i1 < nFrames`
   `:494`);
6. **seed "entre chunks"**: a tail é indexada por índice RELATIVO AO CHUNK
   (`:498`, `:20`) → entre chunks o match nunca corresponde à posição
   absoluta real;
7. descontinuidades ≤ 0,25 FS (clip leve passa);
8. ⚠️ **BUG colateral**: fade-out usa `idx = (i0-1-k)*2` com
   `n = min(64, prod)` **sem limitar por `i0`** (`:543-550`) → costura nos
   primeiros `i0 < 64` frames do chunk = `idx` **negativo** = **escrita
   fora do buffer** (corrupção de heap / artefatos imprevisíveis).

## Confirmação empírica (quando quiser medir)

```bash
# grava a saída do sistema durante play → pico → pausa (PipeWire):
pw-record --rate 48000 --format s16 --channels 2 /tmp/opencode/prev.wav
# depois:
ffmpeg -i /tmp/opencode/prev.wav -af "astats=metadata=1:reset=0" -f null -   # picos/clip
ffmpeg -i /tmp/opencode/prev.wav -af silencedetect=noise=-60dB:d=0.005 -f null -
# logs de underrun do Qt:
QT_LOGGING_RULES="qt.multimedia.*=true" ./pierrot   # procura underrun/Idle
```

## Veredito final

Os três estalos são **mecânicos e antigos**: play sem rampa confiável +
lacuna de conform sem de-click; pausa com `stop()` sem fade-out; pico com
clip duro em3 estágios — **sem regressão de commit**, com resíduo possível
dos underruns (bobinas4→10, sem monitor do sink). O item8 (idx negativo) é
**bug de memória** e tem prioridade própria.
