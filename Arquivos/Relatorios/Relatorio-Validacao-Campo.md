# Relatório — Validação de campo do render (2026-12-13)

**Data:** 2026-12-13 · **Arquivo validado:** `ink ama linux 2.mp4`
(921,288 s,15 segmentos,19 bakes LAINKA +2 OFX,0 erros)
**Relaciona:** `Relatorio-Lainka-Texto-Exportacao.md`,
`Relatorio-Animacao-Exportacao.md`, `Relatorio-Cortes-Piscada.md`,
`Relatorio-VHS-Lainka-OFX.md`
**Registro de pedido:** feedback do dono assistindo o render —8 defeitos
observados, com capturas de tela.

---

##0 · Status geral (do dono)

> "O vídeo tem15 minutos e a maioria dele está muito bom, excelente.
> O áudio está muito bom, razoavelmente fiel ao que a gente escuta na
> timeline com o mixer."

Estrutura aprovada: segmentação, concatenação, duração (vídeo921,267 s
× áudio921,288 s — drift de21 ms, imperceptível), áudio.

---

##1 · Defeitos observados (com palavras do dono)

| # | Observação | Captura |
|---|---|---|
| D1 | "texto saiu preto" | imagem1 |
| D2 | "o segundo saiu **sem a fonte** (acho que porque o efeito lainka está mais forte)" | imagem2 |
| D3 | "senti umas **piscadas** no vídeo" | — |
| D4 | "mídia por cima de outra com **opacidade baixa + lainka**, dava pra ver o outro clip, mas na renderização **ele não saiu**" | imagem3 |
| D5 | "imagem com lainka, **não tem borda transparente**, acho que é por isso que tá **saindo preto**" | imagem6 (quadrado preto) |
| D6 | "imagem **esticada em x** + animação de **keyframe na opacidade** → também saiu preto" | — |
| D7 | "imagem com lainka e **parece ter algo atrás** — exportou as duas fontes? mas **não teve animação** como as outras" | imagem4/7 |
| D8 | "passei um corte e **parecia que pulou alguns milissegundos**, bem brusco" | — |

---

##2 · Estado das ferramentas de diagnóstico

- **Extração de quadros do render FUNCIONA** (`ffmpeg -ss … -frames:v1`
  → PNG ✓) — diagnóstico quadro a quadro disponível;
- Fontes: os arquivos de mídia do projeto são legíveis (`.Blanc` é
  JSON — clipes, janelas e efeitos extraíveis);
- **Falta:** timestamps de D3 (piscadas) e D8 (corte) — ou localização
  automática varrendo o arquivo.

---

##3 · Hipóteses por defeito (estado: S = suspeito, C = mecanismo
conhecido no código, ? = a investigar)

| Defeito | Hipótese | Estado |
|---|---|---|
| D5 (imagem+lainka → preto) | alpha da imagem perdido no bake (`Decoder::frame` pode descartar alfa de PNG → ProRes opaco) **ou** `alphaMedia`/premultiply incorretos | S — testar: extrair quadro do export × PNG fonte (alfa presente?) |
| D6 (opacidade+esticada → preto) | opacidade animada vai por `opacityFades` (sequência de `fade`, passo ~2 quadros — S2-e) — aproximação pode diverir do preview; ou interação com premultiply/geometria variável | S — extrair quadros na janela |
| D4 (opacidade baixa não deixou ver atrás) | export MAIS opaco que o preview: `opacityFades`/`colorchannelmixer` (constante) vs `kfValue` do preview; ou alfa do bake | S — mesmo cluster de D5/D6 |
| D1 (texto preto) | mesmo cluster de alfa (texto com opacity/opacityFades) ou premultiply no caminho de texto | S |
| D7 (duas fontes/sem animação) | verificar se as DUAS camadas estão no comando (extração do comando do log) + animação da imagem perdida (mesmo cluster) | S — checar no log |
| D2 (sem a fonte) | **caminho `drawtext`** (mídia+texto) com `fontFileForFamily` vazio → fonte padrão; ou resolução de estilo (item D do estudo Lainka) | C (mecanismo conhecido) — identificar o clipe |
| D8 (corte pulou ms) | classe S4: fronteira de corte com arredondamento residual (janelas de `fade`/`-t` fora do floor/ceil?) ou posição não-alinhada ao grid | ? — varrer o arquivo p/ descontinuidade |
| D3 (piscadas) | subconjunto de D8/D1 ou casos de empilhamento restantes (M1 corrigido mas não cobre tudo?) | **C — mecanismo medido e reparado:1 quadro preto na emenda de segmento (§6)** |

---

##4 · Plano de diagnóstico (executar em seguida)

1. **Varredura automática de quadros pretos**: extrair quadros a cada
   N segundos do render, detectar os quase-pretos, cruzar com as
   janelas dos clipes do `.Blanc` → localizar D1/D5/D6 sem pedir
   timestamps;
2. Para cada caso: quadro do export × mídia fonte (alfa? estilo?) →
   isolar a causa;
3. D2: identificar o clipe de texto (2º da lista) e verificar se o
   comando do log usa `drawtext=` (sem `fontfile`) ou `pierrot-text-*.png`;
4. D7: conferir no comando do log se AMBAS as camadas aparecem;
5. D8/D3: varredura de diferença entre quadros consecutivos perto de
   cortes (saltos anômalos).

##5 · Ordem de reparo proposta (1 por vez, com aviso — protocolo do dono)

1. **Cluster de alfa/preto (D1, D4, D5, D6, D7)** — provavelmente1–2
   causas raiz; maior impacto visual;
2. **D2 (fonte)** — reparo do estudo Lainka (fase D: texto sempre PNG);
3. **D8 (corte)** — fronteiras residuais;
4. **D3 (piscadas)** — depende da localização em D8/varredura.

Documento iniciado como registro e plano; o primeiro reparo executado
(D3, quadro preto na emenda) está em §6.

---

##6 · Reparo executado — quadro preto na emenda de segmento (2026-12-13)

**Sintoma.** Um quadro preto de33 ms na fronteira entre segmentos, lido
como piscada (D3). Varredura por janela decodificada nas14 fronteiras do
render de validação:3 com quadro preto único (fronteiras2 @82,567 s,
4 @167,467 s,6 @278,467 s),2 com fade a preto (fronteiras1 @36,200 s e
10 @533,667 s — intencionalidade em aberto com o dono) e9 limpas.

**Causa medida.** A cadeia do clipe entrega N−1 quadros para a janela.
Segmento2 do render:35 quadros emitidos (n:0 em45,2000 → n:34 em46,3333)
contra36 ticks necessários (canvas termina em46,3667). O filtro `fps=30`
só emite o último tick da janela se a entrada tiver um quadro depois dele;
com `-t` e `trim` na duração exata a entrada termina antes. Sem quadro
secundário, o `overlay` com `eof_action=pass` deixa o canvas preto passar.

Matriz de isolamento (cadeia do clipe `dbd1c952`, fonte60 fps, canvas30 fps):

| Entrada `-t` | `trim=duration` | Quadros | Último PTS |
|---|---|---|---|
| 1,167 (estado anterior) | 1,167 | 35 | 46,3333 — sem o tick final |
| 1,201 | 1,167 | 35 | 46,3333 — entrada estendida, `trim` corta |
| 1,167 | 1,201 | 35 | 46,3333 — `trim` estendido, sem quadro de fonte |
| 1,201 | 1,201 | 36 | 46,3667 — cobertura completa |
| 1,300 | 1,300 | 39 | excedente fora da janela, cortado pelo `enable` |

Descartados por medição: arredondamento de `-ss`/`-t` (valores exatos
produzem os mesmos35 quadros), encoder (ffv1 sem perdas reproduz o mesmo
resultado do nvenc) e concatenação `-c copy` (o segmento isolado já termina
preto).

**Alteração.** Constante `chainSlack = 0,1 s` em `ProjectExporter.cpp`,
aplicada em pareamento obrigatório — entrada e `trim` na mesma medida —
em10 pontos de entrada de vídeo (`-t` ou `d=`) e4 cadeias
(`trim=duration`): banda Mesa, velocity, texto PNG, cor sólida, gerador,
imagem estática, GIF e vídeo. Áudio sem folga: input próprio com `atrim` de
duração exata. Janela `enable` inalterada (piso/teto do S1), é ela que
corta o excedente; nenhum tick cai nos menos de1 ms de folga do teto. A
folga de0,1 s cobre fontes de até10 fps — a regra exige pelo menos um
quadro de fonte depois do último tick, e `1/FPS` não bastaria em fontes
de24 fps.

**Verificação.** `build` EXIT=0 com os objetos recompilados (binário de
17:30). `tst_exporter` Passed contendo a rede nova `cadeiaCobreOTickFinal`:
exige `-t 1.267` na entrada de vídeo, `trim=duration=1.267` na cadeia,
`between(t,0.000,1.167)` intacto, `-t 1.167` no áudio e a folga aparecendo
uma única vez no comando. Suíte completa24/24, EXIT=0. Confirmação em campo
pendente de novo render — conferir as fronteiras2,4 e6.

---

##7 · Segundo lote — réplica de texto, travamento e documentação (2026-12-14)

**Sintomas relatados.** (a) "os textos com lainka estão com ele por trás,
tipo se tivessem colocado uma fonte por cima" — réplica nos5 clipes de
texto com LAINKA (`rapaziada`, `video!`, `interessante`, `fudendo!`, `?`),
presente só no render, editor correto; (b) render lento, CPU a92 °C e
travamento no Segmento1; (c) animações de zoom/movimento "não suavizadas"
→ item8, próxima branch.

**Causa da réplica.** O `ExportDialog` trocava `isText=false` e o
`mediaId` para o bake, mas o `textStyle` sobrevivia — o bloco de "texto
anexado à mídia" do `buildCommand` desenhava o texto OUTRA VEZ por cima do
`.mov`. Correção em dois pontos: guarda `ehBake` no `buildCommand` (mídia
com caminho `/lainka/` ou `/ofx/` nunca ganha camada de texto) e limpeza de
`text`/`textResourceId` nas duas substituições do `ExportDialog` (LAINKA e
OFX). Prova: `bakeDeTextoNaoDesenhaTextoEmCima`, com controle (mídia comum
continua ganhando o texto).

**Causa do travamento (medida).** O default do ffmpeg cria `núcleos` threads
POR filtro fatiado; no Segmento1 (47 entradas,31 overlays) são~533 fios em
`futex` → viva-lota. Reprodução com o mesmo comando: default = timeout aos
300 s com0 bytes de leitura e de escrita; `-filter_threads4` =68,6 s;
8 =53,8 s;12 =49,8 s (limiar de contenção entre~400 e~500 fios). Correção:
`-filter_threads` e `-filter_complex_threads` com teto
`min(idealThreadCount,8)` antes dos inputs. Prova:
`comandoLimitaThreadsDeFiltro`.

**Revertido.** A troca `^3` → multiplicação em `kfExpr` (tentativa de
baratear o `geq`) dobrou o graph — escala mediana1464 →3664 caracteres,
+6402 literais no comando — sem ganho medido (109 vs126 ms, ruído).
Mantida a potência.

**Documentação.** `documentação/README.md` revisão1.1 (estado medido no
topo e seção de invariantes verificados); `00-Apresentação.md` e
`01-Arquitetura.md` revisão1.1 (estado, invariantes9–13, suíte, números de
referência). A fila pendente da descartável `Lista-Melhorias-TEMP.md` foi
migrada para `~/Pierrot-medicoes/relatorios/estado-lote-20261214.md` antes
da exclusão.

**Verificação de campo.** Render `ink ama linux 6.mp4`:15/15 segmentos em
8min06s (base8min; a versão anterior travava no Segmento1),
`filter_threads8` no comando, `drawtext0`, suíte24/24. Emendas:12/14
limpas — as2,4 e6 (antes1 quadro preto cada) agora limpas; restam os fades
de36,2 s e533,7 s, confirmados como intencionais pelo dono em14/12. D6
(t=543,2): média58,0;
D4 (t=127,7): escuro0%. A réplica foi confirmada eliminada pelo dono em
campo. Commits: `22bc344` e `8603ea9`.
