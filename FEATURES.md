# Funcionalidades do Pierrot v0.9.1

## Media Pool

- Importe vídeos, áudios e imagens por arraste do sistema ou pelo botão **Importar**.
- Múltiplos arquivos simultâneos com análise assíncrona (não trava a interface).
- Miniaturas com tamanho ajustável.
- **Geradores de mídia** (estilo Vegas): mídia virtual sem arquivo, funciona como fundo/camada — **cor sólida**, **gradiente**, **checkboard** e **ruído (grão)**.
- **Dock Fundos** — biblioteca de **fundos animados**: 25 cards em 4 famílias
  (Clássicos, Retrô, Aero/Frutiger, Água) com **miniatura animada ao vivo**
  (nenhum vídeo é decodificado na UI). Arrastar um card **assa um MP4 de 5 s
  em cache** (`FFmpegEncoder`, libx264, **0,5–1,1 s** na primeira vez) e o
  fundo entra como **mídia comum** — pool, preview, proxy e export passam a
  funcionar sem tratamento especial. Clique duplo insere no playhead; o
  nome do arquivo é um hash de (padrão, cores, tamanho), então arrastar de
  novo é instantâneo e refaz, no mesmo caminho, um arquivo apagado pela
  poda. Menus: **Exibir ▸ Painéis à direita ▸ Fundos** (também sobe no
  workspace **Composição**).
- **Trimmer (in/out)**: ao soltar uma mídia de vídeo na timeline, abre o diálogo Trimmer para escolher o trecho (scrubber, `I`/`O` para marcar in/out, prévia de quadro, tocar). Cancelar aborta a soltura; multi-seleção insere direto. **Desativável** nas Configurações (Qualidade e Timeline ▸ "Abrir o trimmer ao soltar mídia") para inserir direto.
- **Fila de render**: várias exportações (formatos/resoluções/fps diferentes) na fila, rodando em sequência (menu Arquivo ▸ Fila de render…).
- **Correção de cor (Lumetri)**: por clipe (menu de contexto ▸ Correção de cor…),
  com abas **Básico** (exposição, contraste, realces/sombras, brancos/pretos,
  saturação, vibrance, temperatura/tint, filme desbotado, nitidez),
  **Rodas** (Lift/Gamma/Gain RGB), **Curvas** (master + R/G/B) e
  **Vinheta / LUT** (`.cube` 3D + intensidade + mix). Aplicado no preview e
  na exportação (`eq`, `colorbalance`, `curves`, `vignette`, `unsharp`,
  `lut3d`).
- **Analisadores (Scopes)**: painel com waveform, histograma RGB e vectorscope, seguindo o quadro composto do preview (menu Exibir ▸ Analisadores).
- **Explorador de arquivos** integrado (dock): Lugares (Início + SSDs externos), importação por duplo clique, "Importar pasta" ou arraste, modo miniaturas.

## Timeline

- **Multi-faixa**: faixas de vídeo e áudio empilhadas, zoom (Ctrl+roda), rolagem.
- **Thumbnails de vídeo** nos clipes (quadros carregados em thread de fundo).
- **Ondas sonoras** nas faixas de áudio (picos min/max, calculados em thread de fundo).
- **Faixas de áudio independentes**: arquivos com vários streams (OBS/câmera) geram um clipe por faixa.
- **Reordenar faixas** por arraste do cabeçalho.
- **Pastas (grupos)**: arraste faixas para criar/grupos, presets de tamanho (minimizada/normal/grande).
- **Marcadores** na régua (`M` para adicionar/remover na agulha; menu do
  botão direito). Nome automático ("Marcador 1", …) e **balão colorido** com
  o nome dentro da régua (a cor não vaza para a faixa). Paleta de **4 cores**
  — vermelho, azul, amarelo (default), roxo — escolhível ao criar (submenu)
  ou depois (clique-direito sobre o marcador: renomear/cor/excluir); a cor
  é salva no `.Blanc`.
- **Botões de zoom** (`−`/`+`) na régua.
- **Grade de fundo** e **régua de tempo** toggáveis na barra de ferramentas.
- **Região de loop** (arraste na régua; Q ativa/desativa; Delete com ripple ou sem).

## Workspaces (painéis)

- **Workspaces nomeados** no menu **Exibir ▸ Workspaces** (estilo Premiere):
  layout de docks salvo por nome; o layout atual vira o workspace **Edição**.
- **Presets fixos**: **Edição** (timeline + pool), **Áudio** (mixer + scopes),
  **Composição** (Mesa + Pancrop), **Efeitos** (Efeitos + Express + Propriedades),
  **Bancada** (Source + Filtros + Scopes + mixer sob a timeline; inspirado na
  bancada de editorial dos estúdios Disney):
  - **2 telas**: o preview externo abre em tela cheia na secundária como
    monitor de referência.
  - **3+ telas**: janela principal no **centro**, **janela técnica** (segundo
    QMainWindow com Mixer, Efeitos, Express e Analisadores por padrão) na
    tela **esquerda** — menu "Painéis" dessa janela escolhe quais docks moram
    lá (Equalizador, Propriedades, Source, Cor, Texto, Lazzi, Animação,
    Histórico…), e eles continuam docks arrastáveis/tabificáveis; monitor de
    referência em tela cheia na **direita**.
- **Menu Exibir agrupado** por região (esquerda / direita / embaixo).
- Layout persistido entre sessões; **Travar layout** (Ctrl+L) evita arrastar
  painéis sem querer.

## Mesa (composição 2D / 3D leve)

- **Mesa**: canvas de composição estilo After Effects — camadas de faixa com
  posição, escala, rotação, opacidade e blend; câmera animável; keyframes.
- **Modo 3D (AE Classic)**: toggle na Mesa (menu / Propriedades); campos
  `mesaZ`, `camZ`, `camFov`, rotações XYZ. Render 3D completo entra na Fase 1.
- **Malha 3D (.obj)**: Mesa ▸ Nova camada ▸ Malha 3D — importa OBJ como
  camada (faces preenchidas; perspectiva simples com modo 3D ON).
- Criada pelo menu da timeline (**Criar Mesa**); faixas podem ser enviadas
  como camadas.
- Preview e exportação usam o mesmo `MesaRenderer` (paridade).

## Edição de Clipes

- **Mover**: arraste clipes na timeline.
- **Agulha sempre à mão**: clique em qualquer ponto da timeline — inclusive sobre um clipe — move a agulha para o cursor (estilo Vegas; `Ctrl+clique` preserva o playhead).
- **Auto-scroll**: ao arrastar a agulha, a região de loop, mover clipes ou trims para perto de uma borda, a timeline rola sozinha acompanhando o cursor (zona de 32 px à esquerda, 16 px à direita).
- **Selecionar**: clique (ou Shift/Ctrl+clique para múltiplos).
- **Trim**: arraste bordas para aparar.
- **Insert / Overwrite** (Source Monitor): `,` insere o trecho In→Out no playhead (ripple); `.` sobrescreve o intervalo sem deslocar o resto. Alvo = faixa de vídeo/áudio selecionada (ou a primeira desbloqueada).
- **Duplicar**: Ctrl+D.
- **Excluir**: Delete (com ripple configurável).
- **Dividir no playhead**: tecla `S` (apenas clipes selecionados; sem seleção = todos).
- **Cantos de fade**: arraste canto superior esquerdo/direito para fade in/out.
- **Opacidade do clipe** (estilo Vegas): arraste parte superior do clipe de vídeo para cima/baixo.
- **Velocidade do clipe**: ajuste por diálogo (0,1×–4×), com barra de velocidade no cabeçalho.
- **Editor de Velocidade (dock)**: envelope time-remapping por clipe — curva
  velocidade×tempo **bezier** (varinha **Curva** / **B**: clique cria ponto com
  alças; arraste entorta a velocidade), keyframes arrastáveis, base 0,1×–4×,
  Easy Ease (**F9**). Menu do clipe ▸ **Editor de velocidade**. Preview e
  export usam a mesma curva (`clipSrcTime` + pré-render de sequência PNG).
- **Banda de velocidade no clipe (timeline)**: desenho estilo Time Remapping
  do Premiere — curva azul, linha de 1×, losangos de keyframe, rótulos
  **Rápido/Baixo** e %; arrastar o corpo do clipe (abaixo do handle de
  opacidade) sobe/desce a velocidade; **duplo clique** alterna keyframe.
- **Presets de clipe** (estilo Vegas): menu de contexto do clipe — **Salvar Preset…** guarda efeitos/transform/pan-crop/keyframes/áudio num preset nomeado persistente; **Aplicar Preset…** aplica o preset salvo a todos os clipes selecionados.
- **Multicâmera**: selecione ≥2 clipes de vídeo → menu **Criar multicam**. O clipe resultante tem N ângulos (fontes); teclas **1..N** cortam o ângulo ativo no playhead (keyframes step). Preview, Mesa e exportação usam o ângulo ativo.

## Ferramentas da Timeline

| Tecla | Ferramenta | Descrição |
|-------|-----------|-----------|
| `0` | Selecionar | Selecionar/mover clipes |
| `M` | Mover | Mover clipes |
| `R` | Tesoura | Corte livre — **segurar R** ativa, **soltar** volta à ferramenta anterior (hold-to-use) |
| `E` | Envelope | Editar linhas de volume/efeitos |
| `Z` | Lupa | Zoom na região arrastada |
| `B` | Ripple | Trim com ripple (empurra adjacentes) |
| `N` | Rolling | Ajustar fronteira entre 2 clipes |
| `Y` | Slip | Mudar in/out sem mudar posição |
| `Ctrl+U` | Slide | Mover clipe e adjacentes ajustam |
| `W` | Esticar Velocidade | Mudar velocidade para preencher espaço |

## Propriedades por Clipe

- **Volume** (0–200%) e **Opacidade** (0–100%).
- **Velocidade** (0,1×–4×).
- **Fade in/out**.
- **Transformação**: posição X/Y, escala, escala X/Y, rotação, âncora X/Y.
- **Recorte**: crop L/R/T/B — no dock **Pantalone** (viewport com
  gizmos/losango, zoom e nudge; painel de recorte da Mesa).
- **Efeitos de vídeo**: brilho, contraste, saturação, desfoque, preto e branco, chroma key,
  **grão de filme** (intensidade + tamanho, paridade preview↔export via `noise`).
- **Efeitos de áudio**: **EQ Express** (graves/médios/agudos, −12 a +12 dB),
  **Reverb EX** (mix e tamanho, Schroeder) e **Reverb LS** (plate) +
  **Pitch Shift** granular (estágio `LynxDsp`, coexistem) por clipe — DSP em
  tempo real no preview, reproduzidos na exportação (cadeia dry/wet via
  `asplit`/`aecho`/`amix`).
- **Efeitos retrô (pacote Aurora, estilo 80/90)** na categoria Stylize:
  **VHS Simulator** (head switch, tracking, wow & flutter, bleed, dropout,
  OSD), **Game Boy** (paleta DMG + intensidade), **Fantasma de Fósforo**
  (persistência do tubo), **Interlacing 480i** (campo alternado) e
  **PlayStation 1** (quantização 3–8 bits + dithering) — todos com
  paridade preview↔export.
- **Painel Effects (réplica Premiere)**: árvore única com busca — Presets,
  Audio Effects, Audio Transitions, Video Effects (Adjust/Blur/Key/Stylize +
  Third-Party OFX + frei0r), Video Transitions (Dissolve/Wipes) e
  Text/Animation. Duplo clique aplica no clipe; transições gravam
  `transitionType`; texto cria/edita clipe de texto.
- **LAINKA** (stop motion): skip, jitter, flicker, warp, onion skin, dust, scratch.
- **Motion blur**.
- **Plugins OFX** (OpenFX): efeitos de terceiros.
- **Plugins frei0r** (padrão Kdenlive/Shotcut/MLT): o painel Efeitos lista os
  `.so` de `/usr/lib/frei0r-1` (e `PIERROT_FREI0R_PATH`); arraste para o clipe
  e edite no Express. No export, os mesmos efeitos viram filtros
  `frei0r=` no `filter_complex` (requer ffmpeg com `--enable-frei0r`).
  Pacotes típicos: `frei0r-plugins` (Debian/Ubuntu), plugins do Shotcut/Kdenlive.

## Keyframes e Animação

- **Editor de curvas** (dock): splines suaves (cubic bezier), grade, agulha arrastável.
- **Keyframes com alças bezier** para entortar curvas.
- **Easy Ease (varinha)**: botão **Varinha** no Editor de Curvas + **F9** —
  suaviza os keyframes selecionados com handles horizontais (estilo After
  Effects/Premiere). `Ctrl+F9` = Easy Ease In · `Shift+F9` = Easy Ease Out.
  Também no Editor de Velocidade (keyframe sob o playhead).
- **Interpolações**: Linear, Suave, Degrau, Bezier.
  - **Suave (Auto Bezier)** = Catmull-Rom corrigido: controles em `span/3`
    (antes usava span cheio — tangente 3× íngreme, S exagerado que passava
    dos keyframes); par isolado de 2 keys ganha S suave (ease). Desenho do
    editor, animação (`kfValue`) e exportação usam a mesma fórmula.
  - **Varinha/alças**: só keys Auto Bezier recebem alça — Linear/Degrau ficam
    retos (antes, alças "fantasma" convertiam a reta em S ao serem tocadas).
- **Seleção múltipla** de keyframes (Shift/marquee).
- **Pan/Crop com keyframes** sincronizados com o editor de curvas (mesmos dados).
- Painel com seções recolhíveis (Recorte / Zoom e Posição / Rotação).
- Escala X/Y independente, âncora X/Y arrastrável.
- **Safe margins** (title-safe/action-safe) no viewfinder.
- **Âncora visual** (gizmo branco) no viewfinder, arrastrável.
- **Dock "Animação"** (presets de keyframes): aplica presets aos clipes
  **selecionados** na timeline (tempos escalados pela duração real; as props
  tocadas são substituídas). **48 presets em 6 grupos**:
  **Entradas** (12: pop elástico, slides, quedas com bounce/squash, giro,
  cortina vertical, fades, semear estilo AE), **Saídas** (8: pop,
  direcionais, encolher/girar, dissolve), **Câmera (Ken Burns)** (6: Push In,
  Pull Out, pans L/R, subida suave, Dr. Holandês — duração inteira), **Idle
  (laço)** (8: respiração, wiggle, flutuação, pêndulo, órbita, pulso/latida,
  deriva lenta, tremida), **Efeitos** (8: giro 360/180, impacto, flip
  horizontal, squash & stretch, zoom por cortes, flicker, estroboscópio) e
  **Elásticos** (6: Slam Elástico, Salto Elástico, Recoil, Estalo, Estica e
  Some, Mola (laço)), com `KfElastic`/`KfBounce`/`KfBack`.
  Cada preset tem **miniatura animada estilo Vegas Pro**: simulação em clipe
  dummy 1920×1080 redesenhada em loop a ~30 fps (timer único só roda com o
  dock visível), com fantasma de repouso e ícone play que orienta rotação e
  deformação — preview antes de aplicar: **fileiras de 3 colunas sem espremer**
  (mínimo do card = sizeHint; rolagem horizontal se faltar espaço) e a
  miniatura só **reproduz com o mouse sobre ela** (em repouso mostra um quadro
  estático representativo; ao sair, volta ao repouso).

## Clipes de Texto

- Clipe de texto independente (animável: transform, opacidade, fades, keyframes).
- Editor dedicado (fonte, cor, contorno, fundo, posição).
- Cópia unificada/compartilhada estilo Vegas.

## Modos de Composição por Faixa

12 modos de blend: Normal, Screen, Multiply, Overlay, Darken, Lighten, Softlight, Hardlight, Difference, Addition, Subtract, Exclusion.
- Opacidade de faixa (0–100%).

## Preview e Reprodução

- Reprodução em tempo real com seek frame-a-frame.
- **Shuttle JKL** (Vegas): `J` retrocede, `K` pausa, `L` avança; repetir acelera (1×→2×→4×). Áudio silencia fora de 1× dianteiro.
- **Áudio** (Qt Multimedia, via libswresample).
- Composição multi-faixa no preview (blend, opacidade, fades, cor sólida).
- **Transições** (dissolve, wipes 4 direções + 4 diagonais) no preview e exportação.
- **Program Monitor** (central): transporte no monitor, quadro anterior/próximo, loop, qualidade de preview, rótulo `Program: <projeto>`. Timecode **posição / duração**, chip `720p`/`4K` no canto, **faixa de scrub arrastável** sob o vídeo (região de loop sombreada + **picotes dos marcadores nas suas cores**), sombra suave atrás do quadro e tela vazia com dica. Zoom/qualidade/margens lembram entre sessões.
- **Source Monitor** (dock, estilo Premiere): duplo-clique na Central de Mídias abre a mídia aqui; `I`/`O` marcam In/Out; **Insert** (`,`) insere o trecho no playhead empurrando os clipes seguintes; **Overwrite** (`.`) sobrescreve o intervalo no playhead.
- Qualidade de preview configurável (resolução de decodificação).
- Sincronização A/V pelo relógio do áudio (slew suave, correção de drift).
- **Relógio de áudio** como mestre para evitar dessincronia.
- **Partida de play quente**: o backend de áudio é inicializado no startup e o decoder/conform do clipe sob a agulha são aquecidos quando ela para (debounce) — o 1º play sai sem freeze. Latência medida com `PIERROT_PLAY_DEBUG=1`.

## Mixer (dock)

- **Faders por faixa** de áudio e vídeo (vertical, 0–200% com escala dB).
- **Pan** por faixa (knob rotativo, equal-power).
- **Volume master** com fader dedicado.
- **Mute / Solo** por faixa.
- **VU meters** em tempo real com **peak hold** (barra LED, gradiente verde→amarelo→vermelho).
- Volume master e pan aplicados no preview e na exportação (.Blanc).
- Visual escuro estilo Vegas Pro.
- Acessível via menu **Exibir → Mixer**; layout persistido entre sessões.

## Atalhos de Teclado

| Tecla | Ação |
|-------|------|
| `Espaço` | Reproduzir / pausar |
| `J` / `K` / `L` | Shuttle JKL: retroceder / pausar / avançar (repetir acelera) |
| `Enter` | Pausar e voltar ao cursor |
| `S` | Dividir clipe no playhead |
| `D` | Excluir o clipe imediatamente antes da agulha |
| `F` | Excluir o clipe imediatamente depois da agulha |
| `Delete` | Excluir clipe selecionado |
| `←` / `→` | Mover agulha 1 frame |
| `Alt+←` / `Alt+→` | Deslocar clipes selecionados |
| `Home` / `End` | Ir para início / fim |
| `U` / `G` | Desagrupar / agrupar clipes |
| `Ctrl+Z` / `Ctrl+Y` | Desfazer / Refazer |
| `Ctrl+S` | Salvar projeto |
| `Ctrl+O` | Abrir projeto |
| `Ctrl+I` | Importar mídia |
| `Ctrl+E` | Exportar vídeo |
| `Ctrl+D` | Duplicar clipe |
| `Ctrl+roda` | Zoom da timeline |
| `Ctrl+clique` | Alternar marcador / multi-seleção |
| `Q` | Ativar/desativar loop |
| `Shift+V` | Mostrar/ocultar linha de volume/envelope da faixa de áudio |
| `1`–`9` | Multicam: cortar para o ângulo N no playhead |
| `I` / `O` | Source Monitor: marcar In / Out |
| `,` | Inserir trecho do Source no playhead (Insert) |
| `.` | Sobrescrever timeline no playhead com o Source (Overwrite) |

Atalhos configuráveis em **Configurações ▸ Atalhos do teclado**: clique num
atalho e pressione a nova combinação. Perfis: o **Padrão (Pierrot)** é o
único embutido; a **engrenagem** ao lado do seletor cria/gerencia perfis do
usuário (salvar como novo, atualizar, renomear, excluir, exportar/importar
arquivo). O perfil ativo é restaurado na próxima abertura.

## Idioma

- **Português (Brasil)**, **English** e **日本語** (Ajustes ▸ Interface ▸
  Idioma). O app inteiro é traduzido — menus, diálogos, mensagens e atalhos
  (inglês: 1271 entradas, 100% de cobertura; japonês: 1183 entradas), com os
  `%1`… preservados. O japonês também troca a fonte da interface pela pilha
  de gothics japoneses (em qualquer tema). Requer reiniciar o app.
- Tradução **embutida em C++** (`src/ui/core/EnTranslator`,
  `src/ui/core/JaTranslator`), sem `lupdate`/`.qm`: string sem tradução
  aparece no original em pt-BR. A fonte fica em `tools/i18n/`
  (`gen_en.py`/`gen_ja.py` regeneram as tabelas no `.cpp`;
  `extract_strings.py` extrai as strings do código e `check_i18n.py`
  verifica cobertura e integridade).

## Temas

- Temas embutidos: **Escuro** (padrão), **Claro (Final Cut)**,
  **Ridge Racer (R4)** e **Japan 95**.

## Tema por paleta (.pierrot-theme)

- **Tema completo** (Ajustes ▸ Interface ▸ Tema por paleta): define as cores
  semânticas de `ThemeColors` (`chave = #RRGGBB`, ~96 chaves). Cobre o app
  **inteiro** — inclusive o que é desenhado por código (timeline, playhead,
  monitor, gráficos, docks, botões) — porque alimenta a paleta, que é lida
  pelos stylesheets gerados, pelo `QPalette` e pelos `paintEvent`. Chaves
  ausentes herdam do tema embutido. Importar… / **Exportar tema atual…** /
  Remover / Abrir pasta. Requer reiniciar o app.

## Undo/Redo

- Ilimitado (snapshots, Ctrl+Z / Ctrl+Shift+Z / Ctrl+Y).
- **Painel Histórico de Edições** (Exibir ▸ Histórico de Edições): lista os passos com nome da operação (dividir, excluir, colar, agrupar…); clicar em um passo salta o histórico para ele (undo/redo em bloco).

## Salvar/Abrir

- Formato `.Blanc` (JSON). Abre projetos `.ovp` legados.
- **Salvamento automático** configurável (intervalo em minutos).
- Janela e painéis lembrados (geometria, docks).

## Exportação

- **MP4** (H.264/AAC), **MKV** (H.264/AAC), **WebM** (VP9/Opus).
- Resolução e FPS configuráveis.
- **Exportação segmentada (Capstano)**: um único processo ffmpeg por app,
  watchdog de 8 GB com parada controlada, log por segmento e **retomada**
  (segmento já gravado é pulado); barra de progresso.
- Composição multi-faixa (overlay + blend).
- Efeitos, chroma key, fades, textos (drawtext), velocidade, opacidade.
- Mix de áudio com volume por clipe.
- Texto renderizado como mídia PNG transparente.
- Animações de transform/rotação coerentes com o preview.

## Estabilidade

- **Relatório de crash**: backtrace + infos em `~/Pierrot-crash-*.txt`, aviso na próxima abertura.

## Arquitetura

```
src/
  main.cpp                    Ponto de entrada
  version.h                   Versão do projeto
  CrashReporter               Relatório de crash (backtrace + infos do sistema)
  models/Project              Modelo: mídia, faixas, clipes + serialização JSON
  laartman/                  Motor de codecs v0.5 em camadas (só decode):
    Decoder.h/.cpp             L3 fachada pública (único header de fora)
    core/                      L1+L2 motor congelado: FFmpegDecoder*, ErrorConceal
    io/                        L0 demux congelado: Demuxer, PacketReader (I/O threaded)
  colombina/ffmpeg/          Política L4: SourcePool, FramePipeline, FrameCache, MediaCache, FFmpegEncoder
  colombina/export/          ProjectExporter + Capstano (processo ffmpeg único, watchdog8 GB, segmentos)
  playback/                  PlaybackEngine + PlaybackHost (transporte/relógio)
  ui/mesa/PantaloneWidget    Dock de recorte (viewport com gizmos, zoom, nudge)
  ui/audio/LynxDsp           Reverb LS (plate) + Pitch Shift granular
  ui/TimelineWidget           Timeline interativa (drag, corte, trim, zoom, reordenação de faixas/pastas, presets de estilo)
  ui/GraphEditorWidget        Editor de curvas (keyframes, splines bezier, interpolações)
  ui/PancropWidget            Pan/Crop com keyframes sincronizados com o editor de curvas
  ui/MediaPoolWidget          Painel de mídia com arrasto do sistema e para a timeline
  ui/PreviewWidget            Preview + reprodução (AudioMixer integrado)
  ui/SourceMonitorWidget      Source Monitor dock: In/Out + Insert/Overwrite (Premiere)
  colombina/frei0r             Host frei0r (plugins Kdenlive/Shotcut/MLT)
  ui/ExportDialog             Diálogo de exportação com progresso
  ui/ProjectSettingsDialog    Resolução e fps do projeto
  ui/EffectsWidget            Painel de efeitos com abas Vídeo/Áudio (internos + OFX + EQ/Reverb/LynxDsp)
  ui/ExpressWidget            Expressões e atalhos
  ui/AudioEffectsDialog       Diálogo de efeitos de áudio por clipe
  ui/FileBrowserWidget        Explorador de arquivos (dock, Lugares + miniaturas)
  ui/SettingsDialog           Configurações gerais + atalhos configuráveis
  ui/TextEditorDialog         Editor de texto para clipes de título
  ui/TransformDialog          Diálogo de transformação (posição, escala, rotação)
  ui/TitleBar                 Barra de título personalizada (janela de boas-vindas)
  ui/WelcomeWindow            Janela de boas-vindas (projetos recentes, novo projeto)
  ui/ClickLogger              Logger de cliques (debug)
  ofx/OfxHost                 Host OFX (Property/Parameter/ImageEffect/Memory/MultiThread/Message/Progress suites)
  ofx/OfxPluginManager        Scanner e loader de plugins .ofx
  ofx/OfxRenderer             Renderização via plugins OFX
  MainWindow                  Janela principal + undo/redo + salvar/abrir + persistência de geometria/layout
```
