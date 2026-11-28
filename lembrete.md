# Lembrete — estudo para atualização do Laartman/playback

## Objetivo
Estudar melhor MLT e Vegas para a próxima atualização do motor de decode/playback, sem big-bang e sempre atrás da fachada `laartman/Decoder.h`.

## Referências
- **MLT/Kdenlive**: motor de decode (leitura antecipada de pacotes, cache, VFR, error concealment, threading).
- **Vegas**: fluxo e render (smart render, GPU na composição, automação de áudio, organização de mídia).

## O que estudar no MLT
1. `producer_avformat.c`: demux, packets thread, mutex/cond, cache.
2. `mlt_consumer.c`: N threads, prefill, drop adaptativo.
3. Tratamento de VFR, DTS negativo e error concealment.
4. Invalidação de cache de frames/áudio.

## O que estudar no Vegas
1. Smart render / stream copy.
2. Composição com GPU.
3. Organização de mídia (bins, relink, proxy por faixa).
4. Automação de áudio (Touch/Write/Latch).

## O que NÃO copiar
- Codecs próprios (FilmCraft) — fora do escopo.
- Arquitetura string-based do MLT.
- Efeitos GPU quebrados (Movit no Kdenlive).

## Decisões a tomar (5)
1. Threading de pacotes.
2. Cache de frames.
3. Seek/corte frio.
4. VFR.
5. Error concealment.

## Regra de implementação
- Laartman continua só decodificando.
- Playback fica em `src/playback/`, consumindo apenas `laartman/Decoder.h`.
- UI (`PreviewWidget`) vira adapter, não dono do transporte.
- Tudo com baseline, golden frames e testes antes de ligar por padrão.
- Feature flag para A/B quando necessário.

## Lembretes de arquitetura
- Não depender demais de uma camada.
- Motores independentes, contratos claros, trabalhando juntos.
- Evitar herança cruzada; preferir interfaces (`PlaybackHost`, `AudioClock`).
- Medir antes de otimizar.