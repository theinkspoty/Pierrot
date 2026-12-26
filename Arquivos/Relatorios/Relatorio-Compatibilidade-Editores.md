# Relatório: Compatibilidade do Pierrot com outros editores

**Data:** 2026-12-08 · **Status:** INVENTÁRIO DO REPO CONCLUÍDO
**Pergunta do usuário:** "posso exportar o projeto pra abrir em outro editor —
um que tenha o que o Pierrot tem, pra não quebrar as animações por keyframe?"

---

## 1. Resposta direta (estado HOJE)

**Não existe export do PROJETO com animação.** O único intercâmbio
implementado é **EDL CMX3600, e ele carrega SÓ cortes**:

- `src/colombina/export/NleInterchange.h:33-36` (`buildEdl()`): "apenas
  cortes nas faixas de vídeo e áudio; efeitos/transform/texto/blend não são
  representados em EDL e são ignorados";
- `src/colombina/export/NleInterchange.cpp:123-125`: rodapé gravado no
  arquivo — "EDL CMX3600 representa apenas cortes; efeitos, transformação,
  texto e blend não são preservados";
- UI: `MainWindowActions.cpp:135-141` (menu "Exportar EDL…" / "Importar
  EDL…"), `MainWindow.cpp:1149-1202` — tooltip diz "compatível com
  Davinci, Premiere", mas **só os cortes**;
- **FCPXML existe só como promessa**: `NleInterchange.h:14` menciona
  "EDL / FCPXML", porém `grep FCPXML NleInterchange.cpp` → **zero**;
  `ROADMAP.md:75` "[ ] EDL/XML/AAF import/export";
- **Zero** de OTIO, MLT/Kdenlive, AAF, `.prproj`, `.veg`, `.drp`
  (`ROADMAP.md:113` e `Arquivos/Relatorios/Relatorio-Analise-Engenharia.md:195` adiam
  AAF/OMF deliberadamente);
- `.Blanc` = JSON próprio (`schemaVersion=2`, `formatGroup="0.8"`,
  `Project.cpp:756-759`) — **nenhum outro editor lê**.

## 2. Editores na lista

### ✅ schneidi (confirmado em 2026-12-08)

- **Tem o MESMO tipo de animação do Pierrot**: "keyframes for any animatable
  value", efeitos com keyframes em qualquer ordem, automação de volume/pan
  com pontos/caneta/write-mode, speed ramps (FEATURES.md do
  `github.com/OnkelTheorie/schneidi`);
- **Troca de timeline pronta**: importa e exporta **FCP7 XML, OpenTimelineIO
  e EDL** (`export_timeline` / `import --timeline_file`);
- **Ponte**: o schneidi abre **FCP7 XML** → é o formato que o Pierrot
  precisaria exportar pra animação passar (ver §3);
- **Licença**: schneidi AGPL-3.0-only × Pierrot GPL-3.0 → interoperar por
  **formato de arquivo** é livre; **nunca copiar código** (regra do repo,
  `Playback-Plano.md` §licença). Só design;
- Referência de design já estudada: `Arquivos/Arquitetura/Playback-Plano.md`.

### ⏳ Premiere Pro e DaVinci Resolve

- Hoje: abrem o **EDL exportado = cortes só**;
- Com FCP7 XML: ganhariam keyframes de motion + transições.

### ⏳ Kdenlive / Shotcut

- Formato nativo **MLT XML** (com keyframes) — nenhum dos dois no Pierrot.

## 3. Veredito por formato (o que cada um carrega de animação)

| Formato | Corte | Keyframes/transições | Quem abre | Pierrot |
|---|---|---|---|---|
| **EDL CMX3600** | ✅ | ❌ | Premiere, Resolve, schneidi | ✅ **implementado** (só corte) |
| **FCP7 XML** (xmeml) | ✅ | ✅ motion + transições | Premiere, Resolve, **schneidi** | ❌ prometido como "FCPXML" |
| **FCPXML** (fcpxml) | ✅ | ✅ (rico) | Resolve, Final Cut | ❌ |
| **OTIO** | ✅ | ❌ (timeline only) | ferramentas OTIO | ❌ |
| **MLT XML** | ✅ | ✅ (keyframes MLT) | Kdenlive, Shotcut | ❌ |
| **AAF** | ✅ | parcial | Avid, Premiere | ❌ (adiado) |

> **Atenção de design:** FCP7 XML ≠ FCPXML. O schneidi (e o Premiere)
> trocam **FCP7 XML**; o ROADMAP do Pierrot cita "FCPXML". Escolher
> **FCP7 XML** cobre Premiere + Resolve + schneidi de uma vez — decisão
> pendente.

## 4. Requisitos: o que o formato-alvo precisa carregar (o `.Blanc` tem)

1. **Keyframe completo**: tempo, valor, **interpolação com os 7 modos**
   (Linear/Smooth/Step/Bezier/Elastic/Bounce/Back — `Project.h:112-120`) e
   **4 alças bezier** `ox/oy/ix/iy` (`Project.h:122-134`);
2. **Todas as curvas**: 16 do clipe (opacity, volume, tx/ty, scale, rotation,
   scaleX/Y, anchor, crop, speed, clipZ/rotX/rotY — `ClipAttrs.h:245-262`) +
   11 da faixa (`kfVolume/kfPan/…`, `Project.cpp:592-604`) + 11 da
   câmera/Mesa (`kfCam*`, `Project.cpp:187-207`) + `kfAngle` (multicam) +
   máscaras animadas (`Project.cpp:335-340`);
3. **Transições**: tipo + duração + easing + direção + intensidade
   (`Transition.h:27-35`);
4. **Fades** (`fadeIn/fadeOut`) e velocidade base + **`kfSpeed`**
   (time-remapping por integral, `Project.h:712-741`);
5. **Efeitos** por clipe/faixa/master (LUT, curvas, stacks OFX/frei0r…);
6. **Estrutura**: grupos, blend modes, máscaras, multicam, textos
   compartilhados, marcadores, Mesas.

## 5. O que VAI SE PERDER mesmo no melhor formato (sem equivalente)

- **Mesas** = composição estilo After Effects com **câmera 3D animável e
  motion blur por amostragem** (`Project.h:290-341`);
- **Velocidade não-linear por integral** (`Project.h:725-741`);
- Interpolações **Elastic/Bounce/Back**;
- Efeitos exclusivos **LAINKA, MotiOn, PSX, mesh warp**;
- Máscaras animadas por keyframe; automação de mixer `kfVolume/kfPan`.

## 6. Testes existentes de intercâmbio

`tests/tst_edl.cpp:6-120` (round-trip só de cortes);
`tst_serialization.cpp` (lossless: `:276-281`, `:333-335` kfOpacity
bezier + kfSpeed, `:374-377` kfVolume/kfPan, `:302-306` transição);
`tst_keyframes.cpp` (interpolações).
