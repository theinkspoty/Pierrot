# Relatório: 3 sintomas de export × preview (piscada, tremida, tick/granulado)

**Data:** 2026-12-08 · **Status:** INVESTIGAÇÃO CONCLUÍDA (somente leitura;
medições com ffmpeg 8.1.4 via stdout, nenhum arquivo gravado)
**Sintomas relatados pelo usuário** no export real com A1+A2:
1. "a cada corte tem uma piscada preta, parece que tem um espaço";
2. "as animações são exportadas meio tremidas, mesmo suaves no preview";
3. "tick tick no áudio em certas partes, um granulado em pequenos momentos".

---

## SINTOMA 1 — piscada preta a cada corte

### Fatos
- `num(v) = QString::number(v,'f',3)` → **3 casas decimais**
  (`ProjectExporterPriv.h:284-286`); é o único formatador de tempos do grafo.
- Janela de cada camada: `end = pos + dur` (`ProjectExporter.cpp:607-609`) e
  `enable='between(t,num(pos),num(end))'` em todos os pontos de composição:
  `:585-586`, `:600-601` (Mesa), `:1160-1161`, `:1164-1168` (slide/wipe),
  `:1170-1171` (estático), `:1187-1194` (blend) — todos com `eof_action=pass`.
- Cadeia do clipe: `setpts=(PTS-STARTPTS)/speed+pos/TB,trim=duration=num(dur)`
  (`:676-677`) + entrada `-ss in -t dur*speed` (`:505`, `:508`).
- Fundo = input 0 `color=c=black` (`:414-420`) → qualquer frame sem camada
  ativa = **preto**.
- Não existe `end - 1/fps` nem epsilon nas janelas de vídeo.
- Preview nunca tem buraco por construção: seleção `[pos, pos+dur)`
  semi-aberta (`PreviewRender.cpp:340`), carência de corte segura o frame
  anterior (`:261-279`, `:608-614`), playhead quantizado `round(t*fps)/fps`
  (`PlaybackEngine.cpp:114`, `:146`).

### Timeline reproduzida (fps=30, corte no frame n=2)
| | janela emitida | stream do clipe |
|---|---|---|
| clipe1 | `between(t, 0.000, 0.067)` | `trim=duration=0.067` → último frame em t=0,0333 |
| clipe2 | `between(t, 0.067, 1.000)` | primeiro frame em t=0,0667 |

`num(0,0666667) = 0,067` → em t=0,0667: clipe1 **dentro** da janela mas em
**EOF** (`eof_action=pass` → fundo) e clipe2 **fora** da janela
(`0,0666667 < 0,067`) → **frame preto**. Em t=0,1000 clipe2 ativo → normal.

### Hipóteses ranqueadas
1. **CONFIRMADA — `num()` arredondando pra cima na fronteira.** Preto ⟺
   `round3(n/fps) > n/fps` (4ª casa ≥ 5): o mesmo arredondamento descarta o
   frame de saída no `trim` **e** desativa o `enable` do clipe de entrada.
   Medido em 4 execuções: `num=0.033` e `0.133` → **sem preto**; `0.067` →
   frame 2 preto; `0.167` → frame 5 preto. Isolamento: alargando só o
   `enable` do clipe2 → o preto **some**; mantendo o `trim` exato →
   **persiste** (culpa do par enable+trim).
   Ocorrência: **30 fps → ~1/3 dos cortes** (n≡2 mod 3); 60 fps → n≡1;
   24 fps → n=1,4,7…; **25 fps → nunca** (múltiplos de 0,04 exatos em 3 casas).
2. BAIXA — `eof_action=pass` sobre o fundo: é o *veículo*, não a causa.
3. BAIXA — transição com janela menor: não abre buraco (medido).
4. DESCARTADA — `end - 1/fps`/epsilon: não existe no código.

### Reprodução
```bash
# idêntica ao grafo do export (stdout):
ffmpeg -v error -f lavfi -i color=c=black:s=32x32:r=30:d=1 -f lavfi -i color=c=white:s=32x32:r=30:d=1 \
 -f lavfi -i color=c=red:s=32x32:r=30:d=1 -filter_complex \
 "[0:v]format=rgba[bg];[1:v]setpts=(PTS-STARTPTS)+0.000/TB,trim=duration=0.067,format=rgba[v1];\
 [2:v]setpts=(PTS-STARTPTS)+0.067/TB,trim=duration=1.000,format=rgba[v2];\
 [bg][v1]overlay=0:0:eof_action=pass:enable='between(t,0.000,0.067)':eval=frame[m1];\
 [m1][v2]overlay=0:0:eof_action=pass:enable='between(t,0.067,1.000)':eval=frame[vout]" \
 -map "[vout]" -f rawvideo -pix_fmt gray - | python3 -c "import sys;d=sys.stdin.buffer.read();n=1024;[print(i,i/30,sum(d[i*n:(i+1)*n])//n) for i in range(6)]"
# no export real:
ffmpeg -i OUT.mp4 -vf "blackdetect=d=0.05:pix_th=0.10" -f null -
```

### VEREDITO S1
**1 frame preto em todo corte cuja fronteira arredonda pra cima em 3 casas**
(`num()` nos `enable`/`trim`): o clipe de entrada fica desativado no frame do
corte e o de saída já está em EOF → `eof_action=pass` sobre o fundo preto.
**~1/3 dos cortes em 24/30/60 fps; 0 em 25 fps.**

---

## SINTOMA 2 — animações "tremidas"

### Fatos
- Export — posição: `x='main_w/2-overlay_w/2+txExpr'`, `y=…` (`:1156-1157`),
  expressões de `kfExpr(kfTx/kfTy,…)` (`:631-632`) emitidas em `:1160`,
  `:1164`, `:1187`. **Nenhum round/floor/ceil antes de emitir.**
- **Medido — `overlay` arredonda x/y pra BAIXO ao PAR (passo de 2 px,
  enviesado p/ baixo):** `11.2→10`, `11.7→10`, `10.5→10`, `7.2→6`, `7.7→6`;
  idêntico com main `rgba` e `yuv420p`. Movimento `x='10+t*10'` @30fps →
  colunas **10,10,10,10,10,10 → 12,12,12,12,12,12 → 14…** (degrau de 2 px a
  cada 6 frames, pulando os ímpares).
- Export — escala: `scale=w='iw*…'` (`:851-852`), **medido: piso**
  (101×1.5=151,5→**151**); centragem do canvas `[cv][px]overlay
  x='(main_w-overlay_w)/2'` (`:880-882`) **medido: truncada ao par** (ideal
  29,5→28, 29,0→28, 30,0→30) → durante zoom o centro salta em 2 px.
- Export — rotação: canvas **fixo** `ow/oh=ceil(...)` no build (`:910-927`) →
  sem variação de tamanho por frame (só o caminho Lainka usa `rotw/roth`).
- Preview: transform em **dupla precisão** no QPainter
  (`PreviewRender.cpp:299-302`), sem `setRenderHint` nesse caminho.
- **Amostragem temporal IGUAL nos dois**: preview quantiza playhead em
  `round(t*fps)/fps` (`PlaybackEngine.cpp:114`, `:146`); export avalia
  `eval=frame` nos PTS `n/fps` — **não há interpolação contínua em nenhum
  dos dois**.
- fps do export é combo `{24,25,30,50,60}` com default = fps do projeto se
  estiver na lista (`ExportDialog.cpp:74-78`); senão cai em **24**.

### Hipóteses ranqueadas
1. **(a) DEGRAU DE POSIÇÃO — a causa da "tremida":** `overlay` trunca e
   alinha x/y ao par → passo de 2 px sempre p/ baixo, enquanto o preview
   trabalha em double na grade de tela.
2. **(b) DEGRAU DE ESCALA/CENTRAGEM — alta para zoom:** `scale` com piso +
   centragem truncada ao par.
3. **(e) Qt × ffmpeg — média (agravante):** preview sem
   `SmoothPixmapTransform` → rasterização inteira também, mas na grade de
   tela com arredondamento simétrico; export sempre na grade de 2 px.
4. **(f) baixa/média:** `opacityFades` em passo de ~2 frames (fps 30 fixo) e
   easings em 12 retas (`ProjectExporterPriv.h:530-533`, `:446-463`).
5. (c) DESCARTADA — rotação usa canvas fixo.
6. **(d) REFUTADA** — o preview **também** amostra em `n/fps`; só explica
   "choppy" (não tremida) se o fps do combo de export ≠ fps do projeto.

### VEREDITO S2
**"Tremida" = quantização inteira do `overlay` (2 px, p/ baixo) na posição e
na centragem da escala, contra o preview em double na grade de tela** —
(a) + (b), com (e) como agravante; **(d) refutada**, (c) descartada.

---

## SINTOMA 3 — tick nos cortes / granulado

### Fatos
- **Preview tem de-click; export não** (divergência #14, SÓ-PREVIEW):
  detecção de descontinuidade + crossfade de **64 amostras (~1,3 ms)** com
  limiar 0,25 FS (`AudioMixer.h:502-561`); grep em `ProjectExporter.cpp` →
  **nenhum**.
- **Cortes justapostos não ganham `afade`**: `audioFades` só nas
  **sobreposições** (`:380-394`) → corte duro = amostra cortada no meio da onda.
- **`adelay` em milissegundos**: `delayMs = llround(c->pos*1000.0)` (`:1220`)
  → grade de 1 ms (±0,5 ms = **±24 amostras @48 kHz**) entre vizinhos.
  Preview ancora em **amostra** (`AudioMixer.h:131-134`).
- **Master do export não tem teto**: `amix normalize=0` (`:1454-1458`) →
  volume master → EQs → `-map` → AAC 192 kbps. **Zero** `alimiter`/
  `acompressor`/`dynaudnorm` no repo.
- **Preview TEM teto**: soma por barramento com `qBound(-32768..32767)`
  (`AudioMixer.h:585-588`) e soma final `qBound(-1,1)` (`:626-631`) antes do
  masterVolume/EQ.
- **A2 (`normalize=0`, `c4d831c`) subiu o somatório ~6 dB** (era ÷N).
- Defaults: `denoise/normalize/reverb = false`, `fadeIn = 0` → `afftdn`/
  `loudnorm`/`aecho` só se ligados.

### Hipóteses ranqueadas
**"Tick":** 1. ALTA — costura sem de-click + corte sem `afade`;
2. MÉDIA — `adelay` na grade de ms; 3. MÉDIA — granularidade de frame do
`atrim`/`-t` (±21 ms); 4. BAIXA — gate A4 (só com duplicata).
**"Granulado":** 1. ALTA — **somatório sem teto após A2 + nenhum limiter no
master** (preview satura em int16, export manda float >0 dBFS pro encoder);
2. MÉDIA — degraus do `volume:eval=frame` a cada 1024 amostras em envelopes
rápidos; 3. BAIXA — efeitos ligados/atempo; 4. BAIXA — codec AAC 192 kbps.

### Confirmação no export do usuário
```bash
ffmpeg -i OUT.mp4 -af volumedetect -f null -            # max_volume > 0 = cortado
ffmpeg -i OUT.mp4 -af "astats=metadata=1:reset=0" -f null - | grep -E "Peak level|Flat factor|Peak count"
# separar clipping do encoder × somatório: exportar WAV (PCM) e repetir —
# WAV não estoura + MP4 estoura → encoder; os dois estouram → somatório.
# tick: salto amostra-a-amostra na costura (ffmpeg -ss CORT-0.2 -t 0.4 -f f32le)
```

### VEREDITO S3
**"Tick" = costura sem de-click no export** (corte duro + `adelay` em ms +
`atrim` por frame de áudio) — o preview é amostra-exato com crossfade de
1,3 ms. **"Granulado" = somatório sem teto após o A2 num master sem
limiter** (divergência nova: preview satura em int16, export não), com os
degraus do `volume:eval=frame` como secundário.

---

## Resumo dos vereditos

1. **S1:** 1 frame preto em todo corte com `round3(fronteira) > fronteira`
   — `num()` de 3 casas desativa o `enable` do clipe de entrada e o `trim`
   mata o frame de saída → `eof_action=pass` sobre o fundo preto
   (reproduzido; ~1/3 dos cortes em 24/30/60 fps, 0 em 25 fps).
2. **S2:** tremida = quantização inteira do `overlay` (**2 px, p/ baixo**)
   na posição e na centragem do zoom, contra o preview em double na grade de
   tela; amostragem temporal é **igual** nos dois (refutada); rotação é fixa.
3. **S3:** tick = costura sem de-click/`adelay` em ms; granulado = somatório
   sem teto + nenhum limiter no master após A2 (preview tem teto em int16,
   export não).
