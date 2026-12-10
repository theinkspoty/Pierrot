# Plano atual (fila viva)

> "Vai anotando o que a gente vai fazer" — documento VIVO: a fila em ordem
> de ataque, atualizado a cada entrega (status + commit). Ideias completas
> em `Ideias-usuario.md`; planos técnicos detalhados nos relatórios.

**Atualizado em:** 2026-12-09 — **pós-release v0.8** 🎉

---

## 🔀 Política de merge (decisão do dono,2026-12-10)

- **0.8.x (main) = SÓ correções de bug** que forem aparecendo — nenhum
  visual novo entra na linha de patch;
- **0.9 = visual** (a `feature/aurora`): o visual vive aqui até fechar;
- **aurora → main: só quando a0.9 fechar** — **branch de longa duração**
  (don: "vai acabar só lá pro ano que vem; temos tempo") — sem pressa,
  iteração completa: rascunho → refino → build → print → comita;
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

## 🏁 Marco alcançado: release `Pierrot 0.8.0alpha` PUBLICADA

- Tag `v0.8.0alpha` em `21c2b0f` (PR #17 mesclado, CI verde,23/23 testes);
- Artefatos: AppImage + tar.gz + rpm + pkg.tar.zst (verificados);
- **Regra do git:** main = release; correções0.8.x entram via PR da
  `refactor/audio-sistema`; visual entra via `feature/aurora`.

## 🌅 `feature/aurora` — ATIVA (visual, base da0.9)

**Contrato:** só QSS/paint/layout — nada de lógica, export, áudio ou
modelo. Build +23 testes verdes a cada marco; merge periódico com a0.8.
**Princípio do usuário (2026-12-09):** *"melhorar o nosso, sem jogar fora
o nosso estilo — polir, não reinventar."*

**Specs fechadas:** `Referencias-Vegas.md` §4 (estudo de aparência:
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
6. **Alvos Tier2 novos (dos prints do usuário,13:2x):**
   - **Mixer** — meters pretos em repouso, layout esparramado, labels
     `- dB` colados (print `mixer… precisa melhorar`);
   - **Technicolor** — título duplicado, sem campos R/G/B+reset↺ por
     seção, espaço morto (print `parte das rodas`);
   - **slider com trilha gradiente** estilo Event FX + **fx browser com
     categorias** — candidatos a ideia nova (comparativo Vegas).

7. **Polimento pendente (dos rascunhos do dono —2026-12-10):**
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
  paint puro, casam com a "regra da cor" (§4.1) — entram depois do
  passe base;
- **#17** badge fx e **#18** curva arrastável = têm clique/lógica →
  DISCUTIR se entram aqui ou viram funcional da0.9.

## 🔧 Oficina `refactor/audio-sistema` — fila do0.8.x

1. **Crash P0 (OFX em texto)** — ⏳ **bloqueado no `addr2line` +
   nome do plugin** (usuário). Sem ele ou sem guard: não fechar.
2. **#7 cabeçalho de faixa minimizável** — `kHeaderW=150` fixo →
   estado + alternância + QSettings (funcional, pronto p/ atacar);
3. **#9 Reverb núcleo** (ConvReverb + `afir` + presets — §4);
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

## 📅 Futuro (0.9+)

- FCP7 XML (`Relatorio-Compatibilidade-Editores.md`);
- Fase D: EQ pro com analisador (`Relatorio-Audio-Paridade.md` §5);
- OFX P3, unificar v2 avançado.
