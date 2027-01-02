<div align="center">
<img src="assets/pierrot-banner.png" alt="Pierrot" width="100%">
<br><br>
<img src="assets/pierrot-icov9.png" alt="Pierrot" width="140">
<h1>Pierrot v0.9.1 alpha</h1>
<p><strong>Aurora update</strong></p>
<p>Editor de vídeo simples para Linux — workflow rápido, sem complexidade.</p>
<a href="https://github.com/theinkspoty/Pierrot/actions/workflows/ci.yml"><img src="https://github.com/theinkspoty/Pierrot/actions/workflows/ci.yml/badge.svg" alt="CI"></a>
<img src="https://img.shields.io/badge/Qt6-requisito-4ec9b0" alt="Qt6">
<img src="https://img.shields.io/badge/licen%C3%A7a-GPL--3.0-green" alt="GPL-3.0">
<img src="https://img.shields.io/badge/C%2B%2B17-Qt%20Widgets-5c8de0" alt="C++17">
</div>

> **Este app é para uso pessoal.** Não é ambicioso nem quer substituir nenhum
> software — o foco é o meu próprio uso: um workflow estável que eu conheço do
> **Windows**, agora no **Linux**.

O estilo vem do **Sony Vegas Pro** e **Final Cut Express (2003)**,
desenvolvido **exclusivamente para Linux**, escrito em
**C++** com **Qt Widgets** e **FFmpeg** (decodificação em processo + exportação via CLI).

A ideia do editor é: ser otimizado e ter um fluxo de trabalho rápido,
pra vídeos sem complexidade, pra uso meu.

<div align="center">
<img src="assets/Captura_de_tela.png" alt="Pierrot" width="700">
</div>

## Recursos em destaque

<table>
<tr>
<td width="170" valign="top"><img src="assets/pierrot-mascote.png" alt="Mascote do Pierrot — Join me!" width="170"></td>
<td valign="top"><ul style="margin:0; padding:0; font-size:16px">
<li style="padding:18px 0"><strong>Timeline</strong> rápida com In/Out, multicâmera e time remapping.</li>
<li style="padding:18px 0"><strong>Correção de cor profissional</strong> por clipe + <strong>12 modos de blend</strong> por faixa.</li>
<li style="padding:18px 0"><strong>Mesa</strong> de composição 2D/3D leve (transform, câmera, malha <code>.obj</code>).</li>
<li style="padding:18px 0"><strong>Efeitos</strong> nativos + hosts <strong>OFX</strong> e <strong>frei0r</strong>.</li>
<li style="padding:18px 0"><strong>48 presets de animação</strong> e Graph Editor de keyframes.</li>
<li style="padding:18px 0"><strong>Efeitos retrô</strong> — VHS, PlayStation 1, Game Boy e Interlacing 480i, com cara de fita e console (estética anos 80/90).</li>
<li style="padding:18px 0"><strong>25 fundos animados</strong> em loops prontos de 5 s, assados em mp4 e soltos na timeline como mídia comum (dock Fundos).</li>
<li style="padding:18px 0"><strong>Render que não perde progresso</strong> — exportação em segmentos com retomada; caiu no70%, você continua de lá, não do zero.</li>
<li style="padding:18px 0"><strong>Três idiomas</strong> — Português, English e 日本語.</li>
</ul></td>
</tr>
</table>

## Especificações

| Item                | Detalhe                                                     |
|---------------------|-------------------------------------------------------------|
| Formato de projeto  | `.Blanc` (JSON; salvamento assíncrono + backup rotativo). Carimba o **grupo de versão** — projetos de grupo mais novo são recusados, mais antigos são convertidos |
| Exportação          | MP4 (H.264/AAC), MKV (H.264/AAC), WebM (VP9/Opus)          |
| Resolução           | configurável (padrão 1920×1080)                             |
| Quadros/s           | configurável (padrão 30)                                    |
| Taxa de áudio       | 48 kHz (exportação)                                         |
| Correção de cor     | por clipe: exposição, realces/sombras/brancos/pretos, sat/vibrance, temperatura/tint, Lift/Gamma/Gain, curvas RGB, vinheta, LUT `.cube`, nitidez |
| Efeitos por clipe   | vídeo: brilho, contraste, saturação, desfoque, P&B, chroma key, máscaras, motion blur, texto, LAINKA + hosts **OFX** e **frei0r**; áudio: EQ Express e Reverb EX |
| Fluxo de edição     | Source Monitor (In/Out, Insert/Overwrite), **multicâmera** (teclas 1..N), **Editor de Velocidade** (time remapping bezier) |
| Mesa (composição)   | camadas com transform/blend + câmera e malha `.obj` (3D leve) |
| Blend por faixa     | 12 modos + opacidade de faixa (0–100%)                      |
| Animação            | 48 presets + Graph Editor de keyframes (bezier)             |
| Idiomas             | Português, English, 日本語                                   |
| Temas               | prontos (incl. **Japan 95**) + temas por paleta `.pierrot-theme` |
| Zoom da timeline    | 2 px/s – 4000 px/s                                          |
| Fonte               | C++ (Qt Widgets) + FFmpeg (libav*)                          |

Para a lista completa de funcionalidades, veja **[FEATURES.md](FEATURES.md)**;
para as novidades de cada versão, veja **[CHANGELOG.md](CHANGELOG.md)**.

## Dependências (Ubuntu/Debian)

```bash
sudo apt install cmake g++ pkg-config ffmpeg \
    qt6-base-dev qt6-multimedia-dev \
    libavformat-dev libavcodec-dev libavutil-dev libswscale-dev libswresample-dev
```

`cmake` ≥ 3.16, `g++` com C++17 e `ffmpeg` no `PATH` (usado na exportação).

> **Qt6 é requisito.** O código usa APIs que só existem no Qt6 e não compila com Qt5.

## Compilar

```bash
cd Pierrot
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/pierrot
```

## Como usar

1. Clique em **Adicionar** no painel Mídia e escolha seus arquivos.
2. Arraste um item da lista para uma faixa de vídeo (ou áudio) na timeline.
3. Mova a régua (clique na parte superior) para posicionar o playhead.
4. `S` divide o clipe na posição do playhead; `Delete` remove o selecionado.
5. **Arquivo → Exportar…** (Ctrl+E) para gerar o vídeo final.

<p align="center">
  <img src="assets/pierrot-anim-thumb.png" alt="Pierrot" width="760">
</p>

## Agradecimentos e inspirações

Pierrot é inspirado em **2 programas**: **Sony Vegas 8** e **Final Cut Express
2003** — totalmente escrito pra Linux, para uso pessoal, baseado nas ferramentas
que eu acho úteis.

As referências desta seção foram estudadas para **entender como um editor de
vídeo funciona** — nada foi copiado. O Pierrot é escrito do zero, sob GPL-3.0;
o crédito é pela ideia, não por código.

Agradecimentos especiais a **Gumduck**, por ajudar a desenvolver o áudio e
features.

### Inspirações de produto

- **DaVinci Resolve** — organização por categorias nas configurações e o visual
  de cor/timecode.
- **Blender** — o HUD de transformação do canvas Mesa.

### Efeitos

**Efeitos nativos.** Efeitos que eu tinha desenvolvido para o **Vegas**
como `.ofx` e que agora são **nativos** no Pierrot — feitos para aumentar a
velocidade do meu trabalho: tudo acontece dentro do editor, sem exportar
para processar em outro programa.

**Inspirados em hardware.** Os efeitos retrô do pacote **Aurora** emulam
aparelhos e padrões reais de videogame e televisão — os nomes dos
parâmetros são os dos artefatos do aparelho:

- **Videofita VHS** (`VHS Simulator`, Ideia #24) — o que um **aparelho de VHS**
  faz com o sinal: chave de cabeça (*head switch*), *tracking*, *wow & flutter*,
  *bleed*, *dropout* e OSD — é de lá que vem a cara suja do efeito (os nomes
  dos controles são os dos artefatos: `vhsHeadSwitch`, `vhsTracking`,
  `vhsWow`, `vhsBleed`, `vhsDropout`, `vhsOsd`);
- **Nintendo Game Boy** (Ideia #33) — a paleta de tons e a intensidade do
  handheld (`gbPalette`, `gbAmount`);
- **PlayStation 1** (Ideia #30) — quantização de cor de3 a8 bits e
  dithering (`psxBits`, `psxDither`), como a primeira PlayStation fazia;
- **Televisão 480i** (`Interlacing`, Ideia #32) — campo entrelaçado do SD/CRT.

### Estudos que moldaram decisões técnicas

- **Kdenlive** — estabilidade: a prioridade é **não perder trabalho** (backup
  rotativo do `.Blanc`, save assíncrono, teste real de export, crash reporter).
- **Filmcraft** e **Oliver** — reprodução de vídeo: arquitetura do pipeline de
  playback e do monitor (decodificação em processo, threads de render).

### Motor de codecs — Laartman

O **Laartman** (`src/laartman/`) é o motor de codecs do Pierrot: `Decoder`,
`FFmpegDecoder`, `Demuxer` e `PacketReader`, organizados em **camadas L0–L3**,
com **VAAPI em execução**. **Versão atual: v0.5** (registrada em
`PIERROT_LAARTMAN_VERSION`, `src/version.h`) — a anterior foi v0.4, o
congelamento das camadas L0–L3.

Desde o congelamento ele **só decodifica** — pool, prefetch e escolha de
qualidade são política do Pierrot (`Colombina`, L4). **v0.5 foi uma revisão
pontual dentro do congelamento** (a superfície `Decoder.h` não mudou — teste
`facadeHeaderExposesNoOwnership`), com duas correções:

- **VAAPI em runtime**: ligar/desligar "Decodificação por hardware" nas
  Configurações passou a valer **sem reiniciar** o app — decoders já abertos
  mantêm o que negociaram no `open()`, novos opens obedecem, e reativar limpa
  o auto-cura (`s_hwBroken`), então um driver problemático não vira saída
  permanente;
- **Peaks de áudio por bucket** (`frameBuckets()`): o min/máx passou a ser
  acumulado por amostra em cada bucket — a waveform ficou **contínua** (antes
  era a "penteira" com buracos entre frames) e o autogain (percentil p95)
  calcula sobre dado honesto.

Contrato mantido desde v0.4:

- fachada pública `Decoder` congelada (L3): sem posse/lease/política no header;
- **contrato de leitura substituível** (`MediaReader`) e **desfecho tipado**
  por quadro — Ok/Eof/Cancelled/Error, sem adivinhar a partir de imagem nula;
- vídeo com **contexto de demux próprio** + thread de leitura à frente
  (`PacketReader`, buffer limitado) — disco lento não para o decode;
- áudio independente do vídeo (PTS, sem cadeia de mutex cruzada);
- VAAPI com auto-cura, detecção VFR e ocultação de erro (último quadro bom);
- cancel cooperativo em todo `frame()` (aborta em ~20 ms, progresso preservado);
- **paridade preview↔export** verificada por teste automático sobre mídia
  decodificada.

Cobertura medida: `tst_decoder_api`, `tst_packetreader`, `tst_errorconceal` e
`tst_realmedia` —4 das24 suítes da suíte `ctest`.

> **Laartman Express cancelado** (decisão de 2026-12-25): a **v0.5** ficou
> superior ao que o Express prometia (VAAPI em runtime, waveform contínua,
> contratos L0–L3 congelados com testes de fachada) — sem mudar o embasamento
> nem exigir repo separado. IS-PRT-003.

### Execução de renderização — Capstano

O **Capstano** (`src/colombina/export/Capstano.*`) é o **dono único do
ffmpeg** no Pierrot: um só `QProcess` por aplicação, criado uma vez e
reutilizado em toda exportação — é ele que executa os comandos montados
pelo `buildCommand`.

O nome vem do **transporte de um VCR (videocassete)**: no playback, a
velocidade da fita é definida só pelo capstan — eixo com rolo de pressão,
servo travado na fase da trilha de controle (um pulso por quadro). É a
mesma posição no sistema: **um único ponto detém o processo**.

Papéis:

- **propriedade do processo**: nenhum outro ponto do código cria ffmpeg;
  parada e reinício passam por ele;
- **parada controlada**: watchdog de8 GB com registro no log e cancelamento
  que **preserva os segmentos já gravados**;
- **log por segmento**: `Segmento N/15 (início → fim)`,
  `Segmento N/15 concluído` e o resumo `já gravado — pulado` quando o
  segmento já existe — é o que permite **retomar** um render interrompido
  sem reprocessar o que já está pronto (15 segmentos por render no projeto
  de referência);
- **interface única de erro**: a saída do ffmpeg vira linhas no log do
  diálogo de exportação, com o `EXIT=` no fim de cada execução.

## Licença

Pierrot está sob a **GPL-3.0**. É uso pessoal, mas o código é aberto — se
alguém quiser forkar, é só fazer.

- Texto completo: [LICENSE](LICENSE) (GPL-3.0).
- Copyright (C) 2026 **theinkspoty**.
