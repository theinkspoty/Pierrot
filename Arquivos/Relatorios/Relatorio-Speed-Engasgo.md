# Relatório: auditoria de velocidade (speed up / slow motion) — engasgos

**Data:** 2026-12-08 · **Status:** AUDITORIA CONCLUÍDA · **P1 corrigido**
(este ciclo), V1/V2/P4 pendentes. Nenhum outro código alterado.
**Relato:** "verificar se clipes com velocidade aumentada/diminuída podem
sofrer engasgo ou bugs; se tiver, arrumar".

---

##1. BUGS de engasgo (arrumar)

### P1 — ALTA · preview ÁUDIO speed≠1: avança sobre o vazio (CORRIGIDO ✅)
- `AudioMixer.h` ramo speed≠1: `winBuf` zerado, `(void)readFrames(...)` —
  **retorno (avail) ignorado** — e `readFrame += llround(prod*step)`
  **avançava inteiro mesmo sem dados**;
- Consequência: silêncio no meio do clipe NAQUELE chunk **E** a mídia entre
  `avail` e o pedido **pulada permanentemente** (o próximo pedido parte do
  ponteiro já avançado — nunca é retentada) = dropout/perda de trecho em
  slow/fast motion;
- O caminho speed==1 é autorretativo (`readFrame += avail` — "espera, não
  avança sobre o vazio"); o speed≠1 não era;
- Gatilhos: play/seek antes do worker cobrir, rajadas de decode < consumo
  (sessão do worker limitada a3,5 s — `AudioConformCache.cpp:251`), lacuna
  de decode/EOF;
- **Fix**: `wc` por `avail` (slots não cobertos = silêncio), `break` quando
  `rel >= avail`, e `readFrame` avança **só o consumido** (parcial →
  `avail`; completo → `llround(prod*step)`) — conteúdo **atrasado**, nunca
  pulado (mesmo contrato do caminho1×);
- **Teste**: `tst_audiomixer::speedPathNeverSkipsMedia` — speed2, conform
  frio com150 frames, plantar o resto, chunk1 deve partir da mídia150
  (≈20150); com o bug partia da512 (≈20512).

### V1 — ALTA · preview VÍDEO: prefetch com passo em domínio errado (PENDENTE)
- `FrameWorker.h:131-136` `step = dt = 1/fps` (domínio do PROJETO) — com
  speed≠1 o próximo `srcT` real avança `speed/fps` (`PreviewFrames.cpp:192`);
- speed>~1,5: o frame pronto é **rejeitado todo tick** (`:143-150`
  `|m_readyT − t| ≤ step*0.5`) → **1 decode útil +1 desperdiçado
  serializado na frente** (worker é serial) → dobro de trabalho → frame
  atrasado/segurado = **vídeo engasgando em aceleração**;
- speed<1: aceita frame "do futuro"0,5 frame adiantado → cadência inicial
  torta;
- Mesmo passo errado em `PreviewFrames.cpp:535` (`requestFrame(srcT+1/fps)`)
  e `PreviewReady.cpp:621`;
- **Fix (planejado)**: passo/tolerância de prefetch em domínio de FONTE
  (`dt × clipSpeedAt(t)`).

### V2 — MÉDIA · tolerância usa speed base, não kfSpeed (PENDENTE)
- `PreviewFrames.cpp:442-445`: `tol = frameDur*1.5*max(1,|clip->speed|)` —
  com envelope (velocidade instantânea4×, base1×) o prefetch é rejeitado →
  "CORTE sem prefetch" (`:488-496`) → **stall de1–2 frames na virada de
  clipe durante rampas**;
- **Fix**: usar `clipSpeedAt(t)` (instantânea, inclui kfSpeed).

### P4/E1 — BAIXA · clamp de speed divergente (PENDENTE)
- Preview: âncora usa `w.speed` **sem clamp** (`AudioMixer.h:135-137`), o
  passo usa `qBound(0.01,step,8.0)` (`:447`); UI de rateStretch não limita
  o teto (`TimelineWidget.cpp:1640`, `TimelineCommands.cpp:617` só
  `max(0.1,…)`);
- Export: vídeo `/speed` ilimitado (`ProjectExporter.cpp:613`) × áudio
  `atempoChain` clamp `[0.1,8]` (`:1217` + `ProjectExporterPriv.h:605`) →
  **A/V desync no export para speed>8**;
- **Fix**: `qBound(0.1, speed, 8.0)` nas fontes de edição (UI/commands) —
  aí nada excede8 em lugar nenhum.

##2. O que está SÓLIDO (não mexer)

- **Export áudio**: `atempoChain` decompõe em estágios[0,5–2] corretamente
  (`ProjectExporterPriv.h:602-613`); `asetpts=PTS-STARTPTS` ANTES do
  atempo (`:1234-1237`) evita o dropout clássico; `-ss in -t dur*speed` +
  atempo → duração bate; `adelay`/gate/fades em tempo de timeline corretos;
- **Export vídeo** (sem envelope): `setpts=(PTS-STARTPTS)/speed+pos` bate
  com o preview; **com envelope**: pré-render `renderVelocitySequence` usa o
  MESMO `clipSrcTime` do preview (paridade ✓) — ressalva: frame nulo pula
  sem recontar (`ProjectExporterPriv.h:220`);
- **De-click no caminho speed**: tail gravado após interpolação+FX →
  costura funciona igual nos dois caminhos (não é bug).

##3. DIVERGÊNCIAS registradas (não são engasgo)

- **K1**: `kfSpeed` ignorado no ÁUDIO nos DOIS lados (`AudioMixer.cpp:120,209`
  e `ProjectExporter.cpp:1217` usam `c->speed` constante) → durante rampa
  áudio corre em velocidade base e vídeo na integral → **A/V dessincroniza
  (relato em Relatorio-Audio.md:121-126, ROADMAP:51)** — paridade mantida
  entre si, mas os dois erram juntos; UI: `VelocityEditorWidget:748-756`
  (`applyBaseSpeed` some com o envelope — confusão de UX);
- P4 piso0,01×0,1; de-click só-preview; método distinto
  interpolação×atempo (Paridade.md:79 "IGUAL").

##4. Comandos de confirmação empírica

```bash
# atempoChain nos extremos (espelho do export):
ffmpeg -f lavfi -i "sine=f=440:d=4" -af "atempo=0.5,atempo=0.5,atempo=0.5,atempo=0.8" -f null -
ffmpeg -f lavfi -i "sine=f=440:d=4" -af "atempo=2,atempo=2,atempo=2" -f null -
# V1 no preview: PIERROT_PLAY_DEBUG=1 → se todo tick loga "dec" (nunca "ready") em speed2×, confirmado;
# P1 no preview: play imediatamente após seek em clipe4× → conferir se trecho do meio falta;
# P4/E1: clipe12× → ffprobe duração de áudio vs vídeo no export.
```
