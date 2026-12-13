# Relatório — Interação VHS × Lainka × OFX

**Data:** 2026-12-13 · **Escopo:** `vhsEnabled` (NativeFx), campos
Lainka, `ofxFx`, passes de pré-render em `ExportDialog`, caminhos de
preview/Mesa
**Relaciona:** `Relatorio-Lainka-Texto-Exportacao.md` (cobertura),
IS-PRT-005 (Capstano)
**Registro de pedido:** estudo minucioso para verificar se o efeito VHS
pode ser anulado quando há Lainka ou OFX.

---

##0 · Pergunta

O efeito VHS pode ser anulado (cancelado/removido) pela presença de
Lainka ou OFX num clipe?

---

##1 · Pontos de aplicação

| Efeito | Preview | Bake (export principal) | Grafo ffmpeg | Mesa |
|---|---|---|---|---|
| **VHS** (`vhsEnabled`, NativeFx) | `PreviewEffects.cpp:375` (`NativeFx::applyClipFx`) | `LainkaRenderer.cpp:208` | **sem equivalente** (0 ocorrências no `buildCommand`) | não aplica — depende dos pixels já assados |
| **Lainka** (`lainka*`) | `PreviewReady:372`, `PreviewEffects:823`, `PreviewRender:406/824` | `LainkaRenderer.cpp:175` | fallback parcial (3 efeitos) | idem |
| **OFX** (`ofxFx`) | host OFX no preview | `OfxExportRenderer::renderAll` (parâmetros OFX sobre a mídia recebida) | não se aplica (pré-render) | idem |

Implementação única dos dois lados: `NativeFx::applyClipFx` e
`lainkaApplyFx` são as mesmas funções no preview e no bake.

---

##2 · Cenários de interação

| Cenário | Comportamento | Resultado |
|---|---|---|
| VHS + Lainka (mesmo clipe) | bake único aplica `lainkaApplyFx` (:175) e **depois** `applyClipFx` (:208) | **ambos presentes, aditivo** |
| VHS + OFX | passe LAINKA roda **primeiro** (linha372; `hasFx` dispara o bake mesmo sem `lainkaEnabled`) e assa o VHS; passe OFX (linha448) assa **por cima** dos pixels | **ambos presentes, encadeado** |
| VHS + Lainka + OFX | mesma cadeia: `original → tmp1 (VHS+Lainka) → tmp2 (+OFX)` | **todos presentes** |
| VHS sozinho | `NativeFx::hasFx` dispara o bake do passe LAINKA | presente |
| VHS em fila / unificar / banda sem bake | sem bake e sem equivalente ffmpeg | **perdido** (não anulado) |
| Bake falho para o clipe | cai no fallback; VHS sem equivalente | **perdido** |
| VHS dentro de composição Mesa (sem bake) | `MesaRenderer` não aplica efeitos | **perdido** |

**Dupla aplicação:** não ocorre — o passe OFX não chama
`applyClipFx`/`lainkaApplyFx` (grep negativo em `OfxExportRenderer.cpp`)
e o grafo ffmpeg não possui o efeito. O campo `vhsEnabled` permanece
após o bake, mas nada o reexecuta.

**Ordem de aplicação (paridade):** bake = lainka → native
(`:175` → `:208`); preview = idêntico — a intenção está declarada em
`NativeFx.h:30` ("flicker → particles … **depois do lainka**", dentro de
`applyBasicEffectsOn`). Ordem idêntica nos dois lados.

---

##3 · Resposta

1. **Anulação automática: NÃO existe.** Nenhum código escreve em
   `vhsEnabled` fora da interface (`ExpressWidget`), da persistência
   (`ClipAttrs`) e da leitura em `NativeFx`. Lainka e OFX não desligam,
   não removem e não sobrescrevem o VHS — apenas se somam a ele.
2. **Anulação manual: SIM** — o controle "VHS" no Express desliga o
   efeito a qualquer momento (antes do bake; o arquivo assado é que
   fica com/sem o efeito).
3. **"Anulação" por perda: SIM, nos caminhos sem bake** (fila,
   unificar, Mesa sem bake, bake falho) — isto é **perda de cobertura**,
   não anulação intencional; é o item de cobertura do
   `Relatorio-Lainka-Texto-Exportacao.md` (correção proposta: bake
   universal).
4. **Cenário inverso (VHS some com Lainka/OFX):** não confirmado como
   comportamento de código — o que existe é apenas a perda dos caminhos
   da linha3. Se observado no export principal, corresponderia a falha
   do bake (linha de log `LAINKA render error` / `Fallback LAINKA`).

---

##4 · Verificações pendentes

**Estado empírico (2026-12-13):**

- O VHS foi adicionado ao projeto `ink ama o linux.Blanc` na manhã de
  13/12 (primeiro backup com `vhsEnabled:true` = 08:44; projeto salvo
  08:59). **Não existe export posterior**: o arquivo
  `ink ama linux.mp4` (12/12, 19:44) antecede a adição e **não contém
  VHS** — o bake de ontem cobriu 9 clipes, 0 erros, e o `quadro1` saiu
  apenas com OFX (`ofx_c8a14af2.mov`).
- **Clipes com VHS no projeto atual — ambos com OSD ligado (texto na
  tela, assinatura detectável):**

  | Clipe | Janela | Parâmetros |
  |---|---|---|
  | `quadro1` (c8a14af2…) | 32,33 s → 36,20 s | tracking 55, dropout 56, OSD |
  | `e3c616a9…` | 914,10 s → 921,07 s | tracking 65, dropout 15, OSD |

- **Protocolo de prova (executar no próximo export):**
  1. Log: `LAINKA pré-renderizado: N clipe(s)` com N superior ao
     anterior e **zero** linhas `LAINKA render error`;
  2. Quadros: extrair frames das duas janelas do mp4 novo — presença do
     **texto do VHS OSD** e do grão/dropout ausentes da fonte = VHS
     exportado; ausência = investigar a linha4 da seção3.

Demais verificações:

- Confirmar com o log da exportação observada se houve falha de bake
  (`LAINKA render error for clip` — o `renderAll` registra por clipe e
  continua).
- Golden F4: clipe com VHS + Lainka + OFX — comparar preview × export
  quadro a quadro (ordem já idêntica por construção; validar
  numericamente).
- Cenário Mesa + VHS sem bake: entrar na matriz do
  `Relatorio-Lainka-Texto-Exportacao.md` (linha9) quando a correção do
  bake universal for implementada.

---

##5 · Conclusão

O VHS **não pode ser anulado por Lainka ou OFX** — os três efeitos são
aditivos, aplicados na mesma ordem nos dois lados, sem dupla aplicação.
A única anulação é manual (controle no Express). O que se confunde com
anulação é a **perda do efeito nos caminhos sem pré-render** — mesma
lacuna do estudo de cobertura do Lainka, com correção já proposta
(bake just-in-time no `buildCommand`).
