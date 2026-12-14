# Relatório/Plano: recriação do Reverb (profissional, estilo Vegas)

**Data:** 2026-12-08 · **Status:** ESTUDO CONCLUÍDO — decisão de caminho
pendente (A ou B). Nenhum código alterado.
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

---

##7. RETIRADO (2026-12-12) — base pra reestruturação segura

O caminho A (**ReverbConv** por convolução no preview + **afir** no
export) foi implementado em11/12 e **removido** em12/12 como precaução:
relatos de áudio com **engasgada e mudo** em clipes cortados durante o
teste de campo (raiz ainda não confirmada — suspeitas: custo/denormais
da convolução na thread de áudio e churn de reopen no conform).

**O que fica da implementação (recuperável em `fa1c7fd` + os hunks do
afir em `074f414`):**
- `ReverbConv` (overlap-save FFT1024/bloco512) — desenho validado por
  teste (cauda, determinismo);
- receita do export: `afir=dry/wet:irnorm=-1` (confirmada no fonte do
  ffmpeg) + escrita do IR em WAV float32;
- `ReverbIr.h` (gerador determinístico) segue no repo — é dele que a
  reestruturação parte.

**Requisitos da reestruturação (o "jeito Vegas"):**
1. DSP fora da thread de áudio OU orçamento rígido + **FTZ/DAZ** e
   floor anti-denormal (denormal = engasgada progressiva clássica);
2. diagnóstico antes: contadores de underrun/miss/open-fail por fonte;
3. parity preview×export mantida (o mesmo IR dos dois lados);
4. presets de sala (dropdown) junto na reescrita.

Estado atual: **Schroeder (preview) + aecho (export)** — o que rodava
estável antes de08/12.
