# Ideias do usuário (backlog)

> Acervo das ideias/sugestões do dono do projeto — eu anoto aqui na hora que
> ele solta. Status: 🆕 nova · 🔧 em estudo/implementação · ✅ entregue ·
> 📋 planejada (relatório próprio). Convenção: toda ideia vira entrada
> aqui; quando vira código, o status muda e o commit/relatório é linkado.

---

##✅ Entregues

1. **Unificar clipes** (compound estilo Vegas) — "pega um e outro, renderiza
   num clipe só, o OFX pega nos dois e é mais leve". Flatten com preview de
   perda (OFX/frei0r dentro são perdidos no bake). Commit `8c0a5d9`
   (menu "Unificar seleção em clipe…").
2. **Central de mídia sem repetição** — reimportar pasta/arquivo que já está
   no projeto não duplica mais (dedupe por caminho + aviso de ignorados).
   Commit da leva (MediaPoolWidget::importPaths).
3. **OFX "não cai pra camada de baixo"** — transparente do efeito compõe
   com as camadas de baixo (prop PreMultiplication + restauração do alfa da
   entrada). Relatorio-Ofx-Alfa.md.
4. **Lainka/OFX/frei0r/efeitos em clipes de texto** — texto de primeira
   classe nos efeitos (L6). Relatorio-Texto-Lainka.md.
5. **Escala estilo Vegas** ("Maintain Aspect Ratio = No" → estica pra
   preencher) — botão "Preencher quadro (esticar)" nas propriedades.
   Relatorio-Enquadramento-Aspecto.md (Opção B).
6. **Reverb "não é profissional"** → caminho A escolhido (convolução + IR +
   presets); base `ReverbIr.h` entregue, núcleo pendente.
   Relatorio-Reverb-Plano.md.

##🆕/🔧 Em estudo

7. **Minimizar o cabeçalho de faixa estilo Vegas** (2026-12-09) — encolher
   o header numa tira fina p/ ver mais faixas. Fato do estudo: a largura é
   **fixa** `kHeaderW = 150` constexpr (`TimelineWidget.h:36`, "estilo
   Premiere") usada em TODO o hit-test/paint (TimelineDrag*.cpp) — vira
   estado variável + ação de alternar (duplo-clique no header ou menu);
   persistir em QSettings.
8. **OFX host v2** (compatibilidade "nível Vegas") — plano fechado em
   Relatorio-Ofx-Host-V2.md: P0 crash (addr2line pendente) → P1
   GetClipPreferences + profundidade honesta + RoD + IsIdentity → P2
   BeginSequenceRender (temporais) → P3 tiles/threads/cache.

##📋 Na fila (planejadas)

9. **Reverb — núcleo**: ConvReverb particionada (usa fftRadix2) +
   `afir` no export + dropdown de presets (Relatorio-Reverb-Plano §4).
10. **Undo "volta2 ações"** — diagnóstico fechado (Relatorio-Undo-2-Acoes),
    instrumentação `PIERROT_UNDO_DEBUG` entregue; correção estrutural
    (padronizar em pré + motor restaura-e-popa) na fila.
11. **S2 tremida** — O1 (nearest-even) entregue; O2 (bake estilo bobinas) /
    O3 (supersample) para o salto de qualidade completo.
12. **S3 áudio** — de-click do export (tick nos cortes); teto do master
    (clip vs limiter) adiado pelo usuário.
13. **A3 loudnorm** — decisão a/b/c pendente (recomendação: b).
14. **Mídias duplicadas já existentes** — comando "limpar duplicadas
    (manter a usada)" (não automático: clipes referenciam ids).
15. **Efeitos básicos × OFX dentro de "unificar"** — bake perde OFX/frei0r
    (aviso atual); v2 = rodar os pré-renders no projeto temporário.
16. **Passe de aparência nível Vegas — ALVO v0.9** (decisão do usuário
    2026-12-09: "melhorar o nosso na versão 9"). **Mapeamento pronto em
    `Referencias-Vegas.md`** (prints em `~/Pierrot-medicoes/referencias-vegas/`):
    Vegas é "sólido e bonito" por coerência — paleta escura consistente,
    densidade alta sem poluir, contraste nos pontos certos. Base nossa já
    existe (tema Japan95, paletas, themeColors()); falta o passe: alturas
    de linha iguais, tipografia padronizada, estados hover/foco, ícones no
    mesmo estilo.
17. **Badge `fx`/⋯ no canto de cada clipe** (abre efeitos/propriedades
    dali — estilo Vegas, `Referencias-Vegas.md` §2.4). **✅ VISUAL
    ENTREGUE** (descoberto2026-12-09): `TimelinePaintClips` já pinta
    badges na **base direita** do clipe — `FX` laranja, `3D`, multicam
    `MC a/b` e speed `1.61×`, com fundo escuro arredondado (paridade
    Vegas). **Resta:** o **clique** (abrir efeitos/propriedades dali) —
    é lógica, decidir se entra na aurora ou vira0.9 funcional.
18. **Curva de automação arrastável NA faixa** (Bézier sobre o waveform,
    sem abrir dock — `Referencias-Vegas.md` §2.2).
19. **Keyframes em lanes com cor POR PROPRIEDADE** (losango colorido =
    property identity de relance — §2.1). **✅ ENTREGUE** (lasanha da
    branch `vegas-tracks-visual`, descoberto em2026-12-09):
    `drawKeyframeDiamonds` pinta13 propriedades com cores distintas
    (opacidade branca, escala azul, rotação roxa, volume verde…) em
   2 lanes alternadas; linha do envelope sincronizada com a cor da
    propriedade (mesma cor do losango). **Resta:** rótulo do nome da
    propriedade na lane (estilo Vegas "Brightness and Contrast").
20. **Waveform tingido com a cor da faixa** (§2.3) — **✅ ENTREGUE**
    (mesma branch): corpo no tom ESCURO da cor da faixa + onda no tom
    CLARO do mesmo matiz (paleta Vegas, TimelinePaintClips).
21. **Botões visíveis no Express: × e olhinho** (pedido2026-12-09):
    "um X visível pra poder excluir o efeito e um olhinho visível pra
    ativar/desativar". **Achado:** os dois botões JÁ existem no código
    (`closeBtn` × remove e `eyeBtn` ◉/◉ alterna — ExpressWidget ~845–890)
    mas estão `background:transparent; border:none` — **só aparecem com
    hover**. O passe = deixá-los sempre visíveis (versão sutil: borda/
    fundo discreto no repouso, hover mantido). Encaixa na aurora (só
    QSS/paint).
