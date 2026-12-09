# Relatório: Ctrl+Z desfazendo2 ações — diagnóstico

**Data:** 2026-12-08 · **Status:** INVESTIGAÇÃO CONCLUÍDA (nenhum código alterado)
**Relato:** "o Ctrl+Z ainda está voltando2 ações às vezes".

---

##1. Arquitetura

Undo **snapshot-based** (sem `QUndoStack`): `MainWindow.h:233-240` —
`std::deque<QByteArray> m_undoStack` + `m_undoLabels` + `m_undoIndex`; cada
entrada = `Project` inteiro em JSON comprimido (`snapshotState()`,
`MainWindowUndo.cpp:149-151`).

- `pushUndo()` (`MainWindowUndo.cpp:103-138`): descarta redo, tira snapshot
  do estado ATUAL, **dedup se `back()==estado` (`:118-119`, só quando
  `!hadRedo`)**, empilha, eviction (60/256MB);
- `undo()` (`:161-172`): **`--m_undoIndex` antes de restaurar** → o
  contrato implícito é **topo = estado ATUAL (pós-mudança)**.

**Contrato pós-mudança vs realidade pré-mudança:** a maioria dos painéis
chama `pushUndo()` **ANTES** de mutar (padrão `editStart`, com timers de
coalescência de600–700 ms) — e alguns **não chamam nada**. A mistura dos
dois padrões na MESMA pilha é a raiz.

##2. Chamadores (resumo — tabela completa no estudo)

- **PRÉ** (antes de mutar): timeline (drag/razor/keyframes/clipboard),
  diálogos, ClipProperties, EQ, import, Pantalone, GraphEditor:852,
  Pivot/Dottore/Velocity, MaskEditor, Mesa numérico, FX de faixa,
  configurações do projeto;
- **PÓS** (depois de mutar): Mixer fader/mute (`MainWindow.cpp:547`),
  Mesa canvas ops (`:560`), rodas de cor (`ColorDock:84,102,453`),
  Text Editor (`TimelineDialogs:436`), GraphEditor:881, Equalizer:366,
  parar reprodução com automação (`:527-530`);
- **SEM PUSH** (a seguinte "carrega" as duas): **Express**
  (`MainWindow:205-206`), **sliders Exposição/Contraste/Sat/Temp/Tint/Blend
  do Color** (`ColorDock:91-95`), **delete de keyframe da Mesa**
  (`MesaWidget:244`), **duplo-clique cria keyframe da Mesa**
  (`MesaInputHandler:1181`), **automation arm** (`MixerWidget:768-775`).

##3. Mecanismo do "volta2" (H1+H2 combinados — prob. ALTA)

Sequência com pushes PRÉ + dedup + `undo()` que decrementa:

```
load:   push(S0)                       → pilha [S0]   estado S0
ação A: push(S0) = igual ao topo → ENGOLIDO pelo dedup → A muta → estado S1
ação B: push(S1) ≠ topo → empilha     → pilha [S0,S1]  B muta → estado S2
Ctrl+Z: --idx → restaura S0           → DESFAZ A e B de uma vez ✗
```

Ou seja: **o primeiro push pré-mudança é engolido, e a entrada seguinte
acaba representando "estado antes de B" = "estado depois de A"** — o
`--idx` pula direto pro estado pré-A. É exatamente "às vezes" (depende de
quem foi a última ação e do padrão pré/pós dela).

**H3 (prob. média-alta)**: ações SEM push nenhum (lista acima) têm o mesmo
efeito clássico — a próxima ação empurra um snapshot que já contém as duas.

##4. Outras hipóteses

- **H4** Mixer sem coalescência (1 push por `valueChanged` → N entradas —
  sintoma inverso: undo "não faz nada"); não gera "volta2", mas confunde;
- **H5** Ctrl+Z executando2× — só1 `QAction` ligado (`MainWindowActions:201`),
  sem shortcut paralelo; log em `undo()` descarta;
- **H6** push reentrante durante `applyUndoState()` — guards existem em
  alguns painéis (`m_updating`, `m_creating`), não em todos.

##5. Correção proposta (design — NÃO implementada)

Padrão MAJORITÁRIO = **pré** (editStart enraizado em gestos: drag, diálogo,
coalescência). Padrão minoritário = **pós** (~8 pontos). Direção sugerida:

1. **Instrumentar primeiro** (`PIERROT_UNDO_DEBUG`): log em `pushUndo`
   (tamanho, índice, `hadRedo`, **`swallowed`**, sender) e em `undo/redo`
   (índice antes/depois, rótulo, hash) — o usuário reproduz e o traço
   **confirma** H1/H2 com número;
2. **Padronizar em PRÉ**: mudar o motor (`undo()` = restaura topo e POPA;
   `redo()` = empilha atual e restaura) p/ semântica pré, e converter os
   ~8 pontos PÓS para pré (Mixer: push no início do arraste com o guard de
   coalescência; Mesa ops; rodas de cor; Text dialog; GraphEditor:881;
   Equalizer:366; parar-reprodução);
3. **Fechar os "SEM PUSH"** (H3): Express, sliders do Color, keyframes da
   Mesa (delete/duplo-clique), automation arm;
4. Dedup (`:118-119`) revisitado: com semântica pré coerente, engolir
   `state==back()` fica CORRETO (a entrada duplicada representaria "nada
   mudou"); testar o caso pós undo/redo (correção antiga, `:114-117`);
5. **Testes**: hoje zero teste de undo (métodos de MainWindow — extrair a
  máquina de snapshots p/ teste unitário ou harness de integração).

##6. Veredito

**Estrutural: a pilha tem contrato pós-mudança mas a maioria empurra ANTES
da mutação (ou nada), e o dedup engola exatamente esses pushes — a ação
"sobrevive" dentro da entrada seguinte e o Ctrl+Z desfaz as duas.**
