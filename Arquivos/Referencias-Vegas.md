# Mapeamento: referências do Vegas → Pierrot

**Data:** 2026-12-09 · **Fonte:** `~/Pierrot-medicoes/referencias-vegas/`
(9 arquivos;3 inúteis:2 fotos de licença +1 meme — descartar quando quiser)
**Alimenta:** Ideias #16 (aparência v0.9) e novas ideias funcionais.

---

##1. Inventário das referências

| Arquivo | Conteúdo | Valor |
|---|---|---|
| `ss_5b2a7f….jpg` | Vegas Pro23 — UI completa (Explorer + preview + timeline + transport + master meter) | ⭐⭐⭐ |
| `ss_9feff4….jpg` | **Timeline em close**: keyframes, curvas de automação, waveforms coloridas, filmstrips, badges fx | ⭐⭐⭐⭐ (o mais rico) |
| `ss_a0773b….jpg` | Mixing Console (faders/meters) + timeline com curvas sobre waveform + transport | ⭐⭐⭐ |
| `Frame_491400_23.webp` | Color grading:4 rodas + RGB Parade + painel Event FX com abas | ⭐⭐ |
| `vcs-vegas-pro-whats-new…webp` | Explorer (tree + grid de thumbnails) | ⭐⭐ |
| `5d465b61…_600.webp` | Waveform scope + rodas + curvas HSL/RGB com pontos | ⭐⭐ |
| `01_timeline_astronaut.webp` | meme | ✗ |
| `D_NQ_NP_*` (×2) | fotos de licença (produto) | ✗ |

##2. O que o Vegas faz (observado) → estado no Pierrot

### Timeline & keyframes (`ss_9feff` — o coração)
1. **Keyframes em LOSANGOS coloridos POR PROPRIEDADE** (laranja, azul,
   verde, roxo, ciano), em **lanes separadas dentro da faixa** — dá pra
   ver de relance quantas propriedades animam. *Pierrot: temos keyframes
   (losango?) por envelope — falta a cor por propriedade e as lanes.*
2. **Curva de automação desenhada NA FAIXA** (vermelha/verde, Bézier, com
   pontos arrastáveis em cima do waveform) — editar sem abrir dock.
   *Pierrot: envelopes existem na faixa (kfVolume/kfPan) + GraphEditor em
   dock — falta a curva contínua com arraste direto na faixa.*
3. **Waveform COLORIDA pela faixa** (azul/verde/laranja) com clip por cima.
   *Pierrot: waveform existe (cache de picos) — verificar se tinge com a
   cor da faixa.*
4. **Badges `fx` e `⋯` no canto de CADA clipe** (abre efeitos/propriedades
   dali). *Pierrot: efeitos só pelo menu/painel — sem badge no clipe.*
5. **Filmstrip (miniaturas) dentro do clipe de vídeo** ✓ estilo Vegas —
   *verificar se o Pierrot desenha filmstrip ou só bloco sólido.*
6. Transição = bloco com borda própria visível no corte.

### Cabeçalho de faixa (`ss_5b2a`, `ss_a077`)
7. Nº/color-chip + **nome inline** + **controles NO header**: `Level %`,
   `Vol dB`, `Pan` (label+valor), botões **fx, M, S, T** (touch), ícone de
   automação. *Pierrot: header tem M/S/fx? — mapear e igualar a densidade.*
8. **Rate (speed) slider no rodapé do timeline** (`Rate: 1,00`) — ajuste de
   velocidade global/clip direto na barra. *Pierrot: rateStretch por
   arraste; falta o controle visível.*

### Transport & medidores
9. Barra de transporte **embaixo** com dezenas de ícones (record, snap,
   ripple, preview quality…) + timecode grande à esquerda + timecode de
   saída à direita.
10. **Master meter à direita do preview** com escala dB ✓ (temos mixer;
    verificar o dock do master).

### Mixing Console (`ss_a077`)
11. Fader por faixa com **meter de pico integrado** no fader, valores dB
    numéricos embaixo, M/S/fx por strip. *Pierrot: MixerWidget existe —
    comparar densidade.*

### Color (`Frame_491400`, `5d465b61`)
12. **4 rodas** (Lift/Gamma/Gain/Offset) + **RGB Parade/curvas** em dock
    inferior com abas (Input LUT / Color Wheels / RL Color / Utilities).
    *Pierrot: ColorDock com rodas + ScopeWidget — layout por abas.*

### Explorer (`vcs-…`)
13. Tree de pastas à esquerda + grid de thumbnails GRANDES com nome
    embaixo ✓ (nossa MediaPool já tem grid — comparar tamanhos/spacing).

##3. Prioridade sugerida

- **Funcional primeiro** (viram ideias novas): #4 badge `fx` no clipe,
  #2 curva de automação arrastável na faixa, #1 lanes coloridas por
  propriedade, #3 waveform tingido;
- **Aparência (v0.9/#16)**: densidade do header (#7), barra de transporte
  (#9), tipografia/spacing — medir dos prints na hora do passe.
