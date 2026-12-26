# Ideias do usuário (backlog)

> Acervo das ideias/sugestões do dono do projeto — eu anoto aqui na hora que
> ele solta. Status: 🆕 nova · 🔧 em estudo/implementação · ✅ entregue ·
> 📋 planejada (relatório próprio). Convenção: toda ideia vira entrada
> aqui; quando vira código, o status muda e o commit/relatório é linkado.

---

##✅ Entregues

1. **Unificar clipes** (compound estilo Vegas) — "pega um e outro, renderiza
   num clipe só, o OFX pega nos dois e é mais leve". Flatten com preview de
   perda (OFX/frei0r dentro são perdidos no bake). Commit `8c0a5d9`
   (menu "Unificar seleção em clipe…").
2. **Central de mídia sem repetição** — reimportar pasta/arquivo que já está
   no projeto não duplica mais (dedupe por caminho + aviso de ignorados).
   Commit da leva (MediaPoolWidget::importPaths).
3. **OFX "não cai pra camada de baixo"** — transparente do efeito compõe
   com as camadas de baixo (prop PreMultiplication + restauração do alfa da
   entrada). Relatorio-Ofx-Alfa.md.
4. **Lainka/OFX/frei0r/efeitos em clipes de texto** — texto de primeira
   classe nos efeitos (L6). Relatorio-Texto-Lainka.md.
5. **Escala estilo Vegas** ("Maintain Aspect Ratio = No" → estica pra
   preencher) — botão "Preencher quadro (esticar)" nas propriedades.
   Relatorio-Enquadramento-Aspecto.md (Opção B).
6. **Reverb "não é profissional"** → caminho A escolhido (convolução + IR +
   presets); base `ReverbIr.h` entregue, núcleo pendente.
   Relatorio-Reverb-Plano.md.

##🆕/🔧 Em estudo

7. **Minimizar o cabeçalho de faixa estilo Vegas** (2026-12-09) — encolher
   o header numa tira fina p/ ver mais faixas. Fato do estudo: a largura é
   **fixa** `kHeaderW = 150` constexpr (`TimelineWidget.h:36`, "estilo
   Premiere") usada em TODO o hit-test/paint (TimelineDrag*.cpp) — vira
   estado variável + ação de alternar (duplo-clique no header ou menu);
   persistir em QSettings.
8. **OFX host v2** (compatibilidade "nível Vegas") — plano fechado em
   Relatorio-Ofx-Host-V2.md: P0 crash (addr2line pendente) → P1
   GetClipPreferences + profundidade honesta + RoD + IsIdentity → P2
   BeginSequenceRender (temporais) → P3 tiles/threads/cache.

##📋 Na fila (planejadas)

9. **Reverb — núcleo**: ConvReverb particionada (usa fftRadix2) +
   `afir` no export + dropdown de presets (Relatorio-Reverb-Plano §4).
10. **Undo "volta2 ações"** — diagnóstico fechado (Relatorio-Undo-2-Acoes),
    instrumentação `PIERROT_UNDO_DEBUG` entregue; correção estrutural
    (padronizar em pré + motor restaura-e-popa) na fila.
11. **S2 tremida** — O1 (nearest-even) entregue; O2 (bake estilo bobinas) /
    O3 (supersample) para o salto de qualidade completo.
12. **S3 áudio** — de-click do export (tick nos cortes); teto do master
    (clip vs limiter) adiado pelo usuário.
13. **A3 loudnorm** — decisão a/b/c pendente (recomendação: b).
14. **Mídias duplicadas já existentes** — comando "limpar duplicadas
    (manter a usada)" (não automático: clipes referenciam ids).
15. **Efeitos básicos × OFX dentro de "unificar"** — bake perde OFX/frei0r
    (aviso atual); v2 = rodar os pré-renders no projeto temporário.
16. **Passe de aparência nível Vegas — ALVO v0.9** (decisão do usuário
    2026-12-09: "melhorar o nosso na versão 9"). **Mapeamento pronto em
    `Aparencia.md`** (prints em `~/Pierrot-medicoes/referencias-vegas/`):
    Vegas é "sólido e bonito" por coerência — paleta escura consistente,
    densidade alta sem poluir, contraste nos pontos certos. Base nossa já
    existe (tema Japan95, paletas, themeColors()); falta o passe: alturas
    de linha iguais, tipografia padronizada, estados hover/foco, ícones no
    mesmo estilo.
17. **Badge `fx`/⋯ no canto de cada clipe** (abre efeitos/propriedades
    dali — estilo Vegas, `Aparencia.md` §2.4). **✅ VISUAL
    ENTREGUE** (descoberto2026-12-09): `TimelinePaintClips` já pinta
    badges na **base direita** do clipe — `FX` laranja, `3D`, multicam
    `MC a/b` e speed `1.61×`, com fundo escuro arredondado (paridade
    Vegas). **Resta:** o **clique** (abrir efeitos/propriedades dali) —
    é lógica, decidir se entra na aurora ou vira0.9 funcional.
18. **Curva de automação arrastável NA faixa** (Bézier sobre o waveform,
    sem abrir dock — `Aparencia.md` §2.2).
19. **Keyframes em lanes com cor POR PROPRIEDADE** (losango colorido =
    property identity de relance — §2.1). **✅ ENTREGUE** (lasanha da
    branch `vegas-tracks-visual`, descoberto em2026-12-09):
    `drawKeyframeDiamonds` pinta13 propriedades com cores distintas
    (opacidade branca, escala azul, rotação roxa, volume verde…) em
   2 lanes alternadas; linha do envelope sincronizada com a cor da
    propriedade (mesma cor do losango). **Resta:** rótulo do nome da
    propriedade na lane (estilo Vegas "Brightness and Contrast").
20. **Waveform tingido com a cor da faixa** (§2.3) — **✅ ENTREGUE**
    (mesma branch): corpo no tom ESCURO da cor da faixa + onda no tom
    CLARO do mesmo matiz (paleta Vegas, TimelinePaintClips).
21. **Botões visíveis no Express: × e olhinho** (pedido2026-12-09):
    "um X visível pra poder excluir o efeito e um olhinho visível pra
    ativar/desativar". **Achado:** os dois botões JÁ existem no código
    (`closeBtn` × remove e `eyeBtn` ◉/◉ alterna — ExpressWidget ~845–890)
    mas estão `background:transparent; border:none` — **só aparecem com
    hover**. O passe = deixá-los sempre visíveis (versão sutil: borda/
    fundo discreto no repouso, hover mantido). Encaixa na aurora (só
    QSS/paint).

##🆕 Ideias — inspiradas no Vegas Pro 2027 (2026-12-25)

> Update do Vegas 2027.0.2 (GPU export, VST3 scan, fixes) + Vegas 2027
> (cor, renders rápidos, AI masking, auto-captions; IA offline). Cruzado
> com o roadmap do Pierrot.

39. **Auto-captions / STT** — legenda automática **offline** com
    `whisper.cpp`; gap registrado no ROADMAP ("Speech-to-text — zero");
    a IA do Vegas 2027 também é offline. **Prioridade alta.**
40. **Exportação por GPU** — NVENC/QSV/VAAPI-encode no `buildCommand`
    (hoje VAAPI só no decode); ganho grande de render, esforço
    moderado. **Prioridade alta.**
41. **Color management** — `colorspace` no projeto + conversões
    preview/export (sem ACES completo); evita divergência 709/HDR.
42. **Máscaras animadas por luma/key + bezier** — variante leve do
    "AI masking" do Vegas; motor já existe (`QPainterPath` preview +
    `geq`/`mask` export); Fase 2 do roadmap.

43. **Fundos animados** (dock nova) — evolução dos **Geradores de mídia**
    que já temos (cor sólida, gradiente, checkerboard, ruído — todos
    **estáticos**): geradores com **movimento** no tempo (gradiente que
    desliza, ruído que pulsa, varredura, partículas de fundo). Mídia
    virtual sem arquivo, como os atuais, mas com keyframes/loop.
    *Pendente de definição do dono:* se é gerador animado, biblioteca de
    loops/texturas prontos, ou os efeitos retrô (CRT/VHS) como camada de
    fundo. Anotado em 2026-12-26 — **não existia em nenhum doc**.
    **✅ ENTREGUE (2026-12-26) — dock "Fundos"** (`fundosDock`): o dono
    escolheu **biblioteca de loops prontos**, não gerador com parâmetros.
    Decisões travadas: **bake em mp4** via `FFmpegEncoder` (1º usuário de
    produção dele) para virar **mídia comum** — pool/preview/export
    funcionam sem uma linha de código nova e sem exceção de paridade
    preview↔export; **loop fixo de 5 s**; **dock novo** com miniatura
    animada. v1: **25 cards em 4 famílias** (Clássicos, Retrô,
    Aero/Frutiger, Água), 15 padrões. Arquivos: `colombina/render/
    BackgroundPatterns` (funções puras, quantizadas para a grade de
    quadros — `draw(0) == draw(5)` byte a byte), `BackgroundBaker`
    (bake + cache `CacheLocation/backgrounds/` com poda de 64 + nome por
    hash), `ui/panels/FundosDock` (cards + arrasto manual estilo pool) e
    `tests/tst_backgrounds` (determinismo, fechamento do loop, bake→probe).
    **Medido**: bake de 1280×720 leva **0,5–1,1 s** (plasma é o mais
    caro); cache torna o 2º arrasto instantâneo. *Limitação*: a poda é
    por contagem e não sabe o que um projeto aberto referencia — fundo
    podado com o projeto fechado perde a fonte, mas o arrasto do mesmo
    card refaz o arquivo no **mesmo caminho**.

**Evitar por ora:** VST3 host (adiado, JACK/PipeWire depois);
ProRes RAW / SDI/NDI (nicho, caro).

**Ordem de ataque sugerida:** smart render (já no roadmap P4) → #39
captions → #40 export GPU. Todos seguem a regra da paridade
preview↔export.

---

## 📼 Direção RETRÔ80/90 (do dono,2026-12-10)

> "A minha edição tem como base VHS e videogame antigo — estética anos
>80/90. No Vegas eu usava muito efeito que simulava isso; quanto mais
> nostálgico, melhor. O que a gente pode colocar no Pierrot que
> lembre isso?"

**Já temos (DNA pronto):** PSX (PS1), TV Simulator (CRT), LAINKA
(Super8), Film Grain, Glow (neon), Flicker, Wave (wow&flutter),
partículas6 tipos,48 presets, aba Looks, tema Japan95.

24. **VHS Simulator** (NativeFx — o maior sonho; SPEC APROVADA): tracking
    noise (banda descendo), dropouts, vazamento cromático horizontal,
    wow&flutter, head-switch (rodapé), OSD `PLAY ▶` + contador —
    determinístico por frame, entra em Stylize + Express + serialização.
25. **Partículas anos90**: sparkle com rastro, warp speed, pixel/blocos
    (combina com o PSX), confete, faísca de rastro longo — tipos novos
    no sistema de partículas já pronto.
26. **Presets "Retrô"** (AnimPresetDock — keyframe + efeito juntos):
    Glitch VHS, Entrada Estrela90, Explosão8bit (usa a fragmentação),
    Roll CRT, Zoom Punch80, Título Neon, PRESS START piscando.
27. **Looks/LUTs no Technicolor** (aba Looks já existe): VHS, Betamax,
    Super8, Camcorder90, Gameboy, CRT, Dreamcast (paleta vivida),
    N64 (empastelado).
28. **Transições retrô** (molde das atuais): glitch com ruído,
    dissolve granulado, corte pra fita, **desligar CRT** (linha branca
    colapsando), **troca de canal** (estático + rolagem), **rebobinar**.
29. **CRT profundo** (TV Simulator +): curvatura de bulbo, máscara de
    fósforo (trinos RGB), bloom.
30. **PS1 aprofundado**: **resolução baixa + upscale nearest**
    (320×240 — o export já tem nearest) + **wobble affine** (textura
    nadando — a marca registrada); frame12fps = preset do LAINKA hold.
31. **N64**: cor **5-bit + dither** (empastelado), **névoa de
    distância** (bruma Mario64), borrão AA suave, wobble (compartilha
    com o PS1).
32. **Dreamcast**: **interlacing480i** (campo alternado em movimento),
    preset de paleta vivida, modo640×480 limpo.
33. **Game Boy**: **4 tons de verde (DMG) +160×144**, paletas Game Boy
    Color (variantes), **grade de pixels LCD**.
34. **SNES/Mega Drive**: **Mode7** (chão girando — Mario Kart/F-Zero),
    faixa de cor por scanline (DMA stripe).
35. **Atari/ZX/8-bit**: **color clash do ZX** (cor por célula8×8),
    pixel gigante +12 cores (TIA), **borda de carga ZX** (loading
    stripes — como transição).
36. **Fantasma de fósforo** (CRT ghost/trail): o rastro da imagem em
    movimento — persistência do tubo.
37. **Macroblocks** (DivX/YouTube2000s): artefato de compressão em
    blocos — retrô digital.
38. **Texto/OSD**: `PRESSIONE INICIAR` piscando (attract mode),
    contador de score, título neon — presets de texto (TextRender).

**Áudio (menção — fica na oficina):** bitcrush/chiptune, AM radio,
wow&flutter de fita, crunch12-bit.

**Política:** tudo vive na aurora (vira main só na0.9 — não risco a
0.8); cada item = molde existente preenchido (TV Simulator → VHS,
partículas → tipos novos, aba Looks → receitas, transições → molde
atual). Ordem de ataque: VHS → Game Boy → fantasma de fósforo →
interlacing → PS1 nearest → N64… (fácil→difícil, tudo em fila).

---

## 🎯 Polimento pedido (dono,2026-12-12)

> "a única coisa que me incomodou... foi o **Pantalone**, a parte de
> **recorte** e algumas coisinhas, mas nada que um pouco de revisão e
> polimento não resolva" — trabalhou o vídeo do canal com a aurora.

- [x] **Pantalone** (dock `ui/mesa/PantaloneWidget`) — **bloco 0.9.1
      ENTREGUE** (commits13–19/12): P1 pisos, P2 gizmos + losango, P3
      zoom, P5 nudge, P12 instrumentação de peso do viewport (`a4abf88`,
      `4c25afe`, `be8d569`, `d6f776e`) + repaginação visual (`be8d569`);
- [ ] **Recorte** (crop): revisar o fluxo de crop de clipe;
- [ ] **"Coisinhas"** — dono vai enumerar ao longo da edição; anotar
      aqui conforme aparecerem (lista viva).

**Ordem:** bloco de polimento do Pantalone em curso (0.9.1); revisão do
fluxo de crop é o próximo alvo.

---

## 🔒 TRAVAR a parte de renderização (dono, 2026-12-12)

> "depois que a gente resolver tudo e estiver **estável**, vamos trancar
> essa parte do render pra não mexermos mais viu, lembre disso… pra ser
> meio que **imutável**."

**O que entra no travamento** (quando o dono mandar): o pipeline de
exportação/render — `ProjectExporter::buildCommand` + os runners
(ExportDialog, RenderQueue, Unificar) + o caminho de decode used no
export. Depois de travado: **não se mexe** sem pedido explícito do dono.

**Condição para travar:** o render do projeto grande (276 clipes,
921s) exportar do início ao fim sem falha e sem vazamento — ainda
**pendente** (ver estudo de vazamento abaixo).

**Como travar (sugestão, decidir na hora):**
- [ ] teste de regressão que congela o contrato: `buildCommand` gera o
      comando esperado (golden test) — qualquer mudança quebra o teste;
- [ ] comentário de cabeçalho nos arquivos entrando na área travada:
      "ÁREA TRAVADA — alteração só com aprovação do dono";
- [ ] entrar na checklist do `comita` da próxima release.

---

## 🎛️ PRINCÍPIO — Render com "delicadeza de hardware" (dono, 2026-12-12)

> "a gente precisa criar um sistema de rolagem, tipo as bobinas
> magnéticas do VHS… o porto seguro da renderização, porque precisamos
> de estabilização. a renderização é muito delicada, assim como as fitas
> VHS e o vídeo K7 tinha que ser delicado com ela. a gente tem que fazer
> nosso software se comportar com a delicadeza de um hardware. esse
> vazamento de quase29 GB, se fosse uma fita cassete, já teria sido
> arruinada."

**O que isso significa em engenharia** (a metáfora mapeia certinho):

| Mesa de fita | No nosso render |
|---|---|
| Bobina de fornecimento | 19 telas + 565 inputs |
| Bobina de recolhimento | encoder/mux |
| **Capstan + rolo de pressão** (define a velocidade) | **limite de frames enfileirados** |
| **Braço de tensão** (sensor que freia) | aviso `100 buffers queued` |
| Traçado controlado | hoje: puxa à vontade até OOM |

**Achado que confirma o diagnóstico:** o FFmpeg *tem* o braço de tensão
(`avfilter_graph_set_max_buffered_frames`) e ele vem **desligado**
(`filter_buffered_frames[] = {0}` → `if (limit <= 0) continue`). O aviso
de "100 buffers queued" existe e o código só faz `warning_limit *= 10` —
**silencia o próximo aviso em vez de frear**. Sensor ligado na buzina,
não no capstan.

**Regra (candidata a constituição do render):**

- [ ] **Nenhum estágio do pipeline pode ter buffer ilimitado.** Todo
      fornecedor tem teto; se não tem, é pra ser colocado.
- [ ] **Tensão é sinal de velocidade, não de falha.** Se a fila aperta,
      reduz a velocidade — não espera estourar.
- [ ] **Parada controlada > OOM kill.** O OOM *rasga a fita*; um
      watchdog que freia a ~8 GB é *parar o capstan* (a ordem
      `ordem-debug-memoria-3.md` já exige watchdog antes de rodar).
- [ ] **Rolagem em seções = porto seguro.** Segmentar a renderização
      faz cada pedaço pronto ficar **no disco**: falha no70% perde **um
      segmento**, não a fita inteira. É o mesmo motivo do Kdenlive
      renderizar em *chunks*.

**Ligação:** isto é pré-requisito do **TRAVAR o render** (bloco acima) —
um render travado precisa de memória **garantida**, não de sorte.

### Nome: **Capstano** (dono, 2026-12-12)

> "capstano, que tal?"

O motor de render **isolado** se chama **Capstano**.

- **Raiz técnica:** é o *capstan* — a peça que define a velocidade de
  toda a mesa de fita, e que **falta** no nosso render (por isso o
  vazamento de29 GB);
- **Mundo do projeto:** entra na família da commedia
  (`Pierrot · Colombina · Pantalone · Capstano`) — mesma cadência,
  coerente com a identidade do projeto;
- **O que nomeia:** não é um utilitário, é o **porto seguro** — o
  componente dono da tensão, do teto de memória e da parada controlada.

**Escopo do Capstano (para o isolamento):**
- [ ] monta o plano de render (**com teto de buffer por construção**);
- [ ] é o **único** dono do `QProcess` (hoje são **3 runners**
      duplicados: `ExportDialog`, `RenderQueueDialog`, `TimelineWidget`
      — cada um com start/erro/progresso próprios);
- [ ] emite eventos: progresso, **tensão** (profundidade da fila),
      aviso, concluído, falhado;
- [ ] **controle de admissão** — recusa começar se o orçamento não fecha;
- [ ] **parada controlada** (freio) em vez de OOM kill;
- [ ] parse de progresso do ffmpeg **uma vez só** (hoje duplicado em
      `ExportDialog:512` e `RenderQueueDialog:279`).

**Status:** princípio anotado; a primeira aplicação é a flag
`-filter_buffered_frames` (teste em `ordem-debug-memoria-3.md`).

---

## 🔬 PRINCÍPIO — Derivar do físico, não copiar (dono, 2026-12-12)

> "precisamos nos basear em coisas **físicas** e transformar a sabedoria
> deles em código e **não copiar de alguém**."

**A regra:** antes de adotar uma solução de outro editor, perguntar
*"qual **mecanismo físico** ela modela?"* — e derivar daí. **Extrair o
mecanismo, nunca a solução.**

**Por que derivar do físico funciona:**

1. **A física já resolveu as restrições** — nenhum sistema físico permite
   buffer infinito (cano tem diâmetro, reservatório tem parede). Desenhando
   do físico, **o limite é inerente**, não remendado depois.
2. **Solução física é testada há décadas** — a coluna de vácuo do IBM
   funcionou70 anos; um truque de software esperto vale até o próximo
   caso de borda.
3. **Peça física tem nome e função única** — um capstan faz **uma** coisa.
   Isso vira componente com contrato claro, e **só o que se entende por
   mecanismo pode ser travado**.
4. **Falha física é visível** — fita arrebentada é óbvia; software falha
   em silêncio. Emprestar estrutura física **compensa a opacidade**.

**Por que copiar falha:** leva-se o **sintoma** deles sem o **contexto**
deles. O chunking do Kdenlive faz sentido no modelo *pull* do MLT; copiar
pra passada única do ffmpeg pode não servir. E fica-se com código cujos
**modos de falha se desconhece**.

**Suporte teórico — Lei das Abstrações Vazas (Spolsky):** *"toda
abstração não-trivial vaza."* Chamar `ffmpeg` parecia abstração limpa —
**vazou**: o buffer sem teto passou por baixo. Por isso o físico tem que
ficar **por baixo**: é o único jeito de saber **onde a abstração vaza**.

**Prova de que é prática, não slogan** (esta sessão):

| Não fizemos | Fizemos |
|---|---|
| Copiar o MLT do Kdenlive | Ler o **fonte do FFmpeg** → `if (limit <= 0) continue` |
| Imitar o pipeline deles | Usar a **estrutura da fita** como lente da fila |
| Seguir exemplo alheio | Chegar na **coluna de vácuo IBM** por analogia |

**Checklist:**
- [ ] Toda solução vinda de fora passa pela pergunta: *qual mecanismo
      físico ela modela?* — se não responder, não adota.
- [ ] Nomear peças pelo que **fazem** (Capstano), não pelo que **são**
      de terceiros (`RenderManager2`).
- [ ] Testar contra a **realidade** (o projeto grande exportando), não
      contra o **exemplo** (parecer com o Kdenlive).

**Ligação:** é a metade *"de onde vem"* do princípio da **delicadeza
de hardware** acima — uma define **o que** o render deve ter, esta
define **de onde** essas coisas vêm.

---

## 📖 DEPOIS DO ALPHA — Relatório central da estrutura + comparativo VHS (dono, 2026-12-12)

> "a gente deveria depois criar um relatório central com pontos legais,
> explicando a estrutura do software. podemos criar um relatório
> comparativo com o sistema de VHS. mas isso a gente deixa pra quando
> sairmos do alpha, porque vai estar melhor pra fazer."

**Por que adiado (motivo do dono):** em alpha a estrutura ainda se mexe
(Capstano por construir, render por travar, features entrando). Relatório
de estrutura escrito agora documenta **alvo em movimento** e fica obsoleto
na primeira mudança. **Depois do alpha** o documento descreve algo real.

**Quando:** na saída do alpha — junto (ou antes) do **TRAVAR o render**,
porque o travamento é justamente o momento em que a estrutura **para de
mexer**.

**O que deve conter (semente — ir adicionando):**
- [ ] visão geral da estrutura do Pierrot (camadas, módulos, por que
      `laartman` é congelado, o que é `colombina`);
- [ ] o **mapa VHS ↔ código** (a tabela do princípio da delicadeza,
      expandida: capstan, braço de tensão, embreagem, fecho de gravação,
      dual-capstan, fim de fita);
- [ ] a **coluna de vácuo do IBM** como mecanismo — por que "nossa fila
      é uma coluna sem vidro";
- [ ] os **dois princípios** (🎛️ delicadeza + 🔬 derivar do físico) e a
      sua origem nesta conversa;
- [ ] o **Capstano**: escopo, por que foi isolado, o que ele garante;
- [ ] "pontos legais" — as ideias boas que nasceram do hardware
      (a fita) e viraram código;
- [ ] **Relatorio-Kdenlive-Renderizacao.md** como referência do caminho
      *pull* (não copiado, só estudado).

**Formato sugerido:** `Arquivos/Relatorios/Relatorio-Estrutura-VHS.md` —
é material permanente, entra no repo.

**Status:** adiado por decisão do dono. Não esquecer na saída do alpha.

**Sintoma:** o kernel derrubou o programa no meio do export do projeto
grande. Logs: `~/Vídeos/pierrot-render-20261212-*.log`.

**Fatos levantados (para o agente do estudo):**
- O ffmpeg **nascia** (o fix do E2BIG/`-filter_complex_script` funcionou:
  0 ocorrências dessa opção, **3** `-filter_complex`, graphs
  `graph 0/1/2` mapeando p/ `h264_nvenc` + `aac`);
- **0 linhas de progresso** (`frame=`) em **todos** os logs — morreu
  antes do 1º frame sair; arquivo de saída com **0 bytes**;
- último log (`072927`): 12082 linhas, parou às **07:32:12**;
- aviso no log: `[buffer @ …] 100 buffers queued in graph 0 input from
  stream 0:0, something may be wrong`;
- máquina: 31Gi RAM, **6,6Gi de swap usados** (pressão de memória
 发生eu);
- **hipótese principal:** o export usa **565 inputs** `-i` + vários
  `-f lavfi color=…` de 921s (um deles `8560x1606,format=rgba` ≈ 55MB
  por frame) — tudo aberto de uma vez na inicialização do ffmpeg;
- **hipótese2:** a divisão do graph em **3 `-filter_complex`** (meu fix)
  criou dependências entre graphs e quebrou o backpressure — o aviso de
  "100 buffers queued" aparece justo num input de graph 0. Só aparece
  em projeto grande; testes pequenos passaram (saída byte-idêntica).

**A investigar:** quem consumiu a memória (ffmpeg × Pierrot), se é o
número de inputs/lavfi, se é a divisão do graph, e a correção.

---

## Registro de estilo da documentação (2026-12-12, pedido do dono)

- **Tom de manual:** frio, direto, declarativo. Sem emojis, sem primeira
  e segunda pessoa, sem exclamações, sem metáforas lúdicas.
- Aplica-se a `documentação/` (camada normativa) e a todos os relatórios
  novos.
- Formato: frases curtas; estado por palavra ("Concluído", "Pendente"),
  não símbolo; números sempre medidos e rastreáveis.
- Registros históricos de sessão em `Arquivos/Relatorios/` mantêm o
  formato de diário salvo pedido específico de normalização.
