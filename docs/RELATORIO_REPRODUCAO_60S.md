# Relatório — Teste de reprodução de 60 s (Pierrot)

**Data:** 2026-11-27, 23:44–23:57 (BRT)
**Projeto testado:** `/home/ntsc/Semi título.Blanc` (o projeto recente, com vídeo cortado)
**Build:** commit `62de138` — *Revert "perf: warmup também decodifica o 1º quadro do próximo clipe"*, versão `0.8`, binário `build/pierrot` compilado 27/11 23:31
**Máquina:** Ryzen/16 threads, 31 GB RAM, RTX 2060 SUPER (driver 620.73.04), disco `/home` 90 % cheio (47 GB livres), Wayland/KDE

---

## 1. O que foi testado

| Item | Valor |
|---|---|
| Projeto | 1920×1080 @ **30 fps**, duração 667,97 s |
| Faixa de vídeo 0 | **32 clipes** (faixa de áudio 0 espelha com 32 clipes; 3 faixas de vídeo, 2 vazias) |
| Fonte | **1 arquivo só**: `Vídeos/BRUTOS/2026-09-05 23-15-05.mp4` — 3,73 GB, H.264 **1080p60**, 42,4 Mbps, AAC 48 kHz estéreo, 703 s |
| Janela medida | **0 s → 60 s** = 28 clipes distintos, **27 cortes** |
| Efeitos presentes | keyframes de escala/pan em vários clipes (ex.: clipe 1 com zoom 2,87→3,48), sem LAINKA/motion ativo, sem transições |
| Settings relevantes | `hwDecode=false`, `proxiesEnabled=true` mas **`proxyMinWidth=2560`** (fonte tem 1920 → nenhum proxy é gerado), qualidade do monitor `480` (decode a 960 px) |

**Experimento (harness embutido `--autoplay`):**

```bash
QT_FORCE_STDERR_LOGGING=1 PIERROT_PERF_VERBOSE=1 PIERROT_PLAY_DEBUG=1 \
  ./build/pierrot --autoplay "/home/ntsc/Semi título.Blanc" \
  --seconds=60 --from=0 --json=/home/ntsc/Documentos/pierrot-reproducao-60s.json
```

Abre o projeto, dá 3 s de warm-up, reproduz **60 s contínuos do início**, grava métricas por tick e encerra sozinho. Rodou **duas vezes** (a segunda com log detalhado); as duas deram exit 0.

---

## 2. Resultado geral — VEREDITO: estável, sem perda de quadro

| Métrica | Resultado | Leitura |
|---|---|---|
| Quadros exibidos | **1801 / 1801** (faixa 1–1801) | nenhum quadro faltando na faixa |
| `droppedTotal` | **0** | nenhum quadro perdido pelo pipeline |
| `skippedTotal` | **0** | playhead nunca avançou >1 quadro por tick |
| Saltos para trás / secks inesperados | **0** | `~/Pierrot-timeline-debug.txt` **não** foi tocado durante o teste (nenhum dump automático) |
| Janela medida | 60,05 s (alvo 60,0) | cronometragem correta |
| Taxa de ticks | 55,8/s (3350 ticks) | ~1,86 tick por quadro a 30 fps (ticks duplicados não repintam) |
| Pinturas | 1804 | ≈ nº de quadros: repaint acontece 1× por quadro |
| Crash / relatório de crash | nenhum | saída limpa, exit 0 |
| Repetibilidade | 2 execuções idênticas | run 1: 1797 quadros/59,92 s, drop 0 |

### Cadência (por tick, série completa no JSON)

| Estágio | média | p95 | p99 | máx |
|---|---|---|---|---|
| tick inteiro | 0,109 ms | 0,233 | 0,281 | **0,367 ms** |
| seek/apply | 0,026 ms | 0,057 | 0,072 | 0,129 ms |
| mix de áudio | 0,045 ms | 0,101 | 0,132 | 0,228 ms |
| paint | 0,117 ms | 0,263 | 0,470 | 1,084 ms |
| stall do event loop | média 0,459 ms | p95 1,179 | — | **24,7 ms** (2 eventos >1 ms; total 1,54 s em 60 s) |

Nenhum tick passou de 0,4 ms; o pipeline de UI não é o gargalo.

### Áudio (1894 ticks com log de sincronia)

- `audioDiff`: mín −26,7 ms / máx +10,6 ms / mediana −11,3 ms
- **0 ocorrências** de |diff| > 50 ms → sem descolamento perceptível de A/V
- `drop=0` em **todos** os ticks; `skip=1` (avanço normal de 1 quadro) em todos
- `startAudio` ok (sink 1074 ms na primeira partida, 1 ms na seguinte)

---

## 3. Cortes — o achado principal

O log `PIERROT_PLAY_DEBUG` registrou **30 eventos "CORTE sem prefetch pronto"** — ou seja, **em 100 % dos cortes o primeiro quadro do novo clipe não estava pronto no momento da troca**:

| Estado no momento do corte | Ocorrências | Significado |
|---|---|---|
| `requested=1 valid=0 invoked=1` | **19** | pedido em voo na worker; decode ainda roda → paga latência no corte |
| `requested=0 valid=0 invoked=0` | **7** | nem tinha pedido de prefetch (clipe novo desconhecido) |
| `requested=1 valid=1 invoked=0` | **4** | quadro pronto mas **não aproveitado** (caminho/tamanho não bateu) |
| prefetch aproveitado (`prefetchHit`) | **24 ticks** de 3350 | só acerta dentro do clipe, nunca na borda |

**Consequência visível:** 35 ticks exibiram um quadro **atrasado** em relação ao playhead:

| Atraso | ocorrências |
|---|---|
| 1 quadro | 22 |
| 2 quadros | 9 |
| 3 quadros | 2 |
| **7 quadros (227 ms)** | 1 |
| **9 quadros (312 ms)** | 1 |

- **20 dos 35** eventos aconteceram nos **primeiros 0,5 s após um corte** → concentração clara na borda de corte.
- Os dois piores (9 f / latência 312 ms e 7 f / 227 ms) estão a +0,033 s e +0,133 s do corte — picos da `worker` (`workerNs` p99 = 131,7 ms, máx **788 ms**).
- **1 evento "decode LENTO"**: 1179 ms no primeiro quadro frio da mídia (`t=13,267` da fonte) — ocorrido no warm-up; não derrubou quadro.

**Contexto importante:** o último commit do repositório é justamente o **revert** de *"perf: warmup também decodifica o 1º quadro do próximo clipe"*. O comportamento medido aqui é o de **antes** dessa otimização: a borda de corte continua pagando decode frio.

---

## 4. Problemas e anomalias encontrados

1. **Métrica `cuts` está errada para este projeto (instrumentação enganosa)**
   - O relatório e a linha do console dizem `cortes=0` (`[autoplay] relatório gravado: 3350 quadros, fonte=original, cortes=0, dropped=0`), mas houve **27 cortes** na janela.
   - Causa: `src/ui/monitor/PreviewFrames.cpp:404` faz `profFrame().cut = (m_profTopClipId != m->id)` comparando o **id da mídia** (`MediaItem`) e não o do **clipe**. Como o projeto corta um arquivo só em 32 clipes, a métrica nunca dispara.
   - Efeito colateral: `analyze_series.py` reporta "ticks com corte: 0" e "0 é correto em clipe único" — qualquer teste de corte com arquivo único fica cego.

2. **Prefetch de borda falha em 100 % dos cortes** (seção 3) — 19 em voo, 7 nunca pedido, 4 prontos e descartados. Vale investigar o caso `valid=1 invoked=0` (quadro disponível e não usado → provável divergência de `maxW`/`t` por causa da qualidade 480→960 px).

3. **Plugin OFX não carrega**
   `[OFX] Falha ao carregar ".../Lainka.ofx.bundle/LainkaStopmotion.ofx" : cabeçalho de ELF inválido` — binário de outra arquitetura ou corrompido. Falha silenciosa no resto da sessão.

4. **`QString::arg: 1 argument(s) missing in `** — alguma chamada de `arg()` com mensagem vazia/sem placeholder; polui o log e esconde o texto real do erro.

5. **`QThread::setPriority: Cannot set priority, thread is not running`** (2×) — tentativa de prioridade em thread já encerrada (cosmético).

6. **Proxies nunca são gerados neste setup** — o projeto tem `useProxies=true`, mas `proxyMinWidth=2560` no settings descarta fontes de 1920 px. Resultado: teste rodou **todo em original** (`sourceUsed=original`, `proxyFrames=0`, cache 168 hits / 1541 misses = 9,8 %). Se a intenção é usar proxy em 1080p, o threshold está travado em 2560.

7. **Backlog leve na worker:** 415 de 3350 ticks (12 %) com fila `q>0` — a fila existe mas nunca estourou em drop.

---

## 5. Conclusão

- **Reprodução de 60 s: dentro do esperado / saudável.** Zero quadros perdidos, zero saltos, cadência de tick < 0,4 ms, áudio dentro de ±27 ms e estabilidade total entre duas execuções.
- **O único sintoma real de reprodução é a borda de corte:** em todos os 30 cortes o prefetch não estava pronto; o usuário vê 1–3 quadros de atraso (até 9 quadros/312 ms nos piores) logo após a troca de clipe. É exatamente o ponto que o commit revertido tentava resolver.
- **Dois problemas de *observabilidade* atrapalham qualquer teste futuro:** a métrica `cuts` cega para projetos de arquivo único e o log do Qt suprimido sem `QT_FORCE_STDERR_LOGGING` (o app não imprime nada em TTY não detectado).

### Recomendações (por ordem de prioridade)
1. Corrigir `PreviewFrames.cpp:404` para comparar `clip->id` (ou contar `m_dbgLastTopId`); refazer o teste para ter a métrica de cortes confiável.
2. Reavaliar o revert de warm-up do próximo clipe — medir de novo com a otimização antes de mantê-la revertida.
3. Investigar os 4 casos `valid=1 invoked=0` (divergência de largura/tempo do prefetch).
4. Corrigir o `QString::arg` sem argumento e a falha ELF do `LainkaStopmotion.ofx`.
5. Decidir o `proxyMinWidth` (hoje 2560 = proxies efetivamente desligados para 1080p).

---

## 6. Artefatos

| Arquivo | Conteúdo |
|---|---|
| `/home/ntsc/Documentos/pierrot-reproducao-60s.json` | métricas completas + série por tick (2,3 MB) |
| `/home/ntsc/Documentos/pierrot-reproducao-60s.log` | log completo com `PIERROT_PLAY_DEBUG` (200 KB) |
| `/tmp/pierrot-rep60.json` | 1ª execução (sem log) — usada para checar repetibilidade |

**Como reproduzir o teste:**

```bash
cd /home/ntsc/Documentos/GitHub/Pierrot
QT_FORCE_STDERR_LOGGING=1 PIERROT_PERF_VERBOSE=1 PIERROT_PLAY_DEBUG=1 \
  ./build/pierrot --autoplay "/home/ntsc/Semi título.Blanc" \
  --seconds=60 --from=0 --json=/tmp/reproducao.json | tee /tmp/reproducao.log
python3 tools/analyze_series.py /tmp/reproducao.json
```
