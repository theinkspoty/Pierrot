# Relatório negativo — Laartman (motor de codecs do Pierrot)

Data: 2026-11-28
Escopo: `src/laartman/` (3.258 LOC) e seus consumidores diretos.
Objetivo: listar **tudo o que está negativo, frágil, duplicado, órfão ou candidato a remoção** antes de qualquer reformulação.

---

## 1. Resumo executivo

O Laartman **funciona e está testado no contrato**, mas virou uma pilha de responsabilidades acumuladas:

- o núcleo (`FFmpegDecoder`) ainda concentra decode, áudio, seek, VAAPI, sws, GIF, imagens estáticas, hold/lookahead e métricas;
- a fachada pública (`Decoder.h`) está boa, mas existem **11 exceções** que incluem `core/FFmpegDecoder.h` diretamente;
- há código vivo mas **sem chamador de produção** (`FFmpegEncoder`);
- há **estado global mutável** no processo (VAAPI, contadores, device);
- a documentação/versionamento contradiz o código (Laartman v0.3 vs v0.4);
- o repositório carrega **~3,5 GB de artefatos de build/packaging** ignorados pelo git, mas presentes em disco.

Conclusão: antes de “reformular”, vale **limpar e delimitar**. A reformulação técnica (performance) só faz sentido depois de saber o que pode ser apagado.

---

## 2. Tamanho e cobertura do Laartman

| Arquivo | LOC | Papel |
|---|---:|---|
| `core/FFmpegDecoder.cpp` | 603 | núcleo do frameAt/seek/hold |
| `core/FFmpegDecoderOpen.cpp` | 433 | open/close/VAAPI/codec setup |
| `core/FFmpegDecoderAudio.cpp` | 479 | áudio, picos, seek/decode |
| `core/FFmpegDecoder.h` | 276 | interface + dezenas de membros |
| `core/FFmpegDecoderPriv.h` | 210 | helpers globais (VAAPI, demux) |
| `core/FFmpegDecoderProbe.cpp` | 147 | probe/isAnimatedImage |
| `core/DecoderMetrics.h` | 103 | métricas globais |
| `core/ErrorConceal.h` | 121 | classificação de erros |
| `Decoder.cpp` | 97 | fachada (pimpl) |
| `Decoder.h` | 189 | contrato público |
| `io/Demuxer.cpp` | 126 | demux |
| `io/PacketReader.cpp` | 283 | leitura antecipada |
| `io/*.h` | 191 | headers de I/O |
| **Total** | **3.258** | |

Consumidores diretos da fachada: **52 arquivos** (UI, timeline, monitor, Colombina, exportadores, bench).

---

## 3. O que o Laartman abrange hoje

### 3.1 Decode de vídeo
- FFmpeg in-process (`AVCodecContext`, `AVFrame`, `AVPacket`);
- VAAPI com device compartilhado por processo e auto-cura (`s_hwBroken`);
- fallback software;
- VFR (timestamp real por frame);
- sws reutilizado;
- hold/lookahead (`m_lastFrame`/`m_nextFrame`);
- cancelamento cooperativo (`std::atomic<bool>* cancel`);
- resultado tipado (`FrameResult`/`DecodeStatus`).

### 3.2 Decode de áudio
- PCM S16, 48 kHz, estéreo;
- seek preciso com descarte por PTS;
- `audioFinished`;
- picos de áudio (`audioPeaks`);
- resampler (swr).

### 3.3 Demux e I/O
- `Demuxer` (contexto de áudio/imagens/fallback);
- `PacketReader` (thread dedicada, buffer limitado, contexto próprio);
- imagens estáticas via Qt (não via avcodec);
- GIF animado com loop por `fmod`.

### 3.4 Sondagem e metadados
- `probe()` (duração, dimensões, fps, streams, canais);
- `isAnimatedImage()`;
- `audioPeaks()`;
- `frameCacheIndex()` (chave de cache para L4).

### 3.5 Infraestrutura de apoio
- `DecoderMetrics` (contadores de open/seek/discard/work);
- `ErrorConceal` (Ok/Pending/Eof/Error/Cancelled);
- fachada `Decoder`/`MediaReader` (pimpl, contrato mínimo).

---

## 4. Pontos negativos estruturais

### 4.1 Núcleo concentrado demais
Apesar do split em 4 TUs, `FFmpegDecoder` ainda mistura:
- decode de vídeo e áudio;
- VAAPI;
- sws;
- hold/lookahead;
- GIF loop;
- imagens estáticas;
- métricas.

Isso torna o motor difícil de testar isoladamente e aumenta o risco de regressão.

### 4.2 Estado mutável global no processo
- `s_hwBroken`, `s_hwFailSeq`, `s_hwUserEnabled` (VAAPI);
- `vaapiDevice()` estático (device criado uma vez);
- `DecoderMetrics` singleton;
- `SourcePool::instance()` singleton;
- `FrameCache::instance()` singleton.

Problema: comportamento depende de estado implícito e ordem de inicialização.

### 4.3 Exceções à fachada
O README diz que consumidores devem incluir só `laartman/Decoder.h`. Hoje existem **11 inclusões diretas** de `core/FFmpegDecoder.h`:

1. `src/laartman/Decoder.cpp` (justificado: adapter)
2. `src/colombina/ffmpeg/SourcePool.cpp`
3. `src/colombina/ffmpeg/MediaCache.h`
4. `src/colombina/ffmpeg/FramePipeline.cpp`
5. `src/colombina/render/MesaRenderer.cpp`
6. `src/ui/monitor/FrameWorker.h`
7. `src/ui/monitor/UiDecode.cpp`
8. `src/ui/mesa/PantaloneWidget.h`
9. `src/ui/mesa/PivotWidget.h` / `.cpp`
10. `src/ui/dialogs/SettingsDialog.cpp` (adicionado para toggle runtime de VAAPI)

Impacto: a superfície “congelada” não é tão congelada assim.

### 4.4 VAAPI frágil
- configuração lida do `QSettings` (antes cacheada por processo; agora runtime via toggle);
- auto-cura desliga a GPU para a sessão após falhas;
- fallback silencioso (só log);
- device compartilhado com `thread_count=1`;
- painéis de UI forçam software manualmente.

### 4.5 Hold/lookahead dentro do decoder
`m_lastFrame`/`m_nextFrame` são cache de convenção de exibição. Isso é política de apresentação, não do motor puro. Dificulta testes de determinismo e aumenta memória.

### 4.6 Imagem estática com cache próprio
`m_imageCache` (QImage) duplica responsabilidade de cache que deveria estar em L4.

---

## 5. Código órfão / sem uso real

### 5.1 `FFmpegEncoder` (órfão)
- Local atual: `src/colombina/ffmpeg/FFmpegEncoder.*`
- Uso em produção: **nenhum** (apenas `tst_encoder` e compilação de testes).
- Função: encode/mux in-process.
- Status: bloco pronto para proxy/preview renderizado, mas não ligado.
- Recomendação: **manter como candidato**, mas documentar como “experimental”; se não for usado em 2 releases, remover ou mover para `tools/`.

### 5.2 `DecoderPool` antigo
- Já removido/substituído por `SourcePool`.
- Referências restantes apenas em comentários.
- Recomendação: limpar comentários e documentação que ainda citam “DecoderPool”.

### 5.3 `m_imageCache` / stills via Qt
- Usado para imagens estáticas, mas duplica cache.
- Candidato a simplificação: carregar still sempre via Qt, sem estado persistente no decoder.

### 5.4 `releaseBuffers()`
- Usado, mas é um “escape hatch” de memória.
- Deveria ser responsabilidade de L4 (pool/cache), não do motor.

### 5.5 Artefatos gigantes em disco
- `build/`, `build-appimage/`, `build-asan/`, `build-tsan/` (ignorados, mas ~3,8 GB);
- `squashfs-root/` (~300 MB);
- `packaging/arch/src/` (~907 MB, ignorado).
- Impacto: ambiente lento, risco de confusão de versão.

---

## 6. Dívidas de teste e qualidade

- Cobertura medida anteriormente: decoder ~2,3%, `ProxyManager` 0%, `MesaRenderer` 0%.
- Classes antes aninhadas no `PreviewWidget.cpp` de 5,5k linhas (já extraídas em parte).
- Sanitizers não estão no CI (build-asan/tsan existem, mas não são gate).
- `tst_encoder` testa código órfão (`FFmpegEncoder`).
- Golden frames não são parte da suíte principal (determinismo testado, mas paridade visual não).

---

## 7. Contradições de documentação/versionamento

- README do Laartman fala em **v0.4** (transição concluída).
- Relatório de estudo fala em plano **Laartman v0.3**.
- KERNEL diz Laartman **v0.4**.
- Tags do repo vão até `v0.7.1alpha`.
- Impacto: não fica claro qual é a versão “oficial” do motor.

Recomendação: definir uma única versão do Laartman (sugestão: manter **v0.4** como motor e tratar “0.3” como fase de estudo).

---

## 8. Candidatos a apagar (auditar antes)

| Item | Motivo | Risco |
|---|---|---|
| `FFmpegEncoder` (se continuar órfão) | sem chamador de produção | médio (testes dependem) |
| `m_imageCache` | cache duplicado | baixo |
| `m_lastFrame`/`m_nextFrame` (hold) | política de UI dentro do motor | médio |
| `releaseBuffers()` (a longo prazo) | escape hatch de memória | médio |
| comentários sobre `DecoderPool` | código morto/documentação | baixo |
| artefatos de build/packaging | espaço e confusão | baixo (ignorados) |
| `packaging/arch/src` | cópia antiga de 0.7.1 | baixo (ignorado) |

---

## 9. O que NÃO deve ser apagado

- `FFmpegDecoder` (núcleo) — é o motor.
- `Demuxer` / `PacketReader` — base do I/O.
- `Decoder`/`MediaReader` — contrato público.
- `DecoderMetrics` — usado por overlay/profiler.
- `ErrorConceal` — usado no decode.
- `SourcePool`, `FrameCache`, `FramePipeline` — política L4 essencial.

---

## 10. Próximos passos recomendados

1. **Congelar a versão** do Laartman (v0.4) e corrigir docs.
2. **Auditar `FFmpegEncoder`**: decidir se vira feature (proxy/preview) ou é removido.
3. **Remover cache de apresentação do motor** (`m_lastFrame`/`m_nextFrame`) para L4.
4. **Limpar artefatos** de build/packaging do disco.
5. **Aumentar testes** no motor (seek, VFR, VAAPI, GIF) antes de qualquer rewrite.
6. Só então iniciar a reformulação de performance.

---

## 11. Nota sobre mudanças recentes

Durante esta análise, o toggle de VAAPI foi alterado para funcionar em runtime (sem restart), via `FFmpegDecoder::setHardwareDecodeEnabled()`, e o `SettingsDialog` passou a chamar essa função ao aplicar. Isso adiciona uma exceção justificada à regra de não incluir `core/FFmpegDecoder.h` fora de `src/laartman/`.