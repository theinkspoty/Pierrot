# IS-PRT-001 — Arquitetura Geral do Pierrot

**inkspoty** · Documentação técnica · Projeto **Pierrot**
Revisão 1.1 · 2026-12-14 · Escopo: `src/`
Relaciona: IS-PRT-000 (Apresentação) · Anexos históricos em `Arquivos/Relatorios/`

---

##0 · Propósito

Este documento descreve o sistema **Pierrot** integralmente: módulos,
responsabilidades, composição entre componentes e garantias observáveis.
É a referência normativa do sistema.

Todos os números são medidos. Estimativas estão identificadas como
estimativa. Referências de código indicam arquivo e linha.

**Política de origem (IS-PRT-000, §0):** o código do projeto é
original; material externo é adotado como método, nunca como
implementação. Fluxo obrigatório: estudar → adaptar → criar. Cada
decisão de arquitetura é rastreável a estudo próprio.

---

##1 · Visão de conjunto

O Pierrot é um editor de vídeo composto por timeline, monitor,
composição, áudio e exportação. A estrutura é de três camadas sobre um
domínio compartilhado:

```
┌────────────────────────────────────────────────────────────────┐
│  src/ui/          interface (Qt Widgets)                       │
│     dialogs · panels · timeline · monitor · mesa · audio       │
├────────────────────────────────────────────────────────────────┤
│  src/colombina/   domínio                                       │
│     models · render · export · ffmpeg · frei0r · ofx · mesh    │
├────────────────────────────────────────────────────────────────┤
│  src/laartman/    motor de codecs L0–L3 (CONGELADO)            │
│     Decoder(fachada) · core(FFmpegDecoder) · io(demux/pacotes) │
├────────────────────────────────────────────────────────────────┤
│  ffmpeg CLI       processo externo — orquestrado pelo Capstano │
└────────────────────────────────────────────────────────────────┘
```

**Regra de dependência:** `ui` referencia `colombina` e `laartman`;
`colombina` referencia `laartman`; `laartman` não referencia camada
alguma. Nenhuma dependência aponta para baixo. O ffmpeg CLI reside fora
do processo e é acessado exclusivamente pelo Capstano.

### Convenção de nomenclatura

| Nome | Papel |
|---|---|
| Pierrot | aplicação (editor) |
| Colombina | biblioteca de domínio (namespace `colombina`) |
| Capstano | motor de renderização (execução ffmpeg) |
| Laartman | motor de codecs (decodificação) |
| Mesa | composição2D/3D (`MesaRenderer`, `MesaWidget`) |
| Lainka | pré-renderização de texto e efeitos (bake frame-a-frame) |
| Lynx | DSP de áudio (`LynxDsp`, mixer) |
| Aurora | linha de efeitos visuais |

---

##2 · Inventário de módulos

| Módulo | Responsabilidade | Notas |
|---|---|---|
| `laartman/` | decodificação: `probe/open/frame/seekAudio/readPcm` |3.258 LOC;52 consumidores diretos; contratos v0.5 congelados (L0–L3) |
| `colombina/models` | modelo de dados: `Project, Track, Clip, MesaComposition, Keyframe` | cabeçalho único; semântica de tempo em §6 |
| `colombina/render` | `MesaRenderer` — composição de camadas e câmera | mesma rotina no pré-visualizador e na exportação |
| `colombina/export` | `ProjectExporter::buildCommand`, Capstano, Segmentos, Lainka, PreRender, OFX | subsistema de exportação (§5) |
| `colombina/ffmpeg` | `MediaCache` (miniatura/proxy/capa), `HwEncode`, `FFmpegEncoder` (sem chamador de produção) | E/S e cache de mídia |
| `colombina/frei0r · ofx` | integração com efeitos externos | gerenciador próprio de plugins |
| `colombina/mesh` | `BlenderBridge`, `ObjLoader` | malhas3D |
| `ui/monitor` | pré-visualização: `PreviewWidget, PreviewFrames, SourcePool, UiDecode` | fluxo em §4 |
| `ui/timeline` | timeline (widgets, entrada, menus, mesa) | edição e manipulação |
| `ui/panels` | `MediaPool`, `FileBrowser`, Express | importação e organização |
| `ui/audio` | `AudioMixer`, `LynxDsp`, `Equalizer` | mixagem e DSP |
| `ui/core/Theme` | paletas e stylesheets (`flatControlStyleSheet`, `dialogStyleSheet`) | identidade visual |
| `tests/` |24 suítes ctest | exportação, decoder, áudio, pipeline (§9) |

---

##3 · Subsistemas — descrição funcional

###3.1 Laartman — decodificação

**Contrato público** (`laartman/Decoder.h`): `probe → open → frame →
seekAudio → readPcm`. Fachada com pimpl. Exceções conhecidas:11
arquivos incluem `core/FFmpegDecoder.h` diretamente (dívida registrada
em `Relatorio-Negativo-Laartman.md`).

- **Camadas L0–L3 congeladas** desde v0.4. Alterações admitidas
  apenas dentro do congelamento; a superfície pública não muda e os52
  consumidores permanecem válidos.
- **v0.5 (2026-12-07):** VAAPI ativa e desativa **em execução** via
  `setHardwareDecodeEnabled`, sem reinício da aplicação; a auto-cura
  `s_hwBroken` não é mais desativação permanente; forma de onda corrigida
  por bucket de amostra, eliminando o efeito de penteira entre quadros.
- **Decodificação adiantada:** `PacketReader` realiza leitura
  antecipada; `ErrorConceal` classifica falhas; `DecoderMetrics` coleta
  métricas.
- **Invariante:** pré-visualização e exportação podem divergir em
  velocidade, nunca em conteúdo. Onde o filtro ffmpeg não reproduz o
  efeito, o quadro é pré-renderizado (Lainka) e os dois caminhos
  consomem o mesmo arquivo.

###3.2 MesaRenderer — composição

Composição por camadas (faixas), com câmera (desloca, escala, rotação,
FOV/Z em modo3D), máscaras animáveis e motion blur por amostragem
temporal. O quadro final resulta do empilhamento das camadas na matriz
da câmera, sem bitmap intermediário do tamanho da composição.

Aplicação dupla com rotina única: no pré-visualizador (`PreviewFrames`)
e na exportação (`renderMesaSequence` — as bandas são gravadas como PNGs
temporários e alimentam o grafo ffmpeg).

**Invariantes temporais:** câmera e camadas do Mesa operam em **tempo
absoluto da timeline**; os keyframes são gravados na posição global do
playhead (`MesaRenderer.h:26`). A segmentação desloca esses keyframes
(ver §5.3).

###3.3 Pipeline de pré-visualização

```
importação → MediaCache (miniatura/proxy/capa, bucket sentinela)
positionamento na timeline → SourcePool (clipes abertos) → FramePipeline
   → laartman::frame (decodificação + hold/lookahead)
   → PreviewFrames (MesaRenderer aplica transformações e efeitos)
   → PreviewWidget (pintura no monitor)
```

- Proxy reduz custo de decodificação; cache por arquivo com epoch —
  mídia substituída não produz quadro obsoleto.
- **Paridade pré-visualização × exportação** é requisito de projeto:
  cada efeito utiliza a mesma matemática nos dois caminhos
  (`Relatorio-Audio-Paridade.md`, itens H1/H2/H3).

###3.4 Capstano — execução (F1)

Proprietário único do processo ffmpeg. Originalmente existiam3
implementações (`ExportDialog`, `RenderQueueDialog`, `Unificar`) com
parse de progresso duplicado.

| Evento | Sinal | Conteúdo |
|---|---|---|
| log | `linha` | linha do ffmpeg com filtro de progresso aplicado |
| progresso | `progresso(%, speed)` | parse único de `time=` e `speed=` |
| tensão | `tensao(rssKb)` | amostragem de VmRSS1×/s |
| término | `terminou(código, controlada)` | `controlada=true` indica atuação do watchdog |

- **Watchdog de8 GB:** ao estourar o teto, o timer para, a mensagem é
  registrada e `parar()` executa TERM→KILL com espera. Sem esse
  mecanismo, o OOM killer intervém sem registro — modo de falha
  observado a29 GB.
- Reentrância verificada: `terminou` → `iniciar()` do segmento
  seguinte dentro do slot; o estado posterior à emissão é idempotente.

###3.5 Segmentos — janelamento temporal (F2)

Duas funções puras (`colombina/export/Segmentos.{h,cpp}`), cobertas por
testes determinísticos sem execução do ffmpeg.

**`cortarPorContagem(project, N=20)`**
- Particiona `[0, duration())` em janelas contíguas (t1 de uma igual a
  t0 da seguinte).
- Corte aplicado somente a **fins de clipe**: `duration()` do
  sub-projeto resulta exatamente em `t1−t0`; o canvas lavfi tem tamanho
  correto; a concatenação soma sem deslocamento.
- Contagem conservadora: todos os clips de vídeo que atravessam a
  janela, mais uma unidade por banda Mesa, maior ou igual ao comprimento
  real da cadeia — **garantia formal de K ≤ N**.
- Pilha simultânea superior a N (corte temporal impossível): janela
  forçada, único caso de extrapolação, documentado.

**`janelar(project, t0, t1)`**
- Clips fora da janela são removidos. Clips que atravessam a fronteira
  resultam em uma peça com `pos' = max(pos,t0) − t0`,
  `dur' = min(fim,t1) − max(pos,t0)`, `in' = clipSrcTime(δ)` — fórmula
  única cobre speed constante, envelope `kfSpeed` e multicam — e fades
  de borda zerados.
- Keyframes do clip (relativos; `kfExpr` soma `offset=pos`) deslocam
  por −δ **somente na peça B**.
- **24 keyframes absolutos** deslocam por −t0: `kfCam*` da Mesa (11),
  `kfMesa*` da faixa (11), `kfVolume`/`kfPan` da faixa (2). Ausência
  desse deslocamento produz falha silenciosa — sem erro de compilação e
  sem erro de execução.

###3.6 buildCommand — montagem do grafo (F3)

`ProjectExporter::buildCommand(project, settings)` não foi alterado na
segmentação: deriva todos os valores do `Project`.

**Entradas:** fundo lavfi (`color=…:d=duration`); mídia
(`-ss in -t dur·speed` por clip); bandas Mesa (PNGs, `-t span`); texto
(`-loop 1`); velocity (sequência pré-renderizada); pré-renders LAINKA/OFX
(arquivo `.mov`).

**Cadeia de vídeo por clip:**

```
setpts (reposição) → trim → [crop] → scale → pad → fps → format
  → [efeitos: cor, chroma, grão, máscara, transform, keyframes]
  → overlay com enable='between(t, …)' e eof_action=pass
```

`enable` faz o overlay repassar o quadro quando o clip está fora da
janela. Essa é a base da contagem por janela e da redução de custo
efetiva por quadro.

**Cadeia de áudio por clip:**

```
atrim → asetpts → [atempo] → afade → adelay=pos·1000
  → gate (clipGates) → volume (envelope × clip × faixa)
  → [loudnorm, equalizer] → aformat → aresample=48000
```

Mixagem por faixa (`amix normalize=0` — soma sem divisão, em paridade
com o pré-visualizador); estágio master (`volume`, equalizador gráfico,
equalizador paramétrico); `asetpts=N/SR/TB` (regeneração de timeline
após mixagem — correção do defeito `exit234`, §8); codecs
(`h264_nvenc`/`libx264`, `aac`).

**Invariantes de saída:** rótulos finais `[vout]` e `[apts]`; GIF sem
áudio; WAV/MP3 sem vídeo.

###3.7 Áudio — cadeia de sinal

```
clip → faixa (solo, mudo, EQ de faixa, reverb LS) → master
```

- **Gates por geometria:** cópia parcialmente coberta por outra de
  identificador menor contribui apenas fora da janela desta
  (`clipGates`) — mesma regra por tick do pré-visualizador.
- `volume` com `eval=frame` quando há envelope (paridade H1).
- `loudnorm` antes do ganho (paridade H2).
- Mixagem final única existe somente com duas ou mais faixas.

###3.8 Pré-renderização — Lainka, OFX, PreRender

- **Lainka/OFX:** efeitos sem equivalente em filtro ffmpeg são
  renderizados frame-a-frame para arquivo `.mov` temporário. Na cópia de
  trabalho, o clip troca `mediaId` — o projeto em edição não é
  modificado — e o efeito é desativado para evitar aplicação dupla.
- **PreRenderSession:** pipe ffmpeg `rawvideo RGBA → ProRes4444` com
  canal alfa. H.264 não possui canal alfa (issue #7).
- Temporários `pierrot-{text,gen,mesa,vel}-*.png` e arquivos de bake:
  remoção em sucesso, falha, cancelamento e encerramento.

###3.9 MediaCache, proxy e capa

- Miniaturas com buckets (pendente, falhou, adiado, epoch, disco).
- Capa embutida (`AV_DISPOSITION_ATTACHED_PIC`) de mp3/m4a/flac lida no
  worker de miniaturas com bucket sentinela (IS-PRT-009).
- Proxy por arquivo com regra de invalidação.

###3.10 Tema — identidade visual

`Theme.cpp` aplica duas camadas: `flatControlStyleSheet` (global, toda
a aplicação — inclui a barra de progresso de22 px com gradiente da cor
primária) e `dialogStyleSheet` (por diálogo). A cor de destaque é
`btnPrimary`, comum ao botão de ação e ao preenchimento da barra. Cor é
identidade; o padrão é único.

---

##4 · Fluxo de pré-visualização

```
posição do playhead na timeline
  → TimelineWidget solicita frame(t)
  → SourcePool assegura clip aberto (proxy quando disponível)
  → FramePipeline solicita a laartman (decodificação com lookahead)
  → PreviewFrames: MesaRenderer aplica transformações, efeitos, transições
  → PreviewWidget pinta
Meta: decodificação adiantada de "corte quente" para latência mínima
```

---

##5 · Fluxo de exportação

```
ExportDialog::startExport
 1. cópia do projeto (o projeto em edição não é modificado)
 2. pré-renders LAINKA/OFX (execução única, comum aos segmentos)
 3. elegibilidade: vídeo, formato diferente de GIF
    → cortarPorContagem(work, 20)
 4a. uma janela → caminho único (inalterado)
 4b. múltiplas janelas → para cada segmento:
       janelar(work, t0, t1) → buildCommand → Capstano::iniciar
       sucesso → renomear .part → final (atômico) → seguinte
       falha → segmentos concluídos preservados (retomada)
 5. todos os segmentos presentes → lista.txt (nomes relativos)
    → concat -c copy
 6. sucesso → remoção de ~/.cache/Pierrot/Pierrot/segments/<fp>/
```

**Retomada:** existência do arquivo final indica conclusão; arquivo
`.part` não qualifica. **Fingerprint** do diretório:
md5(saída + duração + nº de clipes + dimensões + fps + formato) —
configurações distintas não reutilizam material anterior.

---

##6 · Modelo de dados e semântica de tempo

```
Project  { videoTracks[], audioTracks[], mesas[], media[], fps, W×H,
           masterVolume, equalizadores }
Track    { id, clips[], color, reverb/EQ, kfVolume, kfPan, kfMesa* }
Clip     { id, mediaId, pos, in, dur, speed, volume, opacity, fades,
           transition(saida), masks[], kf* (19 superfícies),
           kfSpeed, kfAngle, … }
MesaComposition { trackIds[], câmera (camX/Y/zoom/… + kfCam* ×11),
           motionBlur }
Keyframe { time, value, interp, handles bezier }
```

**Semântica de tempo (invariante de projeto):**

| Grandeza | Base | Evidência |
|---|---|---|
| Keyframes do Clip (transform, crop, volume, máscaras, speed) | relativos — `kfExpr` soma `offset=pos` contra `t` da timeline | `ProjectExporterPriv.h:408` |
| Keyframes da câmera Mesa | absolutos — posição global do playhead | `MesaRenderer.h:26` |
| Keyframes de canvas da faixa (`kfMesa*`) | absolutos — segundos da timeline | `Project.h:989` |
| `kfVolume`/`kfPan` da faixa | absolutos — avaliados pós-`adelay` com `offset=0` | `ProjectExporter.cpp:1309/:1340` |
| `duration()` | derivado de `pos+dur`; não é campo armazenado | `Project.h:1275` |

Varredura completa dos pontos de chamada de `kfExpr`:19 —17 com
`offset=pos`,2 com `offset=0` (faixa). Nenhum outro consumidor de tempo
absoluto no caminho de exportação.

---

##7 · Garantias e invariantes

1. **K ≤ N por execução** — contagem conservadora; corte somente em
   fins de clipe; duração exata por segmento; concatenação sem
   deslocamento.
2. **Processo único** — um `QProcess` de exportação por aplicação.
3. **Parada controlada** — watchdog de8 GB com registro; cancelamento
   preserva segmentos.
4. **Atomicidade** — `.part` → final; existência do final indica
   conclusão.
5. **Integridade do projeto** — exportação opera sobre cópia; temporários
   fora do projeto.
6. **Paridade pré-visualização × exportação** — mesma matemática nos
   dois caminhos.
7. **PTS saneado após mixagem** — `asetpts=N/SR/TB` (§8).
8. **`buildCommand` reproduzível** — mesmo `Project` produz mesmo
   comando (base do teste dourado, F4).

Invariantes acrescentados na revisão1.1 (validação de campo13–14/12):

9. **Motor único de texto** — preview, export e bakes LAINKA/OFX usam
   `renderTextImage`/`textrender`; o `drawtext` saiu do comando emitido
   (medido: `drawtext =0`). Prova: `textoUnicoMotorSemDrawtext`.
10. **Opacidade no domínio do alfa** — constante → `colorchannelmixer=aa`;
    rampa → `fade:alpha=1`; `eq=brightness` proibido (avaliado uma vez
    em `t=0` e em RGB). Medido: D6 (t=543,2) média2,9 →58,0; D4 (t=127,7)
    escuro22% →0%. Prova: `opacidadeAnimadaNoAlfaSemEq`.
11. **Cadeia cobre o último tick** — folga de0,1 s emparelhada em `-t` e
    `trim` das cadeias de vídeo; sem ela o `fps` não emite o último tick e
    o `overlay` com `eof_action=pass` deixa o canvas preto (35 →36 quadros).
    Medido: emendas2,4 e6 limpas. Prova: `cadeiaCobreOTickFinal`.
12. **Teto de threads por filtro** — `-filter_threads` e
    `-filter_complex_threads` ≤ `min(idealThreadCount,8)`, antes dos inputs.
    O default (`núcleos` por filtro) gerou~533 fios em `futex` e travamento
    (0 bytes de I/O). Medido: default = timeout aos300 s;4 =68,6 s;
    8 =53,8 s;12 =49,8 s. Prova: `comandoLimitaThreadsDeFiltro`.
13. **Bake nunca ganha camada de texto** — guarda `ehBake` no
    `buildCommand` e limpeza de `text`/`textResourceId` nas substituições do
    `ExportDialog`; sem isso o texto sai em cima do bake (réplica visível
    só no render, editor correto). Prova: `bakeDeTextoNaoDesenhaTextoEmCima`
    (com controle).

---

##8 · Registro de defeito resolvido — `exit234`

**Sintoma:** segmento interrompido com código234.
**Causa:** primeiro frame proveniente de `amix` com entradas reais
(mp3/mp4 decodificados) chega ao encoder AAC sem PTS;
`DTS = AV_NOPTS −1021` resulta em estouro de int64
(`9223372036854774787`); o muxer aborta com *"non monotonically
increasing dts"*.
**Reprodução:** ambiente isolado; bisect de aproximadamente20 variantes;
determinístico. Fontes lavfi não reproduzem; mp3+mp3 não reproduz;
mp3+mp4 e mp4+mp4 reproduzem.
**Correção:** `asetpts=N/SR/TB` após a mixagem — sem efeito quando não
há defeito (duração e sincronismo preservados, validado em quatro
cenários).
**Conclusão:** diagnóstico fora da aplicação com reprodução integral;
a retomada limitou o impacto ao segmento afetado.

---

##9 · Garantia — suíte de testes (24)

| Grupo | Suítes | Cobertura |
|---|---|---|
| exportação | `tst_exporter`, `tst_export_pipeline`, `tst_encoder` | `buildCommand` (erros, graph grande/pequeno, divisão E2BIG, falha do Capstano, `janelar`/`cortar`) |
| decodificação | `tst_decoder_api`, `tst_packetreader`, `tst_errorconceal`, `tst_realmedia` | contrato Laartman, E/S, concealment |
| pipeline | `tst_sourcepool`, `tst_framepipeline`, `tst_framecache` | pré-visualização, propriedade, cache |
| áudio | `tst_audiofx_dsp`, `tst_lynxdsp`, `tst_audiomixer`, `tst_audio_conform` (2) | DSP, mixer, conform |
| infraestrutura | `tst_proxy_args`, `tst_crashreporter`, `tst_concurrency` | argumentos de proxy, crash, concorrência |

Estado em2026-12-14: **24/24 aprovadas**. Cinco testes dourados
acrescidos em14/12: `cadeiaCobreOTickFinal`, `textoUnicoMotorSemDrawtext`,
`opacidadeAnimadaNoAlfaSemEq`, `bakeDeTextoNaoDesenhaTextoEmCima`,
`comandoLimitaThreadsDeFiltro`. Pendente: F4 ampliação (matriz do
`Relatorio-Lainka-Texto-Exportacao.md` §2).

---

##10 · Números de referência (medidos)

| Métrica | Valor | Origem |
|---|---|---|
| Cadeia do projeto de referência | K=295 overlays,565 entradas, comando de270.068 bytes | log2026-12-1207:29 |
| K=20 a1080p |30 fps (harness do plano);16,5 fps (harness com scale/pad) | medição sintética |
| K=100 a1080p |0,4 fps | medição sintética |
| K=295 integralmente ativo a1080p | **0,267 fps** | medição2026-12-12 |
| Projeto concluído | **921,355989 s,618 MiB,14 segmentos** | ffprobe da saída |
| Taxa observada (novo caminho) | ~55–70 fps, ~2× tempo real | tempos de parede dos logs |
| Fator anterior → atual | ≈230× (29 h →7,5 min) | §8 + §10 |
| Watchdog |8 GB | Capstano |
| Orçamento de cadeia | N=20 (teto prático30) | plano S3 |
| Suítes | 24/24 | ctest |
| Testes dourados (14/12) | 5 novos | `tst_exporter` |
| Render de validação | 15/15 segmentos, 8min06s (base 8min) | log `pierrot-render-20261214-100938` |
| Segmento 1 (47 entradas, 31 overlays) | teto 8 threads: 53,8 s; default: timeout aos 300 s com 0 bytes de I/O | medição 14/12 |
| Comando emitido | `drawtext = 0`, `eq=brightness = 0` | logs 14/12 |

---

##11 · Estado e pendências

| Item | Estado |
|---|---|
| F1 Capstano · F2 Segmentos | Concluído — commit `5bddf4a` |
| F3 execução + retomada + concatenação · barra · correção PTS | Concluído — commits `2de6870`, `f42fdf8` |
| F4 teste dourado | Concluído —5 dourados em14/12 (§9) |
| F5 travamento do motor | Concluído — teto de threads no grafo, medido14/12 (§7 item12, §10) |
| Paridade de exportação (D1–D8) | D1, D2, D3, D4 e D6 fechados e validados em campo; D5 e D7 sem defeito localizado; D8 em aberto (texto4 quadros atrasado em913,333) |
| Suavidade de zoom/movimento | Pendente — próxima branch (medição com `vidstabdetect`; plano em `~/Pierrot-medicoes/relatorios/estado-lote-20261214.md`) |
| Fila de melhorias (reprodução JKL com áudio, undo de2 ações, thumb de áudio, bake just-in-time, validação de estilo) | Pendente — migrada do descartável `Lista-Melhorias-TEMP.md` para o mesmo arquivo de estado |
| Fila de renderização sem segmentação · resumo `fps=` no log · fronteira de velocity | Pendente — polimento |
| Laartman: tratamento do relatório negativo · teste de interface da capa | Pendente |
| Laartman Express (biblioteca separada) | ❌ Cancelado (2026-12-25) — v0.5 superior ao Express; ver ROADMAP |

---

## Anexos — registros históricos (`Arquivos/Relatorios/`)

`Relatorio-Capstano.md` · `Relatorio-Capstano-Contrato.md` ·
`Relatorio-Segmentacao-Plano.md` · `Relatorio-Negativo-Laartman.md` ·
`archive/Relatorio-Estudo-Decodificacao.md` ·
`Relatorio-Audio-Paridade.md` · `Relatorio-Montagem-Pierrot.md`

---

Fim do documento IS-PRT-001 · inkspoty · Revisão 1.1 — 2026-12-14
