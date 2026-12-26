# Arquitetura

Documentos que descrevem **como o Pierrot funciona por dentro**: estrutura do
código, responsabilidades dos módulos, pipelines de dados e decisões de
design. São descritivos e de referência — não são auditorias nem listas de
problemas.

Para análises e diagnósticos (performance medida, bugs, comparações de
recursos), ver [`../Relatorios/`](../Relatorios/).

## Documentos

| Documento | Assunto | Atualizado |
|---|---|---|
| [`KERNEL.md`](KERNEL.md) | Núcleo `src/colombina` (models, ffmpeg, render, export, ofx) — LOC por módulo, caches, thread-safety, estado da GPU, comparação com o Vegas Pro | 2026-12-07 (v0.8 · Colombina 0.2) |
| [`Playback-Plano.md`](Playback-Plano.md) | Estudo do motor de playback do schneidi v0.27.0 (referência AGPL, só design) e plano do motor próprio — **plano aposentado**: executado em parte por método próprio, fases B–E não seguidas; Regras e métricas da Fase F seguem válidas | 2026-12-07 |
| [`Mesa-3D-Plano.md`](Mesa-3D-Plano.md) | Plano Mesa 3D estilo AE Classic 2010–2018 (fases 0–4) | 2026-10-02 |
| [`Tracks-Vegas23-Plano.md`](Tracks-Vegas23-Plano.md) | Plano de reformulação visual das faixas estilo Vegas 23 (executado — v0.8/0.9) | 2026-11-27 (movido de `docs/`) |
| [`Texto-Fontes-Plano.md`](Texto-Fontes-Plano.md) | Plano texto/fontes estilo AE (Character + Text Animator) | 2026-10-02 |

## Relatórios (fora de Arquitetura)

Ver também `../Relatorios/` (e `../Relatorios/archive/` para os datados):
- `Relatorio-Montagem-Pierrot.md` — como o app é montado por dentro (2026-11-28)
- `Relatorio-Negativo-Laartman.md` — auditoria de pendências do Laartman (2026-11-28)
- `Relatorio-Efeitos-Nativos.md` — inventário nativo vs Premiere + fila P0–P2
- `Relatorio-Performance-Playback.md` — ledger dos 10 fixes de playback (status consolidado 2026-12-07)

## Convenção

- Nomeie `Arquitetura-<Area>.md` ao criar um novo (ex.: `Arquitetura-Timeline.md`).
- Comece com "números" (LOC, arquivos) e depois responsabilidades por módulo —
  o `KERNEL.md` é o modelo de estrutura.
- Registre a versão do projeto no cabeçalho; números de LOC envelhecem rápido.
- Se um achado virar backlog, mova-o para o `ROADMAP.md` (seção 4.5) em vez de
  deixá-lo acumulado aqui.
