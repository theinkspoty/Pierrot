# Relatório — Animação na exportação: suavidade e congelamento do blur

**Data:** 2026-12-13 · **Escopo:** `kfValue`/`kfExpr` (interpolação),
`transition` (easing, blur), auditoria `eval=frame` em
`ProjectExporter.cpp`, timing de quadros do arquivo final
**Relaciona:** IS-PRT-001 §6 (semântica de tempo), IS-PRT-008
(Exportação), `Relatorio-Segmentacao-Plano.md`
**Registro de pedido:** (1) animações menos suaves no export que no
preview; (2) o efeito de blur congelou a animação.

---

##0 · Sintomas registrados

1. Animações do projeto aparecem menos suaves no arquivo exportado do
   que no preview.
2. Com o efeito de blur aplicado, a animação não ocorre — valor
   congelado.

---

##1 · Fato medido: o ritmo dos quadros não é a causa

`ffprobe` no arquivo exportado (`ink ama linux.mp4`,40 quadros
consecutivos): diferenças de `pts_time` **todas = 0,0333 s** —
cadência constante (CFR) perfeita. Descartado: ritmo irregular de
quadros, VFR e concatenação com deslocamento de tempo como origem da
impressão de suavidade inferior.

A causa está nos **valores animados**, não na cadência.

###1.1 · Diagnóstico prévio existente — S2 (quantização de2 px)

O relatório `Relatorio-Export-Sintomas.md` (SINTOMA2) já diagnosticou
com medição a principal perda de suavidade do export:

- As expressões de posição do `overlay` (`x`/`y`) e a centragem da
  escala são **quantizadas ao par de pixels pelo próprio ffmpeg**
  (medido: `11.2→10`, `11.7→10`, centragem `29,5→28`) — passo de **2 px
  por quadro**, enviesado para baixo;
- O preview compõe em **dupla precisão** no QPainter, na grade de tela;
- Amostragem temporal é idêntica nos dois (descartado); rotação usa
  canvas fixo (descartada); easings em12 retas = agravante de baixa
  magnitude.

**Veredito S2 registrado:** "tremida" = quantização inteira do
`overlay` (2 px, p/ baixo) na posição e na centragem da escala. Este
relatório complementa com a cobertura de interpolação (seção3) e com o
congelamento do blur (seção2).

---

##2 · Congelamento do blur — causa confirmada

**Blur é tipo de transição** (`Transition.h:28`: `dissolve, slide,
zoom, spin, blur, wipeleft…`) e o próprio framework declara a
limitação: *"Só entram aqui efeitos composáveis por alpha + transform +
**blur fixo**"* (`Transition.h:18`).

| Caminho | Comportamento | Evidência |
|---|---|---|
| Preview | `transState.blurBack = blurFraction(k)` avaliado **por tick**; raio inteiro por quadro = **rampa** de desfoque ao longo da janela | `PreviewRender.cpp:418-446` (`lround(blurBack * width)`) |
| Exportação | `boxblur=luma_radius=R` com **R constante** = `blurFraction(intensity)×W`, janela controlada só por `enable='between(t,…)'` | `ProjectExporter.cpp:721-745` |

Resultado: na exportação o desfoque **pula para o valor máximo e fica
constante** durante toda a janela da transição — sem progressão. No
preview a mesma transição progride. É o "congelamento" observado.

**Restrição técnica:** `boxblur` não avalia raio por quadro (sem
`eval`); qualquer expressão de raio seria congelada na inicialização —
a implementação atual contornou com raio fixo, o que trocou um defeito
por outro.

---

##3 · Suavidade — fidelidade da interpolação (preview × export)

`kfValue` (preview, `Project.h:171`) × `kfExpr` (export,
`ProjectExporterPriv.h:408`):

| Modo | Preview | Exportação | Fidelidade |
|---|---|---|---|
| `KfStep` | degrau | degrau (expressão) | Idêntica |
| `KfLinear` | linear | linear | Idêntica |
| `KfSmooth` (Catmull-Rom) | cúbica | expressão fechada | Idêntica |
| `KfBezier` | cúbica com handles | **amostrada em 12 segmentos lineares** | Aproximada |
| `KfElastic` / `KfBounce` / `KfBack` | easing exato | **amostrado em 12 segmentos** | Aproximada |
| Easing de transição | `transition::evaluate` | `easingExpr` — expressões fechadas (smoothstep `p²(3−2p)`, quadráticas) | Idêntica |

Notas:
- A amostragem em N=12 é declarada no código (*"reproduzindo o
  preview"*) e o desvio máximo de uma poligonal de12 segmentos sobre
  uma cúbica é da ordem de (curvatura/8·N²) — pequeno em curvas curtas,
  perceptível em curvas longas com overshoot.
- Fronteiras de keyframe usam arredondamento para fora
  (`numFloor3`/`numCeil3`, `Priv:423-431`) — defeito histórico de
  animação "resetando" por1 quadro já corrigido.

---

##4 · Auditoria `eval=frame`

Treze ocorrências em `ProjectExporter.cpp`: `overlay` (8 — deslocamento
e composição), `scale` animado (1), `rotate` (1), `volume` (2),
posicionamento de bandas (1).

**Filtros temporizados SEM avaliação por quadro (candidatos a valor
congelado):**

| Filtro | Uso | Situação |
|---|---|---|
| `boxblur` (raio da transição blur) | rampa de desfoque | **Confirmado congelado** (seção2) — reparo na fila (segmentado), pulado pelo dono |
| `eq=brightness='random…'` | flicker do fallback Lainka | **Confirmado congelado** (protocolo §6 executado2026-12-13: entrada preta + `if(lt(t,1),0,0.5)` → ambos os quadros pretos, `showinfo` mean Y=16 nos dois). Só existe no fallback — o **bake universal (item4 da lista de reparos)** o elimina renderizando o flicker corretamente |
| `crop` com `kfCrop` | recorte animado | **Confirmado POR QUADRO** (protocolo: fonte estática + `x='if(lt(n,15),0,32)'` → checksums diferentes entre quadros; `crop` não possui opção `eval` — reavalia sempre) — **sem defeito** |

---

##5 · Opções de solução

**P/ o blur da transição:**

| Opção | Descrição | Prós | Contras |
|---|---|---|---|
| **A. `boxblur` segmentado** | K filtros `boxblur` em série, cada um com `enable` de sua faixa de raio (K=5–10 degraus) | Simples; o preview já arredonda o raio a inteiro por quadro — equivalência visual alta | Degraus; K alto encadeia filtros (custo por quadro) |
| **B. Desfoque por escala** | downscale+upscale com escala animada (`scale eval=frame` já existe no grafo) | Rampa verdadeira, sem filtros novos | Qualidade gaussiana ≠ box; muda a aparência |
| **C. Bake da janela de transição** | pré-render da transição inteira | Fidelidade total | Pesado; mais um estado de arquivo |

**Recomendação:** A (segmentado), com K calibrado para igualar o
arredondamento inteiro do preview. Validar por comparação de quadros.

**P/ a suavidade geral:**
1. ~~Aplicar o protocolo da seção6~~ **executado em2026-12-13** (ver
   resultados na seção6);
2. ~~elevar N de12 para32~~ **aplicado** (`ProjectExporterPriv.h:481` —
   N=32; desvio medido:1,81% →0,27%);
3. ~~confirmar avaliação por quadro de `eq` e `crop`~~ **executado** —
   `crop` anima ✓ (sem defeito); `eq` congela ✓ (só no fallback —
   reparo = bake universal, item4 da lista de reparos).

---

##6 · Protocolo de verificação — EXECUTADO (2026-12-13)

| # | Teste | Resultado |
|---|---|---|
|1| Transição blur (raio por quadro) | adiado pelo dono (reparo na fila) |
|2| **Bezier/Elastic — desvio numérico** | medido em python: **N=12 →1,81%** da faixa (≈9 px em pan de500 px) · **N=32 →0,27%** → **N aplicado =32** (`ProjectExporterPriv.h:481`) |
|3| **`eq` flicker por quadro** | **CONGELADO** — entrada preta + `if(lt(t,1),0,0.5)`: quadros em0,5 s e1,5 s ambos pretos (`showinfo` mean Y=16 nos dois). Só no fallback → eliminado pelo bake universal (item4) |
|4| **`crop` animado por quadro** | **ANIMA** — fonte estática + `x='if(lt(n,15),0,32)'`: checksums diferentes entre quadros; `crop` sem opção `eval` = reavalia sempre. **Sem defeito** |
|5| Integração aos cenários do F4 | itens1–4 viram casos de teste no golden |

Método: ffmpeg8.1.4 do sandbox — fontes lavfi + `rawvideo`/`showinfo`
(sem decode h264 disponível no binário); cada afirmação acima tem saída
de comando registrada nesta sessão.

---

##7 · Relação com as demais pendências

- O F4 (teste dourado) absorve a seção6 como casos de teste.
- Congelamento do blur (seção2) é correção independente — pode entrar
  no mesmo ciclo de polimento do motor.
- Nenhuma alteração de código foi feita — este documento é
  levantamento.
