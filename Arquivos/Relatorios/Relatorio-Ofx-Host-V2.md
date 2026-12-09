# Plano: OFX Host v2 — compatibilidade de plugin "nível Vegas"

**Data:** 2026-12-09 · **Status:** PLANO (host atual = v1; nada implementado
além do que já está no código)
**Pedido:** "deixar tão profissional quanto no Vegas — ainda estamos na
primeira versão da compatibilidade do plugin".

---

##1. O que o host v1 FAZ hoje (baseline)

- Suites: image effect (props/param/clipping/message) + render direto;
- Ações chamadas: `Load`, `Describe`, `DescribeInContext`, `CreateInstance`,
  `Render`, `Destroy` (`OfxHost.cpp:823-1000`);
- Imagem: **só Byte + RGBA** na prática (`:942-957`), saída preenchida
  transparente (`:952-953`);
- `SupportsTiles=0`, `SupportsMultiResolution=0`, `TemporalClipAccess=1`
  (`:130-136`); anúncio no describe: RGBA/RGB + **Byte/Short/Float**
  (`:810-815`) — **mismatch**: anuncia o que não fornece;
- Recém-adicionado: `PreMultiplication=UnPreMultiplied` nas props da imagem
  + **restauração do alfa da entrada** na saída (fix "não cai pra camada de
  baixo", `OfxRenderer.cpp`);
- Pré-render (bake) p/ export: ProRes 4444 ✓.

##2. Gap vs host profissional (por prioridade)

### P0 — estabilidade (em aberto)
1. **Crash SIGSEGV** `drawClipText → applyOfxEffects → qDebug`
   (`Pierrot-crash-20261209-033247.txt`) — aguardando `addr2line` dos frames
   #4/#5 + nome do plugin; provável heap corrompido pelo render com imagem
   de texto.

### P1 — correção de spec (faz plugin "funcionar direito")
2. **`GetClipPreferences`** (nunca chamado): é onde o plugin diz o que
   QUER (componentes, profundidade, premultiplication, ROI). Sem ele,
   plugins com expectativas fora de RGBA-Byte se comportam mal (ex.:
   NtscRs declara Opacity/RGB);
3. **Profundidade honesta**: anunciar só `kOfxBitDepthByte` (ou implementar
   Short/Float de verdade) — anunciar o que não se dá = plugin escolhe
   Float e recebe lixo;
4. **`kOfxImageEffectPropPreMultiplication`** já setado ✓ (v1.5) — confirmar
   com `GetClipPreferences` se o plugin quer PreMultiplied e respeitar;
5. **`GetRegionOfDefinition`** (padrão = bounds ✓ — plugins que pedem RoD
   custom erram a área);
6. **`IsIdentity`** (plugin pode dizer "sou identidade neste tempo" →
   pular render = preview mais leve).

### P2 — temporal/sequência (faz plugin "profissional de verdade")
7. **`BeginSequenceRender`/`EndSequenceRender` + `Abort`**: habilita
   plugins temporais (motion blur, denoise temporal, optical flow) — hoje
   cada frame é Render isolado sem estado de sequência;
8. **`kOfxImageEffectPropTime`/`FrameRate`/`RenderScale`** completos por
   frame (hoje só RenderScale);
9. **`GetFramesNeeded`** (dependência temporal entre frames).

### P3 — performance/cobertura
10. **Tiles/SupportsTiles** (hoje desligado — plugins otimizados por tile
    rodam inteiros);
11. **Multithread suite** (plugins que usam `multithreadSuite` hoje recebem
    fallback single-thread);
12. **Sequence cache** (evitar re-render do mesmo tempo em preview×export);
13. **OFX no texto**: crash (P0) + validar resultado (raster canvas inteiro
    é o mesmo espaço do vídeo ✓).

##3. Ordem de ataque sugerida

```
1. P0 crash (addr2line)         ← IMEDIATO, depende do usuário
2. P1.2 GetClipPreferences      ← maior ganho de compatibilidade
3. P1.3 profundidade honesta    ← 1 linha no describe
4. P1.5/6 RoD + IsIdentity      ← barato
5. P2.7 BeginSequenceRender     ← destrava plugins temporais (Vegas-like)
6. P3 (tiles/threads/cache)     ← performance, depois
```

##4. Como medir "compatibilidade profissional"

- Matriz de plugins: os2 instalados (Lainka, NtscRs) + lista de referência
  (Dekriscript? FXHOME? plugins grátis comuns) — para cada um: carrega?
  describe ok? render ok? alfa ok? temporal ok?
- Comando: `pierrot 2>&1 | grep "\[OFX\]"` (todos os warnings do host);
- Teste de regressão: `tst_exporter` com bake OFX (hoje só cobre Lainka
  texto) — adicionar caso OFX quando P0 fechar.
