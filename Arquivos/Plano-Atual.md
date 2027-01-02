# Plano atual (fila viva)

> "Vai anotando o que a gente vai fazer" — documento VIVO: a fila em ordem
> de ataque, atualizado a cada entrega (status + commit). Ideias completas
> em `Ideias-usuario.md`; planos técnicos detalhados nos relatórios.

**Atualizado em:** 2027-01-02 — **release v0.9.1 fechada** (65 commits desde
o v0.9.0alpha, CHANGELOG completo); pendências organizadas pra **0.9.2**.

---

## 🔀 Política de merge (decisão do dono,2026-12-10)

- **0.8.x (main) = SÓ correções de bug** que forem aparecendo — nenhum
  visual novo entra na linha de patch;
- **0.9 = visual** (a `feature/aurora`): o visual vive aqui até fechar;
- **aurora → main: só quando a0.9 fechar** — **branch de longa duração**
  (don: "vai acabar só lá pro ano que vem; temos tempo") — sem pressa,
  iteração completa: rascunho → refino → build → print → comita;
  **✅ A 0.9 FECHOU** — PR #18 mesclada (093f8b9); a aurora continua em
  **0.9.1** (branch segue ativa para o bloco seguinte);
- **main → aurora: puxar quando a0.8 publicar fix** que tocar arquivo
  compartilhado (Theme.cpp, TimelinePaint*, MainWindow*) — barato agora,
  evita a reconciliação grande no fim. Se os arquivos não colidirem,
  nem precisa puxar.

## 🧭 Constituição visual (palavras do dono,2026-12-09)

> "Todos os detalhes do Vegas são coerente — é isso que vamos fazer no
> Pierrot: criar a personalidade dele, refinar até estar coerente, **nada
> parecer gambiarra ou temporário**. Colorido e chamativo, mas amigável
> aos novos usuários. A aparência é o que chama usuário, e o que o
> usuário gama é **coerência**."

Diretrizes de execução:
1. **Nada temporário** — se existe, foi desenhado (sem remendo);
2. **Coerência acima de tudo** — mesma escala, mesma cor, mesma
   história em todo canto da UI;
3. **Colorido e chamativo, mas amigável** — cor informa (identidade de
   faixa/propriedade), não decora;
4. Detalhe minúsculo importa — o usuário vai olhar cada um.

---

## 🏁 Marco alcançado: release `Pierrot 0.9.0 alpha` PUBLICADA (2026-12-18)

- **41 commits desde a v0.8** (PR #18 com31 +10 na main) — a maior
  atualização até aqui; ver CHANGELOG.md;
- Tag `v0.8.0alpha` anterior em `21c2b0f` (PR #17, CI verde,23/23 testes);
- Artefatos: AppImage + tar.gz + rpm + pkg.tar.zst (verificados);
- **Regra do git:** main = release; correções entram via PR; visual via
  `feature/aurora`;
- **App hoje: v0.9.1 alpha** (README) — bloco 0.9.1 em produção.

## 🌅 `feature/aurora` — ATIVA (visual, bloco 0.9.1)

**Contrato:** só QSS/paint/layout — nada de lógica, export, áudio ou
modelo. Build + testes verdes a cada marco; merge periódico com a main.
**Princípio do usuário (2026-12-09):** *"melhorar o nosso, sem jogar fora
o nosso estilo — polir, não reinventar."*

**Specs fechadas:** `Aparencia.md` §4 (estudo de aparência:
regra da cor, paleta, tipografia10–11px/3 níveis, estados, docks —
§4.6, anti-padrões §4.7, tradução §4.8).

### Fases da aurora

1. **Fase1 — Escala tipográfica no Theme** ✅ **ENTREGUE** (QSS:5
   degraus, matou o9pt; Fase1b: QFont→constantes,9 arquivos; paint
   fracionário documentado como hierarquia própria).
2. **Fase2 — QSS global de estados** ✅ **ENTREGUE** (zero hex hardcoded
   em stylesheet; Mixer ganhou campos nomeados; AnimPreset no tema).
3. **Fase3 — Reforma específica Tier1** ✅ **ENTREGUE** (Express:
   inputs background-only + focus restaurado + tabs estilo efeitos;
   Propriedades: radius2 + focus no combo; Mixer = veredito: identidade
   própria, sem reforma; abas de dock sem elide — nomes completos).
4. **Block view** ✅ **ENTREGUE** (faixa fina/clipe estreito → bloco de
   cor da faixa; losangos somem em clipe fino) + **corpo SEMPRE colorido**
   (pedido do usuário: "clips sem thumb ficam escuros" — sem miniatura o
   clipe vira bloco vivo tom0.52).
5. **#19 completo** ✅ (linha do envelope sincronizada + rótulos de
   propriedade nas lanes) · **#20** ✅ (já entregue).
6. **Retrô 80/90 entregue na0.9** ✅ — **VHS Simulator** (#24, `cd8caba`),
   **Game Boy** (#33) + **Fantasma de Fósforo** (#36) (`8f96201`),
   **Interlacing480i** (#32) + **PlayStation1** (#30, `psxBits`3–8 +
   dither) (`77089ca`).
7. **Bloco 0.9.1 — EM PRODUÇÃO** (commits13–19/12):
   - **Editor de curvas** — reestruturação visual V1–V6 + elide (`e3eec13`);
   - **Configs** — S1 Ajustes + PJ1/PJ2 config do projeto + higiene i18n
     (`650742e`);
   - **Pantalone** — P1 pisos, P2 gizmos + losango, P3 zoom, P5 nudge,
     P12 instrumentação de peso do viewport (`a4abf88`, `4c25afe`,
     `be8d569`, `d6f776e`);
   - **Preview** — V7a prioridade na barra inferior (`a4abf88`);
   - **i18n** — pares EN/JA (`32d91a9`).
8. **Alvos Tier2 novos (dos prints do usuário,13:2x):**
   - **Mixer** — meters pretos em repouso, layout esparramado, labels
     `- dB` colados (print `mixer… precisa melhorar`);
   - **Technicolor** — título duplicado, sem campos R/G/B+reset↺ por
     seção, espaço morto (print `parte das rodas`);
   - **slider com trilha gradiente** estilo Event FX + **fx browser com
     categorias** — candidatos a ideia nova (comparativo Vegas).

9. **Polimento pendente (dos rascunhos do dono —2026-12-10):**
   - **Fiação do Technicolor**: VegasCurveWidget → filtro no preview/
     export (paridade) — callbacks onLive/onCommitted já prontas;
   - **Aplicar do QLineEdit do Pantalone**: confirmar Enter/foco-out →
     setValue, Esc cancela, deleteLater (risco de widget órfão);
   - **Cores de superfície no tema**: fundo da thumb do MediaPool
     (`18,20,24`) → themeColors(); gradientes/arte do AnimPreset =
     identidade (mantidos);
   - **Taper do slider do header** unificado com o fader do Mixer
     (0dB:50% vs76%);
   - **Mini-escala dB** do header com marcas reais (hoje "0"/"dB" soltos).

### Ideias visuais da aurora

- **#16** (passe de aparência) = carro-chefe;
- **#19** keyframes cor por propriedade + **#20** waveform tingido =
  paint puro — **✅ ambos ENTREGUES** (branch `vegas-tracks-visual`);
- **#17** badge fx e **#18** curva arrastável = têm clique/lógica →
  **visual do #17 ✅ entregue**; clique + #18 DISCUTIR se entram na
  aurora ou viram funcional da0.9.

## 🔧 Oficina `refactor/audio-sistema` — fila do0.8.x

1. **Crash P0 (OFX em texto)** — ⏳ **bloqueado no `addr2line` +
   nome do plugin** (usuário). Sem ele ou sem guard: não fechar.
2. **#7 cabeçalho de faixa minimizável** — `kHeaderW=150` fixo →
   estado + alternância + QSettings (funcional, pronto p/ atacar);
3. **#9 Reverb núcleo** — ⚠️ **mudou**: a convolução (`ConvReverb`+`afir`)
   foi **revertida** (`dc4c62c`, base pra reestruturação segura); o caminho
   entregue foi **Reverb LS (plate) + Pitch Shift granular** (`LynxDsp`,
   `tst_lynxdsp`) coexistindo com o Reverb EX. Reavaliar o que resta;
4. **#10 Undo estrutural** (pré + restaura-e-popa §5);
5. **#11 S2 resto** (O2 bake / O3 supersample);
6. **#12 S3 de-click no export**;
7. **#14 limpar mídias duplicadas** (comando);
8. **#15 unificar v2** (pré-renders OFX no projeto temporário);
9. **#8 OFX host v2 restante** — RoD (adiado) + P3 (performance).

## ⏳ Suas decisões (travam)

- **#13 A3 loudnorm** — escolher a/b/c (recomendação: b);
- **Teto do master** (granulado): clip vs limiter (adiado);
- **addr2line do crash + nome do plugin**;
- **#17/#18** entram na aurora ou ficam pra0.9 funcional?;
- **Teste de trabalho bruto** do checklist (`plano-teste-trabalho.md`).

## ⚠️ Atenção: workspace precisa de revisão (2026-12-27)

Os perfis de trabalho (**Edição / Áudio / Composição / Efeitos / Bancada**)
foram levantados para revisão — pontos que apareceram ao auditar
`MainWindowWorkspace.cpp`:

- **Preset "Edição" contradiz o próprio comentário**: diz *"timeline
  grande, pool à esquerda, resto fechado"* mas faz
  `show(m_graphDock, true)`. Veio assim desde o refactor `d308cb6` —
  decidir se é intencional (quer o graph aberto) ou bug herdado;
- **ToolsDock ignorada nos presets**: só `show(m_toolsDock, true)`, nunca
  define largura. Quem cresceu a dock mantém o tamanho errado em
  **qualquer** preset (agora travada em38, mas o preset não a restaura);
- **`splitDockWidget` nos presets Áudio e Bancada**: alternar entre eles
  refaz o split — verificar se acumula ou estabiliza;
- **Alturas**: só o Edição mexe em altura (`timeline220` vertical);
  os outros só definem largura.

## ⏳ Temporário — valores NÃO validados visualmente (2026-12-27)

Escolhidos **por cálculo**, sem build rodando. Validar com `ctest` +
inspeção visual e ajustar se precisar:

| Onde | Valor | Cálculo |
|---|---|---|
| `MainWindowActions` | toolsDock: eixo travado em **38px** (coluna→largura / faixa→altura) + **scroll** na paleta | barra =32 (botão30 + padding2) +6 de folga; scroll via `QScrollArea` quando as16 ferramentas não cabem |
| `MainWindowActions` | arte do Sobre **240px** | retrato1000×1500 →240×360 ao lado do texto |
| `README.md` | mascote **170px** + lista **padding18** | alturas casadas:529 vs526 |
| `README.md` | captura **700px** sozinha no topo | proporção1.90 |
| `MainWindowActions` | Sobre em **2 colunas** | `<table>` fora do tr() — não testado em runtime |

Nenhum desses foi visto rodando. Se algo ficar estranho, é ajustar o
valor da tabela — a lógica por trás (centralizar, casar alturas, placeholder
em vez de macro) continua válida.

## ✅ Entregue na v0.9.1 (2027-01-02)

- **Text Animator** estilo AE/Motion — Range Selector por caractere/palavra/
  linha, preview **e export** (sequência image2),8 presets na categoria
  *Texto (incompleto)*. Pendências: `Blur In`, ligar OFX/Mesa (hoje1 PNG).
- **Regressões corrigidas**: card atravessando a régua (`IntersectClip`),
  roda da paleta (QScrollArea pura + vertical fixo), oscilação do vídeo com
  texto (centro em double nos dois caminhos), marquee/agulha/cabeçalho.
- **Dock de Ferramentas**: scroll,38px, e **seleção múltipla movendo junto**
  na troca de faixa (delta igual, nada empilha).
- **Express/OFX**: Fase 0 (C1 parcial, C2, C4, A5, A6), C3, A10, A12, C5,
  `ExportBake` (a fila agora exporta **com** efeitos) + `tst_ofx_plugins`.
- **Recursos**: dock Fundos, relink com "remover do projeto", teclas D/F,
  docks experimentais, sons de interface, look Peaky Blinders.

## ⏳ Planejado pra v0.9.2

1. **C1 + A7 juntos** — causa raiz já descoberta (o plugin passa
   `&inst + 32`, que cai no `QString pluginId`); ver
   `Relatorio-Auditoria-Ofx-Express.md` §12. O A7 fica **latente** até lá.
2. **Fase 1 restante**: A8 (`Clip*` cru), A9 (fecha aba errada), A13 (leak),
   A1 (undo no Express).
3. **Fase 2** (paridade preview × export): A3 tempo, A4 ordem do pipeline,
   A11 `GetClipPreferences`, A14 speed.
4. **Fase 3** do Express: undo com coalescência, debounce, sync.
5. **Text Animator completo** + **ToolsDock nos presets** (largura não é
   restaurada) + teste de corte a60 fps.
6. **Lainka**: recompilar pra Linux (o `.ofx` atual é PE32+ do Windows).

## 📅 Futuro (0.9+)

- FCP7 XML (`Relatorio-Compatibilidade-Editores.md`);
- Fase D: EQ pro com analisador (`Relatorio-Audio-Paridade.md` §5);
- OFX P3, unificar v2 avançado.
