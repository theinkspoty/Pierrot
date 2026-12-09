# Relatório: alfa do OFX — "transparente vira preto / não cai pra camada de baixo"

**Data:** 2026-12-09 · **Status:** DIAGNÓSTICO + FIX APLICADO (OfxHost/OfxRenderer)
**Relato:** "o OFX não cai pra camada de baixo e acaba deixando o transparente
preto — o Vegas faz igual, mas vamos ser melhores".

---

##1. Veredito (1 linha)

A **composição do preview está perfeita** (SourceOver, `PreviewRender.cpp:559/573`)
e o **bake do export é ProRes 4444 com alfa** (`PreRenderSession.cpp:34-36`) — o
alfa morre na **fronteira host↔plugin** (`OfxHost.cpp:596-611/947-957`: o host
**nunca** publica `kOfxImageEffectPropPreMultiplication` nem chama
`GetClipPreferences`) → o plugin devolve **saída opaca** (A=255 com RGB 0 nas
regiões transparentes) → SourceOver cobre a camada de baixo com **preto**.

##2. Cadeia mapeada (fatos)

- **Decode**: frame sai `Format_RGBA8888`, vídeo sem alfa ganha **A=255**
  (`FFmpegDecoderPriv.h:53`, `FFmpegDecoder.cpp:274/527`);
- **Alfa criado ANTES do OFX**: máscaras (`PreviewEffects.cpp:217-276`), chroma
  (`:358-454`), warp (`:155-159`) → preview aplica OFX **por último**
  (`:730-731`, `:828-829`);
- **Host**: entrada/saída em RGBA Byte (`OfxHost.cpp:942-957`), saída pré-preenchida
  **transparente** (`:952-953`), props SEM `PreMultiplication` (`:596-611`),
  ações: Load/Describe/Create/Render/Destroy (`:823-1000`) — **nunca**
  `GetClipPreferences`/`GetRegionOfDefinition`/`IsIdentity`;
- **Renderer**: `convertToFormat(ARGB32_Premultiplied)` **preserva alfa**
  (`OfxRenderer.cpp:126-128`) — não há `fill(black)` em lugar nenhum;
- **Composição preview**: buffer `acc.fill(Qt::black)` é o FUNDO por design;
  camadas com SourceOver respeitam alfa (`PreviewRender.cpp:556-576`);
- **Export**: bake = `prores_ks profile4444 yuva444p10le` ✓; graph com
  `pad color=black@0` p/ mídia com alfa (`ProjectExporter.cpp:688-690`) e
  `overlay` ✓; fundo base `color=c=black` opaco (`:419/522`) = preto
  legítimo onde NÃO há camada; saída final `yuv420p` (`:1580`) = alfa do
  arquivo final descartado (esperado em MP4);
- **Plugins instalados (só2)**: `~/Documentos/pierrot/ofx/{Lainka,NtscRs}.ofx.bundle`
  — **NtscRs declara `OfxImageOpaque`/RGB** (strings no binário) = opaco;
  Lainka só RGBA.

##3. Hipóteses rankeadas

| # | Hipótese | Status |
|---|---|---|
| 1 | **Saída do plugin opaca** (A=255, RGB0) — host sem `PreMultiplication`/`GetClipPreferences` | **CONFIRMADA (raiz)** |
| 2 | Input já sujo/opaco antes do OFX (`applyMotionOn` usa buffer do pool sem `fill` — `PreviewEffects.cpp:711-724`, `LainkaFx.h:66-78`) | possível, só com MotiOn ligado — pendente |
| 3 | Render falhou → fallback devolve input opaco (`OfxRenderer.cpp:121-123`, `OfxHost.cpp:989`) | secundária |
| 4 | Composição/SourceOver/conversão | **DESCARTADA** (corretíssima) |
| Export | formato do bake/pad/premultiply | **DESCARTADO** (ProRes4444+alfa ✓) |

##4. FIX aplicado (modo velocidade)

1. **`OfxHost.cpp`**: publica `kOfxImageEffectPropPreMultiplication =
   kOfxImageUnPreMultiplied` nas props da imagem (declara honestamente o que
   alimentamos: `RGBA8888` straight);
2. **`OfxRenderer::applySingleOfx`**: quando a ENTRADA tem alfa, **restaura o
   alfa da entrada na saída** (`setAlphaChannel`) antes de premultiplicar →
   o RGB do efeito compõe com as camadas inferiores. Cobre **preview e
   export** (o bake usa a mesma função).
   - **Limitação documentada**: um OFX que *cria* alfa (keying) teria o alfa
     sobrescrito — os2 plugins instalados (Lainka, NtscRs) não criam alfa.

##5. Confirmação empírica

```bash
# bake OFX tem alfa? (YAVG ~0 = tem transparência; ~255 = opaco = causa do preto)
ffmpeg -v error -i ~/.cache/Pierrot/Pierrot/ofx/ofx_*.mov \
  -vf "select=eq(n\,10),alphaextract,signalstats,metadata=print" -f null - 2>&1 | grep YAVG
# prova de composição (vermelho visível = alfa OK; preto = bake opaco):
ffmpeg -y -f lavfi -i color=c=red:s=1920x1080:d=1 -i ~/.cache/Pierrot/Pierrot/ofx/ofx_*.mov \
  -filter_complex "[0][1]overlay=shortest=1" -frames:v 1 /tmp/ofx_comp.png
# lacuna do host:
pierrot 2>&1 | grep "\[OFX\] propGet"   # esperado após fix: sem FAILED de PreMultiplication
```

##6. Pendências relacionadas

- **Crash SIGSEGV** (`Pierrot-crash-20261209-033247.txt`, drawClipText→
  applyOfxEffects→qDebug): aguardando `addr2line` + nome do plugin;
- `GetClipPreferences`/`GetRegionOfDefinition` no host (gap de spec, opcional);
- Hypótese2 (buffer sujo do MotiOn) se o fix não fechar;
- Workaround do usuário: **"unificar clipes"** (compound/flatten) — decisão
  de implementar (feature) ou não.
