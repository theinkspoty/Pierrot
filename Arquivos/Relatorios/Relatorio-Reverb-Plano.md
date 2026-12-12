# Relatório/Plano: recriação do Reverb (profissional, estilo Vegas)

**Data:** 2026-12-08 · **Status:** **CAMINHO A IMPLEMENTADO (2026-12-11)** —
preview por convolução + export via `afir` com o mesmo IR; aguardando build de
validação. Caminho B (bake) segue em pé como evolução futura.
**Pedido:** "recriar o reverb de um jeito melhor e profissional — está cru e
não funciona como no Vegas".

---

##1. Estado atual (o porquê de "cru")

### Preview — `SimpleReverb` (`AudioFxDsp.h:97-117`)
- Schroeder **MONO**:4 comb com delays FIXOS (1557/1617/1491/1422 amostras)
  + 2 allpass (225/556, coef0,5 fixo);
- `reverbSize` acopla feedback **e** damping numa só curva
  (`fb=0.60+0.28*size`, `damp=0.40−0.25*size`) — sem controle separado;
- entrada = soma mono `0.5*(l+r)` → **wet idêntico L/R = zero estéreo**;
- sample rate fixo 48k (delays em amostras);
- **cauda cortada** no fim do clipe (só `[i0,i1)` vaza pro barramento);
- **BUG**: FX de faixa `m_trackFx.clear()` a cada `updateSources()`
  (`AudioMixer.h:122-124`) = chamado por tick → **estado do reverb de faixa
  zerado todo frame** (cauda nunca acumula).

### Export — `aecho` (`ProjectExporter.cpp:1363-1366`, faixa `:1438`)
- 3 taps **fixos 50/100/180 ms**, feedforward **sem feedback**;
- `size` → só o ganho dos taps (`sc=0.6+0.4*size`);
- dry/wet por asplit+amix `normalize=0` (isso é IGUAL ao preview ✓);
- **cauda cortada** (`amix duration=first` + `atrim`).

### UI
- Só2 sliders: **Mix (úmido)** e **Tamanho da sala** (ExpressWidget:748-750,
  TrackAudioFxDialog:90-92); `AudioEffectsDialog` do clipe **nem tem**
  reverb; **nenhum preset de áudio** existe no projeto.

### Divergências estruturais (além do som)
| | Preview | Export |
|---|---|---|
| Algoritmo | Schroeder c/ feedback | aecho3 taps s/ feedback |
| `size` mapeia | fb+damp | ganho dos taps |
| Ordem (clipe) | EQ→invert→denoise→AGC→**reverb** | denoise→EQ→pan→loudnorm→invert→**reverb** |
| Ordem (faixa) | reverb **antes** dos EQs de faixa | **depois** |
| Ganho×FX | FX→ganho | ganho→FX |
| Rust | `SimpleReverb` duplicado idêntico em `src/rust/…/lib.rs:544-583` | — |

### Ativos técnicos (fatos)
- **FFT própria radix-2** em `AudioFxDsp.h:120-165` (usada pelo denoise) ✓;
- **NENHUM** infra de IR/afir (grep zero); **NENHUM** pré-render de áudio
  (PreRenderSession é só vídeo); **NENHUM** preset de áudio;
- Testes: `tst_audiofx_dsp` tem6 casos, **nenhum de reverb**;
- Nenhuma melhoria de reverb desde **ago/2026**.

---

##2. Caminhos

### A — Convolução com IR (RECOMENDADA)
- **IR gerado proceduralmente** (early reflections + ruído com decaimento
  exponencial, estéreo decorrelacionado), parametrizado por
  (RT60 ← `reverbSize`, damping, predelay, densidade) → **presets**
  (sala pequena/grande, concert hall, igreja, placa, caverna, porta);
- **Preview**: convolução particionada em C++ usando a **FFT própria**
  (overlap-save, bloco512/1024) — paridade POR CONSTRUÇÃO;
- **Export**: **`afir=ir=<arquivo>`** com o MESMO IR (gerado em temp no
  build do graph) + dry/wet com o padrão asplit/amix já existente;
- **Correções embutidas**: estéreo de verdade (IR L/R decorrelacionado),
  `size` com o MESMO mapeamento nos dois lados, ordem da cadeia unificada,
  **cauda**: v1 mantém corte (paridade), v2 estende os dois lados (`apad`
  no export + frames de cauda no preview);
- Custo: implementação de convolution + gerador de IR + `afir` + testes;
  CPU: IR de1–3 s é tranquilo nos dois lados.

### B — Bake de áudio ("Lainka pra áudio")
- Export renderiza clipe/faixa pelo **nosso DSP** → WAV temporário → graph
  usa o WAV; preview usa o mesmo DSP → **paridade bit-a-bit de TODOS os
  FX** (denoise, AGC, reverb, EQ — mata #11/#12/#15 de uma vez);
- Custo: arquitetura nova (offsets, envelopes, automação, disco, faixas
  sobrepostas), cauda só se renderizar com folga;
- Risco: maior superfície de quebra; mais lento pra exportar.

### C — Só afinar Schroeder/aecho → descartado (continua cru).

##3. Recomendação

**A (convolução + presets)** — qualidade profissional real, paridade por
construção, e os bugs estruturais (estéreo, size, ordem, reset por tick)
entram como correções do mesmo pacote. **B** fica como evolução futura se
quiser paridade TOTAL dos outros FX.

##4. Escopo do pacote A (ordem)

1. **Gerador de IR** (C++: early taps + decaimento estéreo, presets);
2. **Convolution no preview** (particionada, FFT própria) substituindo
   `SimpleReverb` + **sincronizar o Rust** (`lib.rs:544-583`) ou desligar o
   caminho Rust do reverb;
3. **Export `afir`** (gera IR em temp, emite filtro, mantém asplit/amix);
4. **Fixes estruturais**: estado do reverb de faixa não zerar por tick
   (`AudioMixer.h:122-124`), ordem da cadeia unificada (decidir: reverb
   último dos dois lados), `size` com mapeamento único;
5. **UI**: presets de reverb (dropdown) mantendo Mix+Tamanho;
   `AudioEffectsDialog` do clipe ganha reverb;
6. **Testes**: `tst_audiofx_dsp` (impulso→IR, decaimento, mix exato) +
   teste de paridade (mesmo IR: DSP × afir ≈ igual em RMS) + snapshot do
   graph no `tst_exporter`.

##5. Riscos/decisões

- IR por preset × slider único (compatibilidade com `reverbSize` existente:
  size → RT60; presets ajustam os demais);
- Cauda cortada (v1 mantém; v2 estende — pedido futuro "cauda natural");
- CPU preview (particionada é barata; medir);
- Rust: atualizar os dois lados ou remover o caminho Rust do reverb.

##6. Implementação do caminho A (2026-12-11)

**Entregue:**
- **Preview**: `ReverbConv` (aninhada em `AudioFxDsp.h`) — overlap-save
  uniforme (FFT1024/bloco512) com a FFT radix-2 própria; IR por canal
  (seeds1/2 = estéreo decorrelacionado) via `ReverbIr::generateFor`;
  `configure()` com guarda de hash (regenera só na troca de `reverbSize`);
  dry/wet **linear** aplicado DEPOIS da cadeia (ordem: eq→denoise→AGC→
  reverb, idêntica à anterior). Substitui o `SimpleReverb` (Schroeder).
- **Export**: IR gerado pela MESMA função → WAV float32 estéreo em
  `$TMP/pierrot-ir/ir_<rate>_<size>.wav` (reutilizável) → input `-i`
  extra → **`[cur][ir:a]afir=dry=<1−mix>:wet=<mix>:irnorm=-1`**.
  `irnorm=-1` = sem normalização do ffmpeg (IR cru, energia unitária —
  confirmado no fonte do afir: `ir_gain()` devolve1 quando `ir_norm<0`);
  `gtype` é deprecated e nem é consultado. Um IR por tamanho de sala
  distinto (cache `size×100 → índice`), clipe e faixa.
- **Teste**: `tst_audiofx_dsp::reverbConvTailAndDeterminism` (mix=0 =
  passthrough; impulso → cauda >0; reset → idêntico).

**Desvios/pendências:**
- O plano previa manter `asplit/amix`; usei o `dry/wet` **nativo do afir**
  (fórmula idêntica à do preview, graph mais limpo).
- **Presets (dropdown dos7 perfis) NÃO na UI ainda** — v1 usa
  `defaultPreset()` ("Sala") + slider Tamanho (size→RT60). Trocar de
  preset = adicionar campo `reverbPreset` (serialização + diálogos).
- **Rust**: `PIERROT_ENABLE_RUST=OFF` (padrão) → preview roda o C++
  (ReverbConv ativo). Se ligar o Rust, o reverb de lá continua Schroeder
  (port pendente: `lib.rs:544-583`) — documentado como dívida.
- **LS (Reverb EX par do agente)** segue plate-preview × aecho-export
  (divergência própria, anotada aqui).
- Paridade DSP×afir em RMS e snapshot do graph no `tst_exporter`: futuros.
- **CPU**: IR de RT60 até3s =281 partições ×2 canais — medir no preview
  (particionada é O(L) por bloco; se engasgar, capar RT60 ou otimizar).
