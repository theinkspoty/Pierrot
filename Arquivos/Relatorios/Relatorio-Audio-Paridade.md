# Relatório: Áudio — Paridade Preview × Export (estudo pré-branch)

**Data:** 2026-12-08 · **Status:** ESTUDO — nenhum código alterado
**Branch proposta:** `refactor/audio-sistema`
**Bug reportado:** "na edição um áudio está baixo; na exportação sai alto" —
especialmente com múltiplas faixas (voz / música de fundo / efeitos).

> Método: mapeamento dos DOIS pipelines com `arquivo:linha` + testes de
> comportamento do ffmpeg do sistema (`/usr/bin/ffmpeg`, 8.1.4) em `-f null -`
> (nenhum arquivo escrito). Paridade preview↔export é a lei (KERNEL.md).

---

## 1. Pipeline PREVIEW (ordem de aplicação)

1. Tick: `PlaybackEngine:560 onMixAudio` → `PreviewPlayback:198` →
   `PreviewAudio:232 updateMixAudio`.
2. `PreviewAudio:234-241` — master volume + master EQs;
   `mixSourcesCached(p,t)` + `warmSourcesCached` (Fix 6).
3. `AudioMixer.cpp:321-354 mixRefresh` — dentro da janela de fronteira só
   recalcula `vol/pan/mediaPos` por tick (`:338-340`); fora, rebuild completo.
4. `buildMixSources` (`AudioMixer.cpp:57-170`): só faixas de áudio visíveis
   (`:79`), mute/solo (`:82`), `si.vol = previewClipAudioVol(...)` (`:91`),
   `pan = kfValue(tr.kfPan, tr.pan, t)` (`:96`).
5. **`previewClipAudioVol` (`AudioMixer.cpp:22-49`) — ordem exata:**
   `c.volume × kfValue(c.kfVolume, 1.0, rel) × kfValue(tr.kfVolume, tr.volume, t)`
   → fadeIn linear (`:26`) → fadeOut linear (`:27`) → crossfade de transição
   `sin(π/2·p)` com vizinhos sobrepostos da MESMA faixa (`:33-47`) →
   `clamp(0,2)` (`:48`). **Envelope avaliado POR TICK** (`rel = t − c.pos`).
6. `readData` (`AudioMixer.cpp:325-673`) — **Fix 5 PENDENTE**: `QMutexLocker`
   (`:326`) segura o chunk INTEIRO no callback. Ordem interna: gating →
   leitura/speed → FX do clipe (`:488`: EQ → invert → denoise → AGC →
   reverb) → de-click/costura → **pan equal-power** (`:568-576`) →
   **ganho `s->vol`** (`:577-578`) → soma na faixa → FX/EQ da faixa →
   master → volume master → master EQ → níveis.

## 2. Pipeline EXPORT (ordem emitida)

- Coleta (`ProjectExporter.cpp:305-314`): mute/solo/visible idêntico; crossfade
  `:319-334` (só adjacente ordenado).
- Por clipe (`:1147-1280`): `atrim` → `atempo(speed)` → `afade` (curva linear)
  → crossfade `qsin` → `adelay` → **`volume='…'` (`:1202-1221`)** → `afftdn`
  → `equalizer` → pan `aeval` → `aformat` → **`loudnorm=I=-14:TP=-1.5`
  (`:1252-1253`)** → invert → reverb (`aecho`).
- Por faixa (`:1287-1351`): **`amix` SEM `normalize=0` (`:1298-1302`)** →
  denoise/EQ → reverb.
- Final (`:1352-1364`): **`amix` SEM `normalize=0` (`:1359-1362`)** →
  volume master → master EQs.
- **Gerador do `volume=`** (`:1209-1220`): `clipGain = num(c->volume)` ×
  `num(ar.trackVol)` quando não há envelope → **`clip(1.000*0.070,0,2)` =
  Clip::volume 1.000 × Track::volume 0.070 (fader 7%)**, clamp 0..2 = mesmo
  do preview. Expressão **constante** (sem `t`) quando `!clipEnv && !trackEnv`
  (`:1204`). `kfExpr` (`ProjectExporterPriv.h:399-476`): `if(lte(t,T1),V1,…)`
  em tempo absoluto; **default final = valor do ÚLTIMO keyframe (`:473`)**.

---

## 3. Divergências (resumo — preview × export)

| # | Estágio | Preview | Export | Status |
|---|---|---|---|---|
| 1 | Volume do clipe / clamp 0..2 | `AudioMixer.cpp:24` / `:48` | `ProjectExporter.cpp:1209-1219` / `:1216` | IGUAL |
| 2 | **Envelope clipe `kfVolume`** | por tick (`:24`, `:338`) | `:1213` via `kfExpr` **sem `:eval=frame`** | **DIFERENTE** |
| 3 | **Volume/faixa + envelope faixa** | `:25` / `:96` | `:1218` (mesmo `kfExpr`, mesmo eval) | **DIFERENTE** |
| 4 | fadeIn/fadeOut | `:26-27` sem clamp de soma | `:1158-1159` (fadeOut ≤ dur−fadeIn) | DIFERENTE (leve) |
| 5 | Crossfade de transição | qualquer sobreposição (`:33-47`) | só adjacente (`:319-334`) | DIFERENTE (escopo) |
| 6 | Pan centro | `|p|≤1e-3` → 1.0 (`AudioMixer.h:570-576`) | `|p|≤0.01` → nada; **ramo de envelope sem centro → −3 dB** (`:1241`) | DIFERENTE |
| 7 | Mute/solo/visible | `:66-67,:79-87` | `:299-307` | IGUAL |
| 8 | **Somatório por faixa** | soma pura (`:585-588`) | `amix` **÷N** (`:1298-1302`) | **DIFERENTE** |
| 9 | **Somatório final** | soma pura (`:626-632`) | `amix` **÷M** (`:1359-1362`) | **DIFERENTE** |
| 10 | Reverb dry/wet | mistura linear (`:454-459`) | `amix normalize=0` | IGUAL |
| 11 | Ordem ganho × FX clipe | FX → ganho (`:488` → `:577`) | ganho → FX (`:1220` → `:1222+`) | DIFERENTE |
| 12 | Normalize | AGC −14 dB **antes** do ganho (`FX:443-453`) | `loudnorm` **depois** do ganho (`:1253`) | **DIFERENTE** |
| 13 | Dedupe de duplicatas | `AudioMixer.cpp:170-182` | **nenhum** | **SÓ-PREVIEW** |
| 14 | De-click/costura | `:507-561` | nenhum | SÓ-PREVIEW |
| 15 | Volume master + master EQ | `:637-649` | `:1366-1386` | IGUAL |
| 16 | Base do envelope antes do 1º key | `Project.h:173` → **base** | `ProjectExporterPriv.h:407` → **1º key** | DIFERENTE |
| 17 | Multicam (áudio do ângulo) | `mediaIdAt` (`:89`) | `c.mediaId` (`:309`) | DIFERENTE |
| 18 | Speed do áudio | interpolação (`:434-470`) | `atempo` (`:1176`) | IGUAL (método distinto) |

O `Relatorio-Audio.md` (22/09) declarava paridade de volume/automação — **não
cobria `eval` do filtro `volume` nem `normalize` dos `amix`**; ambos estão
ausentes da tabela original dele.

---

## 4. Hipóteses rankeadas (com medição)

### H1 — ALTA: `volume` do ffmpeg é avaliado **uma vez** (`eval` default `once`)
- Emitimos `volume='…'` **sem `:eval=frame`** (`ProjectExporter.cpp:1220`);
  com `t`, a avaliação única cai no default = **valor do ÚLTIMO keyframe**
  (`ProjectExporterPriv.h:473`); o preview avalia **por tick**.
- **Medido no ffmpeg 8.1.4:**
  - `volume='0.1+0.9*lt(t,1)'` default → **constante**; com `:eval=frame` → anima;
  - expressão idêntica à do Pierrot (`clip(1.0*if(lte(t,1),0.2,…))`) default →
    **constante = último kf**; `:eval=frame` → anima;
  - envelope terminando em 0.2 → **constante 0.2**;
  - `adelay` + `:eval=frame` → `t` = tempo absoluto da timeline (bateu com o
    design do offset `c->pos`) → **só falta o `eval`**.
- **Efeito no bug:** automação de ducking que **volta ao valor final alto**
  (música em 0,07 durante a voz, último kf = 1.0) → preview baixo,
  **export no valor do último kf** → "sai alto".

### H2 — ALTA: `loudnorm` DEPOIS do ganho (export) × AGC ANTES do ganho (preview)
- Export: `volume` (`:1220`) → `loudnorm I=-14` (`:1253`) ⇒ o loudnorm
  **desfaz** `clipVol×trackVol` e pode **boostar** um clipe fraco de volta a
  −14 LUFS. Preview: AGC (`AudioFxDsp.h:443-453`, clamp ±12 dB) → ganho
  (`:577`). Só vale com `Clip::normalize` ligado.
- **Efeito no bug:** abaixei o clipe p/ 0,07 na edição → loudnorm sobe de
  volta → "ficou alto".

### H3 — MÉDIA: `amix` sem `normalize=0` (÷N) nos dois somatórios
- `ProjectExporter.cpp:1298-1302` e `:1359-1362` × soma pura do preview.
- **Medido:** 2×0.5 → −6.0 dB (default) vs −0.0 dB (`normalize=0`);
  com `dropout_transition=0` e inputs de durações diferentes o ganho
  **rampa ao longo do tempo** (−8.1 dB vs baseline −6.0 dB).
- Direção: sozinho deixa o export **mais baixo** (não explica "alto"), mas
  quebra paridade e o balanço entre faixas (N diferente por faixa = ÷N
  diferente = **balanceamento errado**).

### H4 — MÉDIA: dedupe de duplicatas só no preview
- Mesmo arquivo+stream sobreposto toca **1× no preview, 2× no export**
  (`AudioMixer.cpp:170-182` vs `ProjectExporter.cpp:305-314`) → até **+6 dB**
  naquele elemento → "ficou alto".

### H5/H6 — BAIXAS
- `fadeOut` clampado no export (`:1159`) vs sem clamp no preview;
  crossfade só entre adjacentes no export × qualquer sobreposição no preview.
- Pan com envelope sem caso de centro no export (−3 dB); base do envelope
  antes do 1º key: preview usa **base**, export usa **valor do 1º key**.

---

## 5. Plano da branch `refactor/audio-sistema`

Ordem por risco × esforço — **um fix por vez, com teste** (regra 5).

### Fase A — paridade (em andamento)

- **A1 ✅ — `:eval=frame` no `volume` com envelope** (H1): commit `27faf71`;
  teste `audioEnvelopeEvaluatesPerFrame`; medição T13 (−21,1 dB constante
  vs −24,1 dB animando = delta previsto).
- **A2 ✅ — `normalize=0` em todos os `amix` de somatório** (H3): commit
  `c4d831c`; teste `audioMixSumsWithoutNormalization`; medição T14 (2 inputs
  −24,1 dB default vs −18,1 dB com `normalize=0` = ÷2 exato).
- **A3 — ordem `loudnorm` × ganho** (H2) — decidir: mover `loudnorm` ANTES do
  ganho ou remover por clipe (só master)? Exige decisão de produto + medição
  de loudness antes/depois. **Não fazer sem aprovação.**
- **A4 ✅ — dedupe de duplicatas no export** (H4) — commit `259b8b5`: o
  preview descarta por GEOMETRIA — mesmo arquivo+stream com janelas de
  saída que se interceptam (`AudioMixer.h:162-182`, `geomDup`; sobrevivente
  = menor id); o export soma tudo → até +6 dB e eco. Implementado na coleta
  `aclips` **antes** da emissão dos inputs (índices `inIdx` consistentes):
  janela totalmente coberta → clipe descartado; parcial → gate por quadro
  pós-`adelay` (`volume='if(between(t,…),1,0)':eval=frame`). T15: −6,0 dB
  (1 peça) / −3,0 dB (2 peças) — deltas exatos.
- **A5 ✅ — base do envelope antes do 1º key** (H6, #22) + **centro do pan
  com envelope** (#6) — commit `a3c4355`: `kfExpr` agora devolve a BASE
  antes do 1º key (`if(lt(t,T0),BASE,if(lte(t,T0),V0,…))`, igual ao
  `kfValue` do preview — vale pra vídeo/áudio/máscaras, é compartilhado);
  pan com envelope com caso de centro = unity (era −3 dB; limiar 1e-3 do
  preview também no ramo estático). T16: −27,0 dB vs esperado −27,1
  (controle antigo = silêncio); centro −21,1 = baseline. Teste:
  `audioEnvelopeBaseAndPanCenter`.

### Fase B — Testes

`tst_exporter` hoje tem **ZERO asserções de áudio** (A1/A2 já começaram a
mudar isso); falta snapshot do grafo de áudio (`volume=`, `amix`, `afade`) +
um teste que roda o ffmpeg num projeto mínimo e compara curva/loudness.
Sem isto qualquer fix é opinião.

### Fase C — Mixer (arquitetura)

Fix 5 (double-buffer do `readData`) e o que o estudo apontar (ordem FX×ganho,
de-click) — só depois da paridade.

### Fase D — Ferramentas profissionais de áudio (pedido do usuário, 2026-12-08)

> Referência visual do usuário: EQ estilo "algo assim" — curva com
> **analisador de espectro ao fundo**, nós numerados e rótulos de faixa
> (SUB · GRAVES · MÉDIOS · PRESENÇA · AGUDOS).
>
> **Já existe** (não prometer de novo): `EqCurveView` (curva de resposta
> somando os biquads, eixo log 20 Hz–20 kHz, nós arrastáveis — "estilo
> Audition"), `ParametricEqPage` (bandas add/remove, Bell/low-shelf/
> high-shelf, ±24 dB, padrão de 5), `ParametricEqDsp`, emissão no export
> (`parametricEqFilters` — faixa e master) e dock no MainWindow com undo.

- **D1 — analisador de espectro ao fundo** do `EqCurveView`: FFT do mix de
  preview em tempo real (reaproveitar a FFT do `AudioFxDsp`), ring buffer,
  repaint ~30 fps, pico/hold opcional;
- **D2 — nós numerados (1..8)** na curva + **rótulos de faixa** no topo
  (SUB · GRAVES · MÉDIO-GRAVE · MÉDIOS · MÉDIO-AGUDO · PRESENÇA · AGUDOS) e
  default de 5 → 8 bandas;
- **D3 — tipos de filtro que faltam**: `lowpass`/`highpass`/`notch` no
  `EqBandType`, no `ParametricEqDsp` e no `parametricEqFilters` (a
  referência mostra o corte suave de LPF no agudo) — DSP + export + UI
  juntos, senão quebra a paridade;
- **D4 — polish de estúdio**: A/B compare, bypass global, listen (solo) da
  banda selecionada, presets (voz, podcast, música, limpeza de grave);
- **D5 — EQ paramétrico por CLIPE**: hoje o clipe só tem 3 biquads fixos
  (120/1000/6000 Hz); usar a mesma `ParametricBand` no clipe (modelo + DSP
  + export + UI).

**Lacunas de teste hoje** (constatadas): `tst_exporter`/`tst_export_pipeline`
sem nenhuma asserção de áudio; nenhum teste roda o ffmpeg no grafo de áudio;
`kfExpr` sem teste; AGC/`loudness` fora do `tst_audiofx_dsp`.

---

## 6. Repro de medição (para validação dos fixes)

```bash
# H1: expressão constante vs eval=frame (curva por janela)
ffmpeg -v error -f lavfi -i "sine=f=440:d=4" -af \
  "volume='0.1+0.9*lt(t,2)':eval=once,astats=metadata=1:reset=40" -f null -
ffmpeg -v error -f lavfi -i "sine=f=440:d=4" -af \
  "volume='0.1+0.9*lt(t,2)':eval=frame,astats=1:reset=40" -f null -

# H3: amix normalize
ffmpeg -v error -f lavfi -i "sine=f=440:d=1" -f lavfi -i "sine=f=550:d=1" \
  -filter_complex "[0][1]amix=inputs=2" -f null -   # default: -6 dB
ffmpeg ... "[0][1]amix=inputs=2:normalize=0" ...    # esperado: -0.0 dB
```
