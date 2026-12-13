# IS-PRT-000 — Apresentação

**inkspoty** · Documentação do projeto **Pierrot**
Revisão 1.0 · 2026-12-12

---

##0 · Política de origem

O código deste projeto é original. Não há arquitetura, módulo ou
implementação derivada de projetos de terceiros. Dependências externas
são limitadas a bibliotecas declaradas (Qt, FFmpeg, plug-ins frei0r e
OFX), consumidas como dependência — nunca como fonte de projeto.

Material externo é utilizado como **método**, nunca como implementação:

- adotam-se **métodos** — a forma como outros resolvem determinados
  problemas;
- não se adotam códigos, estruturas ou nomes de terceiros.

Fluxo obrigatório de desenvolvimento: **estudar → adaptar → criar**.

1. **Estudar** — origem do problema, física do caso, literatura de
   engenharia de software, hardware de produtos históricos e
   comportamento de produtos existentes;
2. **Adaptar** — converter o método em requisito e em matemática
   própria, validada por medição;
3. **Criar** — implementação própria, com teste e evidência registrada.

Cada componente do sistema resulta desse fluxo e é rastreável a uma
decisão de engenharia documentada.

---

##1 · Projeto

O Pierrot é um projeto de editor de vídeo: timeline, monitor,
composição 2D/3D, áudio e exportação. A organização é de três camadas —
interface (`ui`), domínio (`colombina`), codecs (`laartman`) — com o
ffmpeg executando como processo externo, orquestrado pelo Capstano.
Detalhamento em IS-PRT-001.

##2 · Componentes

| Componente | Função | Propriedade técnica |
|---|---|---|
| **Capstano** | Execução de renderização | Proprietário único do processo ffmpeg; amostragem de memória 1×/s; watchdog de 8 GB com parada controlada; retomada atômica |
| **Laartman** | Decodificação de codecs | Camadas L0–L3 congeladas; VAAPI ativo em execução; forma de onda por bucket de amostra; 52 consumidores sob uma fachada |
| **Mesa** | Composição 2D/3D | Câmera, máscaras e keyframes; mesma rotina no pré-visualizador e na exportação |
| **Lainka** | Pré-renderização | Bakes frame-a-frame; pré-visualização e exportação consomem o mesmo arquivo |
| **Lynx** | DSP de áudio | Mixer, equalizador, reverb |
| **Aurora** | Efeitos visuais | Pacote retrô: VHS, interlacing 480i, Game Boy, fósforo |
| **Colombina** | Biblioteca de domínio | Modelo de dados, exportação, integrações |
| **Pierrot** | Aplicação | Timeline, monitor, composição, mídia, exportação |

##3 · Princípios

**Delicadeza de hardware.**
Recurso computacional monitorado e limitado por teto declarado. A
exaustão é reportada antes da falha; a parada é controlada e registrada.
Aviso sem ação não é instrumentação: sensor e atuador são obrigações
distintas.

**Derivação física.**
A decisão de projeto sai da medição. Exemplo: K=20 renderiza em tempo
real a 1080p; K=100 não renderiza; portanto a unidade de corte é a
profundidade da cadeia, não o tempo de vídeo.

**Coerência.**
Cor é identidade. Nenhum artefato é publicado com aparência de
improviso. Padrão visual, nomenclatura e estrutura de log seguem a
mesma regra.

##4 · Resultado de referência

Caso real: **276 clipes, 921 segundos, 295 overlays encadeados**. O
caminho anterior não concluía: 30 GB de RAM até intervenção do kernel,
falhas de linha de comando, tempo estimado em semanas. Após a
engenharia descrita nesta documentação:

| Caminho | Taxa | Tempo para 27.641 quadros |
|---|---|---|
| Anterior | 0,267 fps | ≈ 29 horas (não concluía na prática) |
| Atual | ~55–70 fps | ~7,5 minutos |
| **Fator** | — | **≈ 230×** |

Saída: 921,355989 s, 618 MiB, 14 segmentos, concatenação sem re-encode,
duração exata. Medição e método em IS-PRT-001, seções 8 e 10.

##5 · Estado

| Item | Estado |
|---|---|
| F1 Capstano · F2 Segmentação | Concluído — commit `5bddf4a` |
| F3 execução, retomada e concatenação; barra de progresso; correção PTS | Concluído em validação de campo — aguardando commit |
| F4 teste dourado · F5 travamento do motor | Pendente |

---

**inkspoty** · IS-PRT-000 · Revisão 1.0 — 2026-12-12
