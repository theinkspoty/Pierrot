# Aparencia — spec de aparência (estudo Vegas → Pierrot)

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

---

##4. Estudo de aparência (2026-12-09) — a lógica por trás da beleza

> Estudo visual dos6 prints úteis para o passe da `feature/aurora`.
> Princípio do passe: **polir o nosso estilo, não copiar o Vegas** — o que
> segue aqui é a *lógica* (por que parece sólido), não os pixels.

###4.1 A regra de ouro: cor = identidade, não decoração

Cada faixa do Vegas tem **UMA cor** e ela aparece em **todos** os lugares
da mesma trilha — chip numérico do header, waveform, faixa do mixer,
keyframes:

| Cor (aprox.) | Papel |
|---|---|
| azul `#4A90D9` | trilha1, seleção de tree, botão ativo da toolbar |
| amarelo `#E6C235` | trilha2 |
| verde `#4CAF50` | trilha3 + zona segura dos meters |
| vermelho `#D94A4A` | trilha4 + record |
| laranja `#E67E22` | trilha5 + keyframes de volume |
| roxo `#9B59B6` | trilha6 |
| ciano `#3DD0E1` | trilha7 + keyframes de pan |

**Efeito:** olhando a timeline você sabe *de relance* onde está cada
coisa; o mesmo no mixer. Nada de cor aleatória por elemento.

###4.2 Paleta e superfícies

- Fundo neutro escuro **quentinho** (não azulado): janela ≈`#1E1E1E`,
  painéis ≈`#232323`, timeline ≈`#1A1A1A`;
- Separação por **borda de1px escura** (`#000`/`#3A3A3A`) — sem sombra,
  sem gradiente: painéis são "blocos encaixados";
- Texto em **3 níveis**: valor = branco `#FFF`, label = cinza `#A0A0A0`,
  desabilitado = `#666`. Só3 — nunca4.

###4.3 Tipografia e densidade

- **Base10–11px** para quase tudo (labels, valores, botões M/S);
- **Timecode grande** (≈26px) só nos2 pontos que importam (topo da
  timeline e monitor) — o resto é minúsculo;
- **Densidade alta sem poluir**: header de faixa ≈50px com4 "linhas"
  (chip+nome / Vol+slider / Pan / botões); toolbar com ≈40 ícones de
  ~16px em botões de ~24px;
- Regra aparente: **linha de conteúdo = ~18–20px**, respiro entre
  grupos = ~4px. Nada de padding generoso.

###4.4 Estados (hover/seleção/ativo) — discretos e previsíveis

- **Hover**: leve clareamento + aparece um affordance (`⋯` na tree, `⋯`
  no badge) — o hover *mostra ação*, não só muda cor;
- **Seleção** (tree/row): azul saturado `#3399FF` na linha inteira,
  texto branco — padrão Windows, todo mundo entende;
- **Ativo** (ferramenta/transport): azul **cheio** com ícone branco — o
  estado ativo é inconfundível;
- **Record**: ponto vermelho. Único vermelho "vivo" da UI.

###4.5 Elementos que dão a cara

1. **Filmstrip** dentro do clipe de vídeo (miniaturas repetidas) —
   densidade visual que diz "isto é vídeo";
2. **Waveform saturado** por cima do fundo escuro do clipe (nunca cinza
   apagado);
3. **Badge `fx⋯`** discreto no canto inferior direito do clipe — sempre
   no mesmo canto, sempre do mesmo tamanho;
4. **Keyframes losango coloridos POR propriedade** em lanes com o nome
   da propriedade (§2.1);
5. **Curva de automação** desenhada por cima do waveform com losangos da
   mesma cor da curva (§2.2);
6. **Meters** com gradiente verde→amarelo→vermelho e escala dB com ticks
   — o mesmo gradiente no mixer, no master e no preview;
7. **Color wheels**: interior preto, anel arco-íris (cônico), ponto
   branco + crosshair — inconfundível, e a Technicolor já tem as rodas
   (comparar: se a nossa tem cara parecida, manter).

###4.6 Docks — anatomia (Vegas × Pierrot)

**No Vegas** (prints `ss_5b2a`, `ss_a077`, `Frame_491400`):

1. **A tab É o título** — quando há várias docks agrupadas, não existe
   barra de título separada: a aba de texto no **rodapé do grupo**
   (assinatura Vegas: Explorer | Project Media | … embaixo) identifica o
   painel ativo. Inativo = cinza `#888`, ativo = branco, **sem caixa,
   sem fundo** — só o texto;
2. **Barra de ações interna** (≈24–28px) quando o painel precisa de
   cabeçalho: título/ícone à esquerda + ações pequenas à direita
   (`fx Event FX: Clip 002` ⟳⋯, `RGB Parade ⚙`, Explorer com nav +
   breadcrumb). Nunca uma barra "de janela" cheia;
3. **Contenido ocupa a altura toda** — sem margem morta; a densidade é
   do conteúdo, não do cromo;
4. Separação = **1px escuro**, sem sombra, sem borda grossa.

**No Pierrot** (`MainWindowDocks.cpp`):

- `QDockWidget` padrão com **barra de título QSS** (`QDockWidget::title`,
  cores `dockTitleBg/Text/Hover` já existem no tema) + botões float/close;
- **Abas no TOPO do grupo** (`setTabPosition(… North)`) — decisão
  registrada em comentário (item6 do roadmap: o Qt por padrão pode jogar
  a tab pra baixo em grupos baixos);
- `AllowTabbedDocks + tabifyDockWidget` já agrupa tudo (Efeitos+Express,
  Graph+Velocidade+Pivot, Mixer+EQ…).

**Delta do passe (aurora) — sem mudar a anatomia:**

| Item | Estado | Ação |
|---|---|---|
| Tab do grupo | herda QSS genérico do `flatControlStyleSheet` | padronizar: texto11px, inativo `#888`→cor do tema, ativo branco, **sem caixa**, padding uniforme (mesma receita da dock de efeitos que já refiz) |
| Barra de título | existe, estilizada | conferir ALTURA ≈24–28px e respiro igual em todas; hover = `dockTitleBgHover` (já tem) |
| Posição da tab | topo (nossa escolha) | **manter** — é decisão nossa, não defeito; Vegas usa rodapé, Premiere topo |
| Botões float/close | QSS ok | hover coerente com o resto (o mesmo cinza do `ctrlHover`) |
| Densidade do conteúdo | varia por painel | nos painéis densos (Express/ClipProperties), linha ≈18–20px como na tabela4.7 anterior |

###4.7 O que NÃO copiar

- Tree estilo Windows clássico com pastas amarelas (o Vegas é herdado
  disso; nosso design system já é melhor);
- Borda/toolbar "antiga" (barras3D) — mantemos o flat escolhido;
- Menus nativos do sistema (temos QSS próprio).

###4.8 Tradução para o nosso passe (aurora)

| Lógica do Vegas | Nosso alvo | Onde |
|---|---|---|
| cor = identidade da faixa | conferir se chip+waveform+mixer usam a MESMA cor da faixa; senão, unificar | Timeline/Mixer |
| base10–11px,3 níveis de texto | escala de fonte no Theme (matar os9 tamanhos soltos) | `Theme.h` |
| linha ≈18–20px, respiro ≈4px | alturas de linha iguais nos painéis densos | Express, ClipProperties |
| estados discretos + affordance | hover/foco/seleção únicos no `flatControlStyleSheet` | `Theme.cpp` |
| timecode grande só onde importa | já temos; conferir tamanho/contraste | Monitor/Timeline |
| badge `fx` no mesmo canto | ideia #17 (funcional — fica pra0.9 com a aurora) | clipe |
| meters iguais em todo lugar | gradiente+escala únicos no tema | Mixer/Master |
