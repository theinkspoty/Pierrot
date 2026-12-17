# documentação — inkspoty

**inkspoty** · Documentação técnica · Projeto **Pierrot**
Revisão 1.1 · 2026-12-14

Estado medido: exportação validada em campo — render `ink ama linux 6.mp4`
(15/15 segmentos, 8min06s, base de 8min; a versão anterior travava no
segmento 1), suíte `ctest` 24/24, comando emitido sem `drawtext` e sem
`eq=brightness`. Emendas: 12 de 14 limpas; os 2 pretos restantes são fades
de opacidade (36,2 s e 533,7 s), confirmados como intencionais em 14/12.

---

## Sumário

| N.º | Documento | Descrição | Estado |
|---|---|---|---|
| IS-PRT-000 | [Apresentação](00-Apresentação.md) | Política de origem, componentes, princípios, resultado de referência, estado | Concluído |
| IS-PRT-001 | [Arquitetura](01-Arquitetura.md) | Organização do Pierrot: camadas, módulos, fluxos, invariantes, números | Concluído |
| IS-PRT-002 | Colombina | Domínio e modelo de dados: `Project`, `Track`, `Clip`, `MesaComposition`, semântica de tempo | Em elaboração |
| IS-PRT-003 | Laartman | Motor de codecs **v0.5**: contrato `Decoder`, camadas L0–L3 congeladas, VAAPI em runtime, peaks de áudio por bucket (waveform contínua) | Em elaboração |
| IS-PRT-004 | Mesa | Composição 2D/3D: câmera, máscaras, bandas de exportação | Em elaboração |
| IS-PRT-005 | Capstano | Processo ffmpeg único: propriedade do processo, parada controlada, log por segmento (`Segmento N/15 … concluído`) | Em elaboração |
| IS-PRT-006 | Segmentação | Janelamento temporal, garantia K ≤ N, re-base de keyframes, retomada (`já gravado — pulado`) — em produção: 15 segmentos por render | Em elaboração |
| IS-PRT-007 | Pré-visualização | SourcePool, FramePipeline, decodificação adiantada, pintura | Em elaboração |
| IS-PRT-008 | Áudio | Cadeia por clipe, gates, envelopes, mixagem de faixa e master | Em elaboração |
| IS-PRT-009 | Exportação | `buildCommand`: montagem do grafo, invariantes de fronteira, motor único de texto, teto de threads, formatos de saída | Em elaboração |
| IS-PRT-010 | MediaCache | Miniaturas, proxy, capa embutida, buckets | Em elaboração |
| IS-PRT-011 | Tema | Paletas, stylesheets, barra de progresso, regra de cor | Em elaboração |
| IS-PRT-012 | Testes | 24 suítes, 5 testes dourados acrescidos em 14/12, política de fronteira | Em elaboração |

## Invariantes verificados

Cada linha traz a medição e a prova (teste ou log). São as restrições que
impedem a regressão dos defeitos de campo de 13–14/12.

| Invariante | Medição | Prova |
|---|---|---|
| Janelas de corte arredondadas para fora (piso no início, teto no fim) | zero quadro preto nas fronteiras de corte | `videoCutWindowRoundsOutward`, `janelasDeTransicaoArredondamParaFora` |
| Empilhamento por faixa antes da posição | ordem idêntica no preview e no export | `empilhamentoSegueFaixaAntesDePosicao` |
| Cadeia cobre o último tick da janela (folga de 0,1 s em `-t` e `trim`, emparelhados) | 35 → 36 quadros por janela; emendas 2, 4 e 6 limpas (antes 1 quadro preto cada) | `cadeiaCobreOTickFinal`, `relatorios/ultimo-emendas.log` |
| Motor único de texto (Qt no preview, no export e nos bakes) | `drawtext` ausente do comando emitido; texto entra como `pierrot-text-*.png` | `textoUnicoMotorSemDrawtext` |
| Opacidade no domínio do alfa, não no RGB | `eq=brightness` proibido; D6 (t=543,2): média 2,9 → 58,0; D4 (t=127,7): escuro 22% → 0% | `opacidadeAnimadaNoAlfaSemEq` |
| Bake LAINKA/OFX nunca ganha camada de texto por cima | guarda `ehBake` no `buildCommand` + limpeza do estilo nas substituições do `ExportDialog` | `bakeDeTextoNaoDesenhaTextoEmCima` (com controle) |
| Teto de threads por filtro no grafo | default = timeout aos 300 s com 0 bytes de I/O; 4 = 68,6 s; 8 = 53,8 s; 12 = 49,8 s | `comandoLimitaThreadsDeFiltro` |
| Curvas de keyframe | `KfSmooth` em forma fechada; easings amostrados em N = 32 (0,27% de desvio) | `keyframeBoundaryRoundsOutwardClass` |

## Política de revisão

- Cada documento possui número, revisão e data. Alteração de arquitetura
  exige nova revisão; edição silenciosa não é permitida.
- Registros de sessão (planos, relatórios negativos, diagnósticos)
  permanecem em `Arquivos/Relatorios/` como anexos históricos. Esta pasta
  é a camada normativa.
- Todo número aqui é medido. Cada afirmação é rastreável a log, teste ou
  linha de código citada.

## Ordem de leitura

IS-PRT-000 apresenta o projeto e o estado. IS-PRT-001 descreve a
organização. Os volumes 002 e seguintes são autocontidos: cada um
responde o que é, como funciona, o que garante e o que está pendente.
A seção de invariantes é a referência rápida do que não pode regredir.
