# documentação — inkspoty

**inkspoty** · Documentação técnica · Projeto **Pierrot**
Revisão 1.0 · 2026-12-12

---

## Sumário

| N.º | Documento | Descrição | Estado |
|---|---|---|---|
| IS-PRT-000 | [Apresentação](00-Apresentação.md) | Política de origem, componentes, princípios, resultado de referência, estado | Concluído |
| IS-PRT-001 | [Arquitetura](01-Arquitetura.md) | Organização do Pierrot: camadas, módulos, fluxos, invariantes, números | Concluído |
| IS-PRT-002 | Colombina | Domínio e modelo de dados: `Project`, `Track`, `Clip`, `MesaComposition`, semântica de tempo | Em elaboração |
| IS-PRT-003 | Laartman | Motor de codecs: contrato `Decoder`, camadas L0–L3, VAAPI em execução, forma de onda | Em elaboração |
| IS-PRT-004 | Mesa | Composição 2D/3D: câmera, máscaras, bandas de exportação | Em elaboração |
| IS-PRT-005 | Capstano | Execução de renderização: processo único, watchdog, parada controlada | Em elaboração |
| IS-PRT-006 | Segmentação | Janelamento temporal, garantia K ≤ N, re-base de keyframes, retomada | Em elaboração |
| IS-PRT-007 | Pré-visualização | SourcePool, FramePipeline, decodificação adiantada, pintura | Em elaboração |
| IS-PRT-008 | Áudio | Cadeia por clipe, gates, envelopes, mixagem de faixa e master | Em elaboração |
| IS-PRT-009 | Exportação | `buildCommand`: montagem do grafo, formatação, formatos de saída | Em elaboração |
| IS-PRT-010 | MediaCache | Miniaturas, proxy, capa embutida, buckets | Em elaboração |
| IS-PRT-011 | Tema | Paletas, stylesheets, barra de progresso, regra de cor | Em elaboração |
| IS-PRT-012 | Testes | 24 suítes, testes dourados, política de fronteira | Em elaboração |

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
