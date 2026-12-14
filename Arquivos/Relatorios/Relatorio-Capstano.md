# Relatório — Capstano: o motor de renderização do Pierrot

**Data:** 2026-12-12 · **Escopo:** `src/colombina/export/Capstano.{h,cpp}` +
`Segmentos.{h,cpp}` + a execução no `ExportDialog` (fases F1–F3)
**Relaciona:** `Relatorio-Capstano-Contrato.md` (contrato pré-código) ·
`Relatorio-Segmentacao-Plano.md` (S3, §10 = checklist verificado) ·
`Relatorio-Kdenlive-Renderizacao.md` (vocabulário pull vs push)

---

## 0 · Resumo executivo

O Capstano é o **motor de renderização do Pierrot**: dono único do
processo ffmpeg, governança de memória com parada controlada, execução
**por segmentos** com cadeia orçamentada, gravação atômica e **retomada**.
Nasceu de uma falha grave e terminou uma obra que antes era impossível:

| | Antes | Depois |
|---|---|---|
| Projeto grande (276 clipes, **921 s**, K=295) | **nunca terminou** — morria por E2BIG, OOM (30 GB) ou rodaria semanas | **completo em ~7,5 min de parede** (`ink ama linux.mp4`,921,355989 s exatos,618 MiB) |
| Cadeia de overlays por execução | **295 estágios** num grafo só | **≤20 por segmento** (contagem conservadora — garantia formal) |
| Falha no meio | perda total | **retomada**: `Segmento i já gravado — pulado` |
| Memória | OOM kill do kernel, sem registro | **watchdog de8 GB** → parada controlada (TERM→KILL) com mensagem |
| Progresso | barra congelada por horas | craw suave + `Segmento i/M • % • velocidade` |
| Throughput medido (pontas do log) | ≈0 (não completava) | **~55–70 quadros/s = ~2× tempo real** |

---

## 1 · História (como nasceu)

1. **A saga da memória** —9 rodadas de medição (`ordem-debug-memoria-*.md`):
   export morria com o kernel a30 GB; hipóteses descartadas **com dados**
   (encoder B2: exit0/300 frames;565 inputs irrelevantes; áudio não é o
   bloqueio; dividir o `-filter_complex` não muda — medido:1 e3 graphs =
   TIMEOUT igual).
2. **O diagnóstico final:** o custo é a **PROFUNDIDADE DA CADEIA** —
   K=295 overlays encadeados. Cada estágio faz trabalho de frame inteiro
   (setpts+trim+scale+pad+format+overlay em1920×1080) — são **gigabytes por
   quadro**. Medição: K=20 @1080p = **30 fps**; K=100 = **0,4 fps**;
   K=295 = fração de0,1 fps → **semanas**.
3. **Os princípios do dono** viraram código (caderno `Ideias-usuario.md`):
   - **🎛️ delicadeza de hardware** — teto declarado, tensão como sinal,
     parada controlada, rolagem em seções (sensor ≠ buzina);
   - **🔬 derivar do físico, não copiar** — cada decisão foi medida ou
     lida no código real, nunca presumida;
   - **🔒 TRAVAR o render** quando estabilizar (F5, pendente).
4. **O nome:** **Capstano** — escolhido pelo dono, família commedia
   (`Pierrot · Colombina · Pantalone · Capstano`). E a metáfora virou
   arquitetura: o **capstão** de navio controla tensão com embreagem de
   deslize — exatamente o **watchdog** que escorrega antes de arrebentar a
   corda (8 GB antes do OOM).
5. **Fases:** F1 (isolamento do processo) → F2 (construtor de segmentos) →
   F3 (execução+concat) — **validadas em campo em2026-12-12**.

---

## 2 · Arquitetura — três peças e uma fronteira

```
ExportDialog (orquestração)
   ├─ cortarPorContagem(project, N=20) → janelas contíguas [t0,t1)
   ├─ janelar(project, t0, t1)         → sub-Project puro (F2)
   ├─ buildCommand(sub)                → argumentos (NÃO mudou na F3)
   └─ Capstano::iniciar(pedido)        → F1: dono ÚNICO do ffmpeg
        linha / progresso / tensão / terminou(código, controlada)
```

| Peça | Papel | Arquivo |
|---|---|---|
| **Capstano** | processo: start, log, progresso, watchdog8 GB, parada controlada | `colombina/export/Capstano.{h,cpp}` |
| **Segmentos** | funções **puras**: `cortarPorContagem`, `janelar` | `colombina/export/Segmentos.{h,cpp}` |
| **Orquestração** | loop de segmentos, `.part→final` atômico, retomada, concat | `ui/dialogs/ExportDialog.{h,cpp}` |

**Decisões estruturais registradas:**

- **`buildCommand` não mudou** — ele deriva gates/trans/delay/bandas do
  próprio `Project`; a segmentação é só uma mudança de *entrada*.
- **Fronteiras só em FINS de clipe** → `duration()` do sub-projeto fecha
  **exato** em `t1−t0` → canvas lavfi certo → concat soma sem buraco.
- **Contagem conservadora** (todos os clipes de vídeo + bandas ≥ cadeia
  real) → **garantia formal de K ≤ N**.
- **Gravação atômica** `seg-000.part.mp4 → seg-000.mp4`: existir o final
  = terminado (é o que a retomada consulta; truncado nunca passa por pronto).
- **Pasta por empreendimento** `~/.cache/Pierrot/Pierrot/segments/<md5
  (saída+duração+clipes+res+fps+formato)>/` — settings diferentes nunca
  reusam mídia velha.
- **Cirurgia de tempo (F2/§10):** split nas fronteiras com
  `in' = clipSrcTime(δ)`, fades de borda zerados, e **24 keyframes
  ABSOLUTOS** deslocados por −t0 (câmera do Mesa, canvas das tracks,
  volume/pan de faixa) — sem eles a segmentação quebraria **silenciosamente**.

---

## 3 · O contrato cumprido (`Relatorio-Capstano-Contrato.md`)

- [x] **um** ponto faz `start("ffmpeg")` para exportar (eram3) — fora
      `HwEncode` (probes) e `PreRenderSession` (pipe), justificados;
- [x] nenhum runner tem `QProcess` próprio de export;
- [x] parse de progresso existe **uma** vez (estava duplicado);
- [x] watchdog embutido com parada **controlada** (`controlada=true`);
- [x] teste do caminho de falha do Capstano (determinístico, sem ffmpeg);
- [ ] golden test do teto declarado · [ ] watchdog em teste ·
      [ ] export grande completo → **feito em campo** (§5) ·
      [ ] ctest verde → **24/24** ✅

---

## 4 · F3 — execução, retomada e concat (validação de campo)

**Log forensico de2026-12-12** (`~/Vídeos/pierrot-render-*.log`):

| Tentativa | Horário | Resultado |
|---|---|---|
| manhã (caminho antigo) |07:15 | morreu: `No such filter: ''` |
| manhã (caminho antigo) |07:29→07:32 | arrastando, morreu (270 KB de comando,295 overlays,565 inputs,3 graphs) |
| **segmentado** |19:04→19:10 | **12 segmentos em6min09** (745 s de conteúdo); segmento13 falhou (§6) |
| retomada |19:42→19:44 | **12 pulados,13+14+concat em2min12** |
| **arquivo final** |19:44 | `ink ama linux.mp4` — **921,355989 s**,618 MiB, h2641080p30+aac48k, cache limpo |

**Checklist:** segmentação ✓ · retomada ✓ · conserto de PTS ✓ · concat
`-c copy` com duração **exata** ✓ · limpeza no sucesso ✓ · cancel mantém
segmentos (§9) ✓.

---

## 5 · Estudo de caso — o `exit234` (bug encontrado e corrigido em campo)

O segmento13 morreu com código **234**. Cadeia de diagnóstico:

1. Log: `Non-monotonic DTS; previous: 9223372036854774787` — reconstrução
   aritmética: é **`AV_NOPTS − delay(1021)`** estourando int64;
2. **Reproduzido no sandbox** (bisect de ~20 variantes, determinístico):
   o **primeiro frame** que sai de um `amix` com **inputs reais**
   (mp3/mp4 decodificados) chega ao encoder AAC **sem PTS**;
3. Dados: mp3+mp4 e mp4+mp4 **falham** · mp3+mp3, real+lavfi, lavfi+lavfi
   **não** — nunca reproduz com fontes sintéticas (por isso os testes
   anteriores passavam);
4. **Fix:** `asetpts=N/SR/TB` após o mixing (regenera a timeline pela
   posição de amostra; no-op sem defeito — duração e sync intactos,
   validado em4 cenários);
5. Retomada refaz só13/14 → **deu certo**.

Lições: (a) o contrato de **retomada** pagou o custo do bug na hora;
(b) diagnóstico **fora do app**, com reprodução pura — o princípio 🔬;
(c) o fix ficou num ponto do `buildCommand` e vale pra fila, unificar e
export.

---

## 6 · Números — antigo × novo (medidos, não estimados)

**Caminho antigo (real):** comando de **270.068 bytes**,295 overlays,
565 inputs,3 `-filter_complex` — falhava por E2BIG (o `script` saiu no
FFmpeg9) e, quando rodava, K=295 @1080p ≈ **0,1–0,14 fps** (tabela do
plano: K=100 =0,4 fps) → os27.641 quadros do projeto levariam **50+ horas**
— e na prática **nunca completou**.

**Caminho novo (real, seus logs):**

```
segmentos1–12   745,37 s de conteúdo em369 s de parede
segmentos13–14 175,79 s de conteúdo em ~115 s (+concat de618 MB)
total          27.641 quadros ÷ ~500 s ≈ 55–70 fps ≈ 2× tempo real
```

**Sintético (mesma máquina, harness do plano):**

| Variante | Resultado |
|---|---|
| K=20 @1080p | **16,5–30 fps** (duas variantes de harness) |
| K=295 com gating (primeiros frames, quase tudo desligado) | **~0,5 fps** — só as cópias de frame inteiro por estágio |
| **K=295 TODOS ATIVOS (pior caso = caminho antigo)** | **0,267 fps** (6 quadros em22,5 s, `-f null`, exit0) |

**Fator final (mesmo conteúdo, mesma máquina):**

```
antigo   27.641 quadros ÷ 0,267 fps ≈ 103.500 s ≈ 29 HORAS
         (e nem isso: na prática morria por E2BIG/OOM antes)
novo     ~500 s de parede (7,5 min com bakes e concat)
         ─────────────────────────────────────────────
         ≈ 230×  →  a percepção do dono ("100×") é conservadora
```

---

## 7 · O que há de profissional aqui — e o que ainda falta

**Padrões de nível profissional, de fato presentes:**

- **render segmentado com orçamento de profundidade** (a cadeia é o
  custo, não o relógio) — contagem **conservadora com garantia formal**;
- **retomada atômica** (nada de "quase pronto" vira "pronto");
- **governança de recursos** — watchdog com parada *controlada* e
  sinalização (`controlada=true`), não OOM silencioso;
- **processo único com eventos** (log, progresso, tensão, fim) —
  um dono, sem corrida;
- **funções puras testáveis** fora da UI (`janelar`/`cortarPorContagem`
  com testes determinísticos);
- concat **sem re-encode** com duração exata verificada.

**Ainda falta antes de dizer "produção" (honestidade):**

- **F4 — golden test** (segmentado × inteiro, frame a frame +3 cenários
  de fronteira: transição, keyframe e `in>0` cortados na fronteira) —
  **inegociável**;
- **F5 — 🔒 TRAVAR** o render (critério de travamento do caderno);
- fila de render ainda **sem segmentar**; caso de borda do velocity;
  manter o resumo `frame=… fps=…` no log (o filtro atual descarta).

---

## 8 · Lições registradas (sabedoria virando código)

1. **A cadeia, não o relógio** — orçamento por profundidade de overlay,
   nunca por tempo de vídeo.
2. **Sensor ≠ buzina** — medir (tensão/`tensao`, progresso) e *agir*
   (parada controlada) são coisas diferentes; o FFmpeg original tinha o
   aviso sem o servo.
3. **Derivar do real** — cada hipótese foi medida ou lida no fonte; as
   duas falhas minhas na sessão (expectativa de teste, `add`/`addData`)
   foram pegas pela revisão, não pelo usuário.
4. **Atomicidade pequena resolve falha grande** — o rename `.part→final`
   de uma linha transformou um crash de40 minutos em um "pulado".
5. **A metáfora certa documenta a arquitetura** — capstão: tensão
   controlada + embreagem de deslize = watchdog. O nome que o dono
   escolheu já continha o projeto.

---

## 9 · Roadmap do motor

| Fase | Estado |
|---|---|
| F1 isolamento (Capstano) | ✅ commitado `5bddf4a` |
| F2 construtor de segmentos | ✅ commitado `5bddf4a` |
| F3 execução + retomada + concat | ✅ **validado em campo** (aguardando comita) |
| barra de progresso (identidade + craw) | ✅ (aguardando comita) |
| fix PTS (`asetpts=N/SR/TB`) | ✅ validado em campo (aguardando comita) |
| F4 golden test + fronteiras | ⬜ **próximo — inegociável** |
| F5 🔒 TRAVAR | ⬜ |
| fila segmentada · fps no log · velocity | ⬜ polimento |
