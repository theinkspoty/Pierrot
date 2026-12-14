# Relatório S4 — Piscada em cortes com clipe superior

**Data:** 2026-12-13 · **Escopo:** ordenação de empilhamento em
`buildCommand`, janelas temporais (`enable`, `fade`, `trim`), seleção
de quadro no corte do preview
**Relaciona:** `Relatorio-Export-Sintomas.md` (S1 corrigido, S2, S3),
IS-PRT-008 (Exportação), IS-PRT-007 (Pré-visualização)
**Registro de pedido:** alguns cortes piscam no preview ou na
renderização quando há outro clipe por cima, com ou sem animação de
keyframes; garantir que atravessar um corte nunca pisque, em qualquer
cenário.

---

##0 · Sintoma registrado

Ao atravessar o limite de um clipe (corte), ocorre uma ou poucas
variações anômalas de um quadro — preto, sumiço de camada ou conteúdo
errado — presente no preview ou no arquivo exportado, com ou sem
keyframes no clipe.

---

##1 · Contexto: a família de sintomas

| Sintoma | Estado | Registro |
|---|---|---|
| S1 — frame preto a cada corte | **Corrigido** — `numFloor3`/`numCeil3` em7 janelas (bandas e overlays) | `Relatorio-Export-Sintomas.md`, teste `videoCutWindowRoundsOutward` |
| S2 — animação tremida | Diagnosticado — quantização de2 px do `overlay` | `Relatorio-Export-Sintomas.md` |
| S3 — tick/granulado de áudio | Diagnosticado — costura sem de-click | `Relatorio-Export-Sintomas.md` |
| **S4 — piscada com clipe superior** | **Este documento** | levantamento |

---

##2 · Mecanismos mapeados — exportação

### M1 · Ordenação por posição ≠ ordem de faixa (candidato principal)

`buildCommand` ordena as camadas com
`stable_sort(vclips … vclipPos(a) < vclipPos(b))`
(`ProjectExporter.cpp:216-219`) — chave é **apenas a posição**
(`vclipPos`, `ProjectExporterPriv.h:80`). `VideoClipRef` não possui
campo de faixa (`Priv:55-70`).

Consequência:

- Clipes com **mesma posição**: `stable` preserva a ordem de construção
  (que segue a ordem das faixas) — empilhamento **correto**;
- Clipes com **posições diferentes** e sobreposição entre faixas: a
  camada de **posição maior é desenhada depois = fica por cima**,
  independentemente da faixa.

Constelação de falha (exemplo): faixa superior (título) `[0,4)`,
faixa inferior `[2,10)` — no export, a faixa inferior cobre o título de
2 a4; o preview (ordem de faixa) mostra o título. No **corte** da faixa
inferior em T, enquanto a faixa superior ainda está ativa com posição
menor, a camada nova salta **por cima** da superior na cadeia — a
superior some por instantes = **pisca exatamente na passagem do corte**.
Independente de keyframes (a chave de ordenação não os usa).

Bandas do Mesa entram no mesmo sort com `bandPos` (`Priv:66-70`) — a
mesma classe vale para banda × clipe.

### M2 · Janelas temporais ainda sem arredondamento para fora

| Janela | Local | Arredondamento | Impacto |
|---|---|---|---|
| `enable` de transição blur | `ProjectExporter.cpp:736` | `num()` (3 casas) | até0,5 ms — abaixo de1 frame; baixo |
| Gates de áudio (`between`) | `:1287` | `num()` em ms | costura de áudio — ver S3 |
| `fade` de transição (`st`/`d`) | `:977-993` | `num()` | rampa suave;0,5 ms imperceptível |
| `enable` de clipe e banda | `:594-610`, `:1178-1212` | **`numFloor3`/`numCeil3`** ✓ | corrigido (S1) |
| `-t`/`trim` de entrada | `:455-516` | `num()` | ±0,5 ms <1 frame — dentro do aceitável |

### M3 · EOF do clipe de saída

Cobre o quadro da fronteira com `eof_action=pass`; o S1 garantiu que a
janela do clipe de entrada **inclua** o quadro do corte (piso no início,
teto no fim) — enquanto as duas janelas se sobrepõem e a camada
inferior é corretamente ordenada (M1), não há frame sem camada.

---

##3 · Mecanismos mapeados — preview

### M4 · Pagamento de decode no tick do corte (sem hold)

Diagnóstico registrado no próprio código (`PreviewFrames.cpp:429-536`):
na troca de clipe no corte, o quadro do clipe novo pode não estar pronto
no tick — **medido:12 de30 cortes** pagaram decode no próprio tick,
exibindo o estado anterior até o frame chegar. Existe tolerância de1,5
frame no consumo do prefetch (`:436`) mas **não há política de hold**
(grep por hold/último frame: nenhuma ocorrência).

Resultado possível: um tick com quadro antigo, atrasado ou em branco
na fronteira.

### M5 · Rasterização inteira no preview

Sem `SmoothPixmapTransform` (S2, hipótese e) — não é piscada, mas
participa da percepção de suavidade.

---

##4 · Matriz de cenários × mecanismo

| Cenário | Preview | Export |
|---|---|---|
| Corte, sem clip superior, sem keyframes | M4 (tick de decode) | S1 corrigido ✓ |
| Corte, **com clip superior** (pos. menor), sem keyframes | M4 | **M1** — inversão de empilhamento |
| Corte com keyframes na borda | M4 + classe de keyframe (rede: teste `keyframeBoundaryRoundsOutwardClass`) | S1 + borda de keyframe (rede ✓); M1 independente de keyframes |
| Corte sob transição blur | — | M2 (janela `num()`) + congelamento do blur (`Relatorio-Animacao-Exportacao.md` §2) |
| Corte em fps24/30/60 ×25 | M4 | S1 corrigido (25 fps nunca teve defeito) |

---

##5 · Garantia proposta — políticas

**G1 · Ordenação composta (faixa, posição).**
Adicionar campo de faixa a `VideoClipRef` (disponível no laço de
construção, que já percorre `project.videoTracks`); trocar o comparador
por `(faixa, posição)` — faixa superior sempre por cima; dentro da
mesma faixa, a ordem por posição mantém a regra de transição (entra por
cima do sai). Bandas usam o `z` já calculado no Passo 1. Corresponde
exatamente à semântica do preview.

**G2 · Arredondamento para fora em toda janela temporal.**
Auditoria e migração: transição blur (`:736`) → `numFloor3`/`numCeil3`;
definir política para gates de áudio (ms, S3) e `fade` (rampa). Nenhuma
janela de vídeo pode usar `num()` puro em limite.

**G3 · Hold no preview.**
Política: no tick do corte, servir o **último quadro válido** do clipe
anterior até o quadro do clipe novo estar pronto — nunca preto, nunca
quadro de outro clipe. Implementação em `PreviewFrames` (manter o último
quadro servido por clip e trocar somente quando o novo chegar).

**G4 · Testes de fronteira (rede).**
- Unitário: ordenação — constelação título `[0,4)` sobre conteúdo
  `[2,10)` deve ordenar título depois; empate por faixa preservado;
- Golden F4: cenários da seção4 renderizados e comparados quadro a
  quadro com o preview;
- Reprodução do M1 antes da correção (protocolo da seção6) para
  provar a causa antes de alterar.

---

##6 · Protocolo de verificação (executar antes de alterar)

1. **Provar M1:** projeto mínimo — faixa0: clipe `[2,10)`; faixa1:
   clipe `[0,4)`; exportar; inspecionar a ordem dos `overlay` e seus
   `enable` no comando — esperado (defeituoso): o clipe da faixa0
   aparece DEPOIS do da faixa1. Comparar o quadro t=3 com o preview.
2. **Provar M4:** corte com clipe superior ativo; observar o log de
   diagnóstico de corte do preview (`PreviewFrames`) e o quadro exibido
   no tick.
3. Reaproveitar o harness de reprodução do `Relatorio-Export-Sintomas.md`.

---

##7 · Plano

| Etapa | Ação | Dependência |
|---|---|---|
| 1 | Reprodução e prova de M1 (protocolo6.1) | nenhuma |
| 2 | G1 — ordenação (faixa, posição) + teste unitário | etapa1 |
| 3 | G2 — auditoria floor/ceil das janelas | nenhuma |
| 4 | G3 — hold no preview | etapa2 (para comparar) |
| 5 | G4 — cenários no golden F4 | etapa2-4 |

Nenhuma alteração de código foi feita — este documento é levantamento.
