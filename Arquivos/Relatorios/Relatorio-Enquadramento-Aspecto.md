# Relatório: enquadramento de imagem/vídeo (proporção) — plano da feature

**Data:** 2026-12-08 · **Status:** PESQUISA CONCLUÍDA (nenhum código alterado)
**Pedido do usuário:** feature estilo Vegas — "desativar *Maintain Aspect
Ratio* → a imagem estica pra preencher o quadro do projeto".
**Confirmado na web:** no Vegas é `Event Pan/Crop → Source → Maintain aspect
ratio = No` + `Stretch to fill frame = Yes` (+ atalho *Match Output Aspect*).

---

## 1. Como funciona HOJE — sempre "manter proporção" (contain + letterbox)

- **Preview**: `PreviewRender.cpp:296-301` — `fit = min(pw/iw, ph/ih)`
  (contain); área vazia = preto. Espelho obrigatório nos handles de máscara:
  `PreviewOverlay.cpp:173,182`.
- **Export**: `ProjectExporter.cpp:704-708` (e ramo com crop `:698-702`) —
  `scale=W:H:force_original_aspect_ratio=decrease, pad=W:H:(ow-iw)/2:…`;
  banda Mesa idem (`:569-579`); texto não passa por pad (`:655-666`).
- **Nenhuma flag de proporção existe** (grep `maintainAspect|letterbox|fill`
  em `src/` → zero). Nada planejado no ROADMAP/relatórios.

## 2. O que já existe (a base da feature)

- `Clip::scaleX`/`scaleY` **separados** + `kfScaleX/kfScaleY`
  (`Project.h:537-538,624-627`) — **já dá pra esticar hoje** pelos campos
  "Escala X (%)/Escala Y (%)" (`ClipPropertiesWidget` MOTION `:549,:558`);
  preview e export aplicam a escala **depois** do contain/pad → paridade
  mantida (agent confirmou o caminho nos dois).
- UI já tem `addCheckRow` com undo (`ClipPropertiesWidget.cpp:289-308`).

## 3. Duas opções de design

### Opção B — "botão preencher" (RECOMENDADA p/ v1, risco ~zero)
- Botão **"Preencher quadro"** nas propriedades do clipe (após Escala Y):
  calcula e **define** `scaleX = (pw/iw)/fit`, `scaleY = (ph/ih)/fit` (valor
  ABSOLUTO, não composto — um dos dois fica1, o outro >1);
- **Nenhuma mudança** em preview, export, overlay, pré-renders, Mesa ou
  rotação — usa o pipeline existente já validado;
- Undo/grupo segue o molde `addCheckRow`+`beginEdit`; cópia de atributos já
  leva `scaleX/scaleY`;
- Contras: valor "crava" nos campos de escala (visível = editável, pode ser
  recurso); se o projeto mudar de proporção depois, não re-adapta sozinho.

### Opção A — flag semântica `maintainAspect` (estilo Vegas, v2)
- `bool maintainAspect = true` (`Project.h` p/ `crop*`), serialização no
  molde dos bools existentes (`ClipAttrs.h` `:183-197/:366-385`), grupo no
  clipboard (`TimelineClipboard.cpp:350-355`);
- Preview: fit vira fitX/fitY quando OFF (`PreviewRender.cpp:296-301` +
  espelho `PreviewOverlay.cpp:165-185`);
- Export: OFF → `scale=W:H` sem `decrease` e sem `pad` (`:704-708`,
  `:698-702`, banda Mesa `:573-578`);
- Pré-renders OFX/LAINKA: `KeepAspectRatio` → estica quando OFF
  (`OfxExportRenderer.cpp:102-115`, `LainkaRenderer.cpp:130-143`);
- UI: `addCheckRow("Manter proporção", …)` em `ClipPropertiesWidget` (ou
  TransformDialog/menu de contexto);
- Contras: toca7+ pontos, riscos em keyframes×letterbox×rotação, transições,
  Mesa/Pantalone (`PantaloneKeys.cpp:219-228`, `MesaRenderer.cpp:187`),
  câmera Mesa.

## 4. Riscos (só relevantes p/ Opção A)

1. Ordem: no export o pad vem **antes** de `kfScaleX` e da rotação
   (`rotDims`, `:910-925`) — manter a mesma ordem do preview;
2. Transições (zoom/spin/slide) usam `main_w/main_h` — o clipe esticado
   precisa casar com `transition::evaluate`;
3. Pré-renders OFX/LAINKA assam contain em W×H — hoje já divergem com crop;
4. Mesa/Pantalone modelam CONTAIN (`PantaloneKeys`, `MesaRenderer`);
5. Câmera Mesa redefine enquadramento — interação a definir;
6. Paridade do letterbox preto (preview `canvasBg` × export `pad=black`) —
   não quebrar no modo fill com mídia transparente (`padColor :688-690`).

## 5. Recomendação

**Opção B primeiro** (1 clique, risco zero, entrega o uso do usuário hoje) e
a **Opção A** como v2 se ele quiser a semântica "flag que se adapta quando o
projeto muda de proporção". Testes: `tst_serialization` (se A) + caso em
`tst_exporter` com escala preenchendo (B, já exercitado pelos campos).

## 6. Testes

- B: caso em `tst_exporter` — clipe com scaleX de fill → saída sem letterbox
  (hoje não há assert de `force_original_aspect_ratio`);
- A: round-trip em `tst_serialization.cpp:127` (molde de campo novo).
