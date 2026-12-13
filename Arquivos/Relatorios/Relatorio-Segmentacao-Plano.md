# Plano — S3: Renderização por segmentos (o "Capstano" ganha corpo)

**Status:** F1+F2 ✅ **commitados** (`5bddf4a`) · F3 ✅ **VALIDADO EM
CAMPO** (2026-12-12): projeto grande **completo** — `ink ama linux.mp4`,
921,356 s exatos,618 MiB,14 segmentos + concat, retomada e conserto de
PTS funcionando · **aguardando comita** (F3 + barra + PTS) · F4/F5
pendentes
**Data:** 2026-12-12
**Depende de:** diagnóstico de memória (9 rodadas de medição)
**Relaciona:** 🔒 TRAVAR o render · `Relatorio-Capstano-Contrato.md`

---

## 0 · Por que (a evidência que fecha o caso)

Medições sintéticas (ffmpeg real, padrão idêntico ao do Pierrot:
`setpts` reposicionando + `overlay` encadeado com `enable`):

| Cadeia (K overlays) | Resolução | Taxa |
|---|---|---|
| K=10 | 160×120 | **3012 fps** |
| K=20 | 160×120 | 543 fps |
| K=20 | 1920×1080 | **30 fps** (tempo real) |
| K=60 | 1920×1080 | **< 0,83 fps** |
| K=100 | 160×120 | 3,8 fps |
| K=100 | 1920×1080 | 0,4 fps |
| K=500 | 160×120 | 0,14 fps |

**O projeto real tem K = 295 overlays encadeados.** Estimativa: fração de
0,01 fps → **semanas** para921 s de vídeo. Por isso "nunca sai do lugar".

E **dividir em vários `-filter_complex` NÃO ajuda** (medido):

```
K=60, produzir3s de saída:
  1 graph  → TIMEOUT 90 s
  3 graphs → TIMEOUT 90 s   ← igual
```

A cadeia continua com60 (ou295) elos de ponta a ponta; o scheduler
processa como um pipeline único. **O custo é da profundidade total, não
da divisão.**

**Também descartado com medição:**
- **565 inputs** → irrelevantes (500 inputs abertos +10 overlays =
  `frame=2500` em0,83 s)
- **encoder/nvenc** → funciona (B2: `exit=0`, `frame=300`, mp4 gravado)
- **áudio** → não é o bloqueio (vídeo puro também trava)
- **overlay sem `enable` / secundário no futuro** → funciona (testes)
- **`blend`** →0 ocorrências no graph
- **pré-renders ProRes** → decodificam em200 ms–1,2 s cada

**Conclusão: o problema é o COMPRIMENTO da cadeia de overlays.**

---

## 1 · A ideia

Não compor295 clipes numa única cadeia. Compôr **~20 por segmento**,
gravar cada segmento, e concatenar.

```
timeline: |-------- segmento 1 --------|-- seg 2 --| ... |
          K≈20 overlays                K≈20
                ↓                          ↓
          out-000.mp4                out-001.mp4   ...   → concat → final
```

**Por que resolve (com os números acima):** K=20 @1080p = **30 fps**,
tempo real. Mesmo com as telas de52 MB, uma estimativa conservadora dá
alguns fps — minutos de render, não semanas.

**Alvo de projeto: ≤ 20 clipes por segmento** (K=20 medido em tempo
real). Teto duro: **30** (K=30 estimado em ~8 fps, ainda utilizável).

---

## 2 · Unidade de corte: **contagem de clipes**, não tempo

Cortar por tempo (ex.:30 s) **não garante** o que importa — uma janela
de30 s pode ter50 clipes sobrepostos (cadeia longa) ou2 (cadeia curta).

**Regra:** varre a timeline acumulando os clipes **sobrepostos** à
janela; corta quando a contagem atinge **N=20**.

```
i = 0
enquanto houver clipes:
    segStart = min(pos dos clipes restantes)
    segEnd   = segStart
    enquanto |ativos(segStart, segEnd)| <= N e sobram clipes:
        estende segEnd até o fim do próximo clipe que entra
    grava segmento [segStart, segEnd)
```

Resultado: durações **variáveis** (é assim mesmo — a cadeia é o que
importa, não o relógio).

---

## 3 · Transformação por segmento (o núcleo)

> **⚠️ Atualizado por §10 (2026-12-12, verificado no código):** a tabela
> abaixo **superestima o trabalho** — `transStart`, `delayMs`, canvas e keys
> de clipe (pos inteiro) **derivam sozinhas** dentro de `buildCommand`. A
> cirurgia real é o **split** + **3 conjuntos de keyframes absolutas** que
> **faltavam aqui** (câmera do Mesa, canvas das tracks, volume/pan de
> track). Ver **§10**.

O graph de um segmento é o do projeto inteiro, **com `t0 = segStart`**:

| Grandeza | Hoje (absoluta) | No segmento |
|---|---|---|
| posição do clipe | `pos` | **`pos' = pos − t0`** |
| fim do clipe | `end = pos+dur` | **`end' = min(end, t1) − t0`** |
| duração | `dur` | **`dur' = end' − pos'`** |
| offset na fonte | `in` | **`in' = in + max(0, t0 − pos)`** |
| início da transição | `transStart` (absoluto) | **`transStart' = transStart − t0`** |
| delay do áudio | `delayMs = pos·1000` | **`(pos')·1000`** |
| canvas lavfi | `d = total (921 s)` | **`d = t1 − t0`** |
| **keyframes** | `kfExpr(..., offset=pos)` | ** automático ** ← relativos ao clipe |
| **fades** (`fadeIn/fadeOut`) | duração do clipe | ** automático ** ← relativos |

**Três observações que tornam isso viável:**

1. **Keyframes não precisam de cirurgia** — `kfExpr(keys, base, offset)`
   soma `offset = pos` internamente; deslocar `pos` desloca tudo.
2. **Transições funcionam sozinhas** — `enable='between(t, transStart', …)`
   com `transStart' < 0` no segmento B fica `true` desde `t=0`, ou seja,
   a transição **continua corretamente** na parte B. E na parte A é
   truncada naturalmente pelo fim do segmento.
3. **Clipes fora do segmento simplesmente não entram** — menos inputs,
   cadeia mais curta. **É isso que resolve.**

**Clipes que atravessam a fronteira** são partir em dois:
- segmento A: `[pos, t1)` com `in` original
- segmento B: `[t0, end)` com `in' = in + (t0 − pos)`

O ffmpeg já recebe `-ss in -t dur` por clipe — a mudança é só nos três
números.

---

## 4 · Concatenação

Todos os segmentos saem com **parâmetros idênticos** (codec, resolução,
fps, pix_fmt, áudio) e começam em `t=0` (por causa do rebasing).

```bash
# lista.txt
file 'out-000.mp4'
file 'out-001.mp4'
...
ffmpeg -f concat -safe 0 -i lista.txt -c copy final.mp4
```

**Áudio e vídeo no mesmo segmento** — nunca separar (manteria A/V
dessincronizado nas emendas).

**Risco conhecido:** o `concat` com `-c copy` exige parâmetros
compatíveis e timestamps limpos. Se aparecer drift, cair para
re-encode do concat (mais lento, mas correto).

---

## 5 · Onde isso é implementado — **é o Capstano**

O plano não é uma feature solta: **é a primeira entrega do Capstano**,
porque exige exatamente o que o contrato já descreve:

| Item do contrato | Como a segmentação o exercita |
|---|---|
| **2 · único dono do `QProcess`** | hoje são**3 runners**; rodar N segmentos + concat **exige** um dono só |
| **3 · eventos** | progresso agora é *"segmento i de M"* + frame |
| **4 · admissão** | recusar se o número de segmentos/estimativa não fecha |
| **5 · parada controlada** | cancelar no meio deixa os segmentos já gravados (não perde tudo) |
| **6 · progresso único** | uma implementação só |

**Ou seja: não dá pra fazer S3 sem fazer o Capstano.** E não dá pra
travar o render sem os dois.

```
Capstano (isolamento) ──┐
                        ├──> render segmentado ──> validar ──> TRAVAR
S3 (a segmentação)   ───┘
```

---

## 6 · Riscos e como validar

| Risco | Mitigação |
|---|---|
| Emenda com deslocamento de1 frame | **teste dourado**: projeto pequeno → segmentado × inteiro, comparar frame a frame |
| Transição cortada na fronteira | cenário de teste explícito: transição atravessando `t0` |
| Keyframe perto da fronteira | cenário de teste: key em `t0 ± 1 frame` |
| Drift de A/V no concat | conferir duração final = soma dos segmentos + `ffprobe` nos streams |
| Clique atravessa a fronteira com `in` errado | cenário de teste: clipe com `in > 0` cortado no meio |
| Performance abaixo do esperado (telas de52 MB) | medir K real por segmento; se insuficient reduzir N ou atacar S2 |

**Critério de pronto:**
- [ ] golden test: saída segmentada **byte-idêntica** (ou por `ffprobe`
      de frames) à saída inteira num projeto pequeno
- [ ] os3 cenários de fronteira passam
- [ ] concat com duração exata
- [ ] ctest verde
- [ ] **export do projeto grande completa**

---

## 7 · Alternativas descartadas (com dados)

| Alternativa | Por que não |
|---|---|
| Dividir o graph em vários `-filter_complex` | **medido**: não muda nada (K=60,1 graph =3 graphs) |
| Reduzir inputs | **medido**: irrelevantes (500 inputs +10 overlays = rápido) |
| Árvore de overlays (profundidade log N) | **quebra a semântica**: o `enable` depende do `main` ser sempre presente (o fundo); numa árvore o `main` seria a saída de outro clipe, que **não tem frames fora da sua janela** |
| Consertar encoder | **medido**: funciona (B2) |
| S2 (encolher o canvas de4,46×) | ajuda **memória** (~4–6×), **não** o comprimento da cadeia — K=60 @1080p já é <0,83 fps. Vira **otimização**, não correção |

---

## 8 · Fases (para aprovação)

| Fase | O que | Depende de |
|---|---|---|
| **F1** | **Capstano mínimo**: isolar o `QProcess` (3 runners →1), eventos, watchdog embutido | contrato |
| **F2** | **Construtor de segmentos**: corte por contagem + transformação `pos'`/`in'`/`transStart'` | F1 |
| **F3** | **Execução + concat**: rodar N segmentos, juntar | F2 |
| **F4** | **Golden test + cenários de fronteira** | F3 |
| **F5** | Validar no projeto grande → **TRAVAR** | F4 |

**F1 e F2 podem ser uma só ida de build**, mas a **F4 é inegociável** —
é ela que garante que a segmentação não quebra a edição.

---

## 9 · Perguntas em aberto — **todas respondidas ✅ (2026-12-12)**

1. **N=20 por segmento** → **respondido: N=20 fixo** (medido a 30 fps
   @1080p; constante de ajuste fácil; F4/F5 validam na prática).
2. **Arquivos intermediários** em onde? → **respondido:
   `~/.cache/Pierrot/segments/`** (sobrevive a reboot, padrão XDG,
   necessário p/ retomada).
3. **Cancelar no meio** — mantém os segmentos já feitos (retomável) ou
   apaga tudo? → **respondido: mantém** (coerente com o contrato do
   Capstano §5 — "cancelar não perde tudo").
4. **Prioridade**: fazer F1 (Capstano) primeiro e depois S3, ou os dois
   no mesmo build? → **respondido: F1 primeiro** ✅ (concluído em 2026-12-12)

---

## 10 · Conclusão da investigação F2 (verificado no código — 2026-12-12)

Investigação feita lendo o `buildCommand` **real** (princípio 🔬 — derivar
do que existe, não do que o plano supõe). Três achados:

**1 · Arquitetura:** `buildCommand` (`ProjectExporter.cpp:42`) é
**auto-suficiente** — renderiza o Mesa **dentro dele** (Passo 1/2, `:91–142`),
calcula gates/trans/delay e deriva tudo dos campos do `Project`.
**F2 = uma função pura `janelar(project, t0, t1)` que devolve o
sub-Project; F3 = rodar `buildCommand` N vezes pelo Capstano + concat.**
O `buildCommand` **não muda**.

**2 · O §3 superestimou o trabalho:** das 9 linhas da tabela, 4 são o split
e **5 derivam sozinhas** — e **faltavam** os keyframes **absolutos** (A3–A4:
câmera do Mesa, canvas das tracks, volume/pan de track — **24 vetores**),
o risco **silencioso**: quebrariam câmera/animação/áudio **sem nenhum
erro**, pegos só pelo golden test da F4.

**3 · Unidade de corte confirmada** (§2): cortar por **contagem de clipes
sobrepostos**, não por tempo — é a profundidade da cadeia que importa.

### A · Cirurgia no sub-Project — o ÚNICO código novo da F2

| # | Onde | O quê | Evidência |
|---|---|---|---|
| A1 | `Clip::pos` (vídeo+áudio) | split nas fronteiras: `pos'`, `dur'`, `in' = in + (t0−pos)` | `-ss in -t dur` em `:505–516` |
| A2 | `Clip::kf*` **só na peça B** | `time −= (t0 − pos)` | keys são **relativas**: `kfExpr(…, offset=pos)` — `ProjectExporterPriv.h:408,439` |
| A3 | `MesaComposition::kfCam*` (11 vetores) | `time −= t0` | **absolutos**: `MesaRenderer.h:26` — *"segundos absolutos da timeline… posição global do playhead"*; avaliados em `MesaRenderer.cpp:183–209` |
| A4 | `Track::kfMesa*` (11) + `Track::kfVolume`/`kfPan` (2) | `time −= t0` | **absolutos**: `Project.h:989` — *"tempos em segundos da timeline"* (`MesaRenderer.cpp:266–272`); áudio avalia com `offset=0` no relógio **absoluto** pós-adelay (`ProjectExporter.cpp:1309/:1340`, comentários *"tempo absoluto da timeline"* em `:1283/:1335`) |

Detalhes de A:

- **Varredura sistemática de `kfExpr` (19 call sites):** 17 com
  `offset=pos` (relativos → automáticos) e **exatamente 2 com `offset=0`**
  — `Track::kfVolume`/`kfPan` (`:1309/:1340`), já em A4. Os outros dois
  `kfValue` do export são internos/relativos (`Priv:480` amostra a própria
  curva do `kfExpr`; `Priv:570` tem `rel = t - pos`, literal *"tempo
  relativo ao clipe"*). **Nenhum outro consumidor absoluto existe.**
- **Velocity que atravessa a fronteira** (caso de borda): o bake é local
  `[0, dur)` (`:253`, `-t dur` em `:437`) — a peça B precisa começar em
  `t0−pos` (ajustar o bake ou `-ss` na entrada).
- **Padrão do Mesa entre segmentos**: `pierrot-mesa-%k-%05d.png`
  (`ProjectExporterPriv.h:164`) tem só o índice `k` — na F3 isso é
  inofensivo: execução **serial** (Capstano = 1 processo) e a retomada só
  reconstrói o segmento que falta (os prontos nem passam pelo build, que
  é quem escreve os PNGs). Sufixo no nome só se um dia houver paralelismo.
- **`janelar()` preserva a estrutura de tracks** (só esvazia as de fora):
  `z` é **índice** (`:116`) e `trackIds` depende da identidade — remover
  tracks deslocaria o Z do Mesa.

### B · Deriva sozinho — ZERO mexida (recálculo dentro de `buildCommand`)

| Grandeza | Onde | Por que é automático |
|---|---|---|
| canvas `d=` (duração) | `:66` | `project.duration()` **derivado** de `pos+dur` (`Project.h:1275`) |
| `delayMs` do áudio | `:1229` | `= pos·1000` |
| `clipGates` (janelas de áudio) | `:365` | calculado das posições |
| `clipTrans` (`transStart`) | `:291` | `= cur->pos` |
| `bandStart/End/Pos` + setpts | `:110–124`, `:208–210`, `:428/:556` | derivados de `mn/mx` dos clipes |
| keys de clipe (pos inteiro) | `:617–632` | `kfExpr(…, offset=pos)` |
| fades, enables, gates | — | todos derivados de pos/dur |
| input Mesa (`-t`) | `:430` | `mb.end − mb.start` |
| texto | `:452–454` | PNG **estático** loopado (`-loop 1`) → split trivial |
| Lainka (bake de texto) | `LainkaRenderer.cpp:132–134` | tempo **local** do clipe |

### C · Ordem de execução

1. `janelar()` + split (**A1–A2**) → sub-Project
2. keys absolutas (**A3–A4**) + os dois detalhes de A (velocity e sufixo
   do padrão Mesa)
3. **F3**: N × `buildCommand` no Capstano + concat
4. **F4**: golden test + 3 cenários de fronteira — **inegociável**
5. **F5**: projeto grande → 🔒 TRAVAR

### D · Correção de campo pós-F3 (2026-12-12 — export real,12/14 verdes)

O segmento13 morreu com **exit234**. Diagnóstico com **reprodução em
sandbox** (bisect de ~20 variantes, determinístico):

- **Causa:** o *primeiro frame* que sai de um `amix` com **inputs reais**
  (mp3/mp4 decodificados — nunca acontece com lavfi) chega ao encoder AAC
  com PTS **ausente**: `DTS = AV_NOPTS −1021` estoura int64 → vira
  `9223372036854774787` → o muxer aborta em *"non monotonically
  increasing dts"* → exit234. Dados: mp3+mp4 e mp4+mp4 **falham**;
  mp3+mp3, real+lavfi e lavfi+lavfi **não**.
- **Correção:** `asetpts=N/SR/TB` logo **após o mixing** (antes do volume
  master, `ProjectExporter.cpp`) — a timeline de saída passa a ser
  regenerada pela posição de amostra (não depende do PTS de entrada) e o
  passo é **no-op** quando não há defeito: duração e sync intactos
  (validado nos3 cenários + topo completo).
- **Retomada funcionou como projetado:**12 segmentos mantidos, refaz só
 13/14 + concat.
