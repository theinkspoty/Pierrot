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

## 📼 Direção RETRÔ80/90 (do dono,2026-12-10)

> "A minha edição tem como base VHS e videogame antigo — estética anos
>80/90. No Vegas eu usava muito efeito que simulava isso; quanto mais
> nostálgico, melhor. O que a gente pode colocar no Pierrot que
> lembre isso?"

**Já temos (DNA pronto):** PSX (PS1), TV Simulator (CRT), LAINKA
(Super8), Film Grain, Glow (neon), Flicker, Wave (wow&flutter),
partículas6 tipos,48 presets, aba Looks, tema Japan95.

24. **VHS Simulator** (NativeFx — o maior sonho; SPEC APROVADA): tracking
    noise (banda descendo), dropouts, vazamento cromático horizontal,
    wow&flutter, head-switch (rodapé), OSD `PLAY ▶` + contador —
    determinístico por frame, entra em Stylize + Express + serialização.
25. **Partículas anos90**: sparkle com rastro, warp speed, pixel/blocos
    (combina com o PSX), confete, faísca de rastro longo — tipos novos
    no sistema de partículas já pronto.
26. **Presets "Retrô"** (AnimPresetDock — keyframe + efeito juntos):
    Glitch VHS, Entrada Estrela90, Explosão8bit (usa a fragmentação),
    Roll CRT, Zoom Punch80, Título Neon, PRESS START piscando.
27. **Looks/LUTs no Technicolor** (aba Looks já existe): VHS, Betamax,
    Super8, Camcorder90, Gameboy, CRT, Dreamcast (paleta vivida),
    N64 (empastelado).
28. **Transições retrô** (molde das atuais): glitch com ruído,
    dissolve granulado, corte pra fita, **desligar CRT** (linha branca
    colapsando), **troca de canal** (estático + rolagem), **rebobinar**.
29. **CRT profundo** (TV Simulator +): curvatura de bulbo, máscara de
    fósforo (trinos RGB), bloom.
30. **PS1 aprofundado**: **resolução baixa + upscale nearest**
    (320×240 — o export já tem nearest) + **wobble affine** (textura
    nadando — a marca registrada); frame12fps = preset do LAINKA hold.
31. **N64**: cor **5-bit + dither** (empastelado), **névoa de
    distância** (bruma Mario64), borrão AA suave, wobble (compartilha
    com o PS1).
32. **Dreamcast**: **interlacing480i** (campo alternado em movimento),
    preset de paleta vivida, modo640×480 limpo.
33. **Game Boy**: **4 tons de verde (DMG) +160×144**, paletas Game Boy
    Color (variantes), **grade de pixels LCD**.
34. **SNES/Mega Drive**: **Mode7** (chão girando — Mario Kart/F-Zero),
    faixa de cor por scanline (DMA stripe).
35. **Atari/ZX/8-bit**: **color clash do ZX** (cor por célula8×8),
    pixel gigante +12 cores (TIA), **borda de carga ZX** (loading
    stripes — como transição).
36. **Fantasma de fósforo** (CRT ghost/trail): o rastro da imagem em
    movimento — persistência do tubo.
37. **Macroblocks** (DivX/YouTube2000s): artefato de compressão em
    blocos — retrô digital.
38. **Texto/OSD**: `PRESSIONE INICIAR` piscando (attract mode),
    contador de score, título neon — presets de texto (TextRender).

**Áudio (menção — fica na oficina):** bitcrush/chiptune, AM radio,
wow&flutter de fita, crunch12-bit.

**Política:** tudo vive na aurora (vira main só na0.9 — não risco a
0.8); cada item = molde existente preenchido (TV Simulator → VHS,
partículas → tipos novos, aba Looks → receitas, transições → molde
atual). Ordem de ataque: VHS → Game Boy → fantasma de fósforo →
interlacing → PS1 nearest → N64… (fácil→difícil, tudo em fila).

---

## 🎯 Polimento pedido (dono,2026-12-12)

> "a única coisa que me incomodou... foi o **Pantalone**, a parte de
> **recorte** e algumas coisinhas, mas nada que um pouco de revisão e
> polimento não resolva" — trabalhou o vídeo do canal com a aurora.

- [ ] **Pantalone** (dock `ui/mesa/PantaloneWidget`): o que incomodou
      exatamente — mapear durante a revisão (UX/layout/feedback?);
- [ ] **Recorte** (crop): revisar o fluxo de crop de clipe;
- [ ] **"Coisinhas"** — dono vai enumerar ao longo da edição; anotar
      aqui conforme aparecerem (lista viva).

**Ordem:** depois do `comita` da leva grande (crash+Lynx+Express+
mixer/ímã+caminho A+PS1), este bloco vira a próxima leva de polimento.
