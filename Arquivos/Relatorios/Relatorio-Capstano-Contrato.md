# Contrato do Capstano — motor de render isolado

**Status:** 📝 especificação (código NÃO iniciado)
**Data:**2026-12-12
**Relação:** pré-requisito do 🔒 TRAVAR o render; derivado dos princípios
🎛️ *delicadeza de hardware* e 🔬 *derivar do físico*.

---

## 0 · Por que este documento existe e por que o código não começou

Ordem definida pelo dono:

```
consertar  →  isolar (Capstano)  →  travar  →  relatório (pós-alpha)
```

O código do Capstano **espera** a ordem4, porque a garantia central dele
("teto de buffer por construção") tem duas resoluções possíveis e ainda
não sabemos qual é:

- **resolução A:** basta `-filter_buffered_frames` com cap baixo → o
  Capstano só **adiciona a flag** ao plano de render;
- **resolução B:** o cap não basta (canvas de4,46× =52MB/frame) → o
  Capstano precisa **também** controlar a geometria do canvas.

Além disso: **não se refatora enquanto se diagnostica**. O Capstano mexe
nos3 runners — que é o caminho atualmente quebrado. Refatorar antes de
ter um export funcionando mistura as variáveis.

> Mesma lógica que adiou o relatório de estrutura pro pós-alpha:
> **não se congela alvo em movimento.**

---

## 1 · O que é

O **Capstano** é o componente dono da **velocidade e da tensão** da
renderização — a peça que falta no nosso transport (analogia: a haste +
rolo de pressão da mesa de fita).

Hoje essa responsabilidade está **diluída em3 lugares**:

| Runner | Arquivo | Faz hoje |
|---|---|---|
| ExportDialog | `src/ui/dialogs/ExportDialog.cpp` | start, erro, progresso, limpeza |
| Fila | `src/ui/dialogs/RenderQueueDialog.cpp` | start, erro, progresso, fila |
| Unificar | `src/ui/timeline/TimelineWidget.cpp` | start, erro, progresso (QEventLoop) |

Cada um com `QProcess` próprio, tratamento de erro próprio e **parse de
progresso duplicado** (`ExportDialog:512` e `RenderQueueDialog:279`
fazem a mesma checagem `time=` + `frame=`).

---

## 2 · Contrato de interface

```
entrada:   RenderJob { projeto, ExportSettings, faixa? }
saída:     eventos (sinais Qt)
```

**Eventos:**

| Evento | Payload | Quando |
|---|---|---|
| `progresso` | frame, tempo, %, velocidade | a cada atualização do ffmpeg |
| **`tensao`** | profundidade da fila, RSS, estágio | periódico — **é o braço de tensão** |
| `aviso` | mensagem + severidade | ex.: fila perto do teto |
| `concluido` | caminho do arquivo, duração | exit0 + arquivo >0 bytes |
| `falhou` | código, mensagem, **se foi parada controlada** | qualquer fim não-zero |

**Métodos:** `preparar(job)` → plano · `iniciar()` · `parar()` (controlada).

---

## 3 · Garantias (as4 regras do princípio 🎛️, viradas em obrigação)

1. **Nenhum estágio com buffer ilimitado.**
   → o plano de render **nunca** sai sem teto declarado. Hoje: a flag
   `-filter_buffered_frames`. Amanhã: o que a ordem4 determinar.

2. **Tensão é sinal de velocidade, não de falha.**
   → `tensao` é emitido sempre; consumidores podem **reduzir** a taxa.
   Emitir o evento não significa erro.

3. **Parada controlada > OOM kill.**
   → watchdog embutido (padrão já validado: mata a ~8GB e reporta
   `falhou { controlada: true }`). **Prova:** o teste F1 da ordem3 foi
   morto pelo watchdog (`watchdog_kill=yes`) em vez de estourar a máquina.

4. **Controle de admissão.**
   → `preparar()` **recusa** o job (erro claro, sem rodar) se:
   - o graph excede o limite por argumento e não há mecanismo disponível;
   - a memória estimada não cabe no orçamento declarado;
   - o ffmpeg não suporta a sintaxe necessária.

---

## 4 · Escopo (os6 itens, expandidos)

- [ ] **1 · Plano com teto por construção** — `preparar()` produz o
      comando **já limitado**; nenhum caminho de código monta comando sem
      teto declarado.
- [ ] **2 · Único dono do `QProcess`** — os3 runners passam a ser
      **clientes** do Capstano; nenhum deles chama `start("ffmpeg")`.
- [ ] **3 · Eventos** — os5 sinais da seção2; remover o parse duplicado
      de progresso.
- [ ] **4 · Admissão** — seção3 item4.
- [ ] **5 · Parada controlada** — watchdog interno (hoje só nos testes).
- [ ] **6 · Progresso único** — uma implementação só, consumida pelos3.

**Fora de escopo (explicitamente):**
- não é um renderer novo — continua sendo **ffmpeg via subprocesso**;
- não mexe no preview (o preview é caminho separado, já é "pull");
- não altera o `ProjectExporter::buildCommand` além do que a ordem4
  determinar (o **cálculo** do graph continua lá; o Capstano só garante
  limites e vida útil).

---

## 5 · Critério de pronto (definition of done)

**F1 (isolamento) — concluído em2026-12-12:**

- [x] **um** ponto faz `start("ffmpeg")` **para exportar** — eram**3**
      (`ExportDialog`, `RenderQueueDialog`, `TimelineWidget`), agora é o
      **Capstano**;
  - *fora do escopo, por natureza diferente:* `HwEncode.h` (probes
    síncronos `-encoders`/`-filters`, com cache `static`) e
    `PreRenderSession` (pipe — escreve frames RGBA no stdin do ffmpeg,
    streaming bidirecional; Capstano é "dispara e escuta");
- [x] nenhum runner tem `QProcess` próprio de export;
- [x] o parse de progresso existe **uma** vez (estava duplicado em
      `ExportDialog:512` e `RenderQueueDialog:279`);
- [x] parada controlada embutida (watchdog de8 GB, `controlada=true`);
- [x] teste do caminho de falha do Capstano
      (`capstanoNaoIniciaSemBinario` — determinístico, sem rodar ffmpeg);

**Ainda falta (F2/F4):**

- [ ] golden test do `buildCommand` provando o **teto declarado**;
- [ ] watchdog disparando **em teste** (o caminho de sucesso);
- [ ] **export do projeto grande completa** com arquivo >0 bytes;
- [ ] ctest verde.

---

## 6 · O que falta saber (bloqueia o código)

| Pergunta | Quem responde |
|---|---|
| O teto basta como flag, ou precisa do canvas? | **ordem4** (`ordem-debug-memoria-4.md`) |
| Qual cap é estável sem deadlock? | ordem4 (G1/G2/G3) |
| O `Cannot allocate memory` é artefato de teste encavalado ou real? | ordem4 (regra de recuperação) |

**Enquanto isso respondem:** este documento. Não se escreve código do
Capstano antes.

---

## 7 · Sequência completa

```
ordem4 (cap)  →  validar export grande  →  CODAR CAPSTANO
                                              ↓
                                     golden test + travar
                                              ↓
                                relatório de estrutura (pós-alpha)
```

---

## 8 · Referências internas

- Princípio 🎛️ delicadeza de hardware — `Arquivos/Ideias-usuario.md`
- Princípio 🔬 derivar do físico — idem
- 🔒 TRAVAR o render — idem
- Diagnóstico do vazamento — idem (bloco 🐛)
- Relatório Kdenlive (pull vs push) — `Arquivos/Relatorios/Relatorio-Kdenlive-Renderizacao.md`
- Medições: `~/Pierrot-medicoes/relatorios/mem-*.{meta,curve.csv}`
