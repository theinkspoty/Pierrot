# Relatório: Compatibilidade do Pierrot com outros editores

**Data:** 2026-12-08 · **Status:** PESQUISA EM ANDAMENTO (inventário do repo +
formatos; este arquivo é o acervo permanente da resposta do usuário)
**Pergunta do usuário:** "posso exportar o projeto pra abrir em outro editor —
um que tenha o que o Pierrot tem, pra não quebrar as animações por keyframe?"

---

## Editores na lista

### ✅ schneidi (confirmado em 2026-12-08)

- **Tem o MESMO tipo de animação do Pierrot**: "keyframes for any animatable
  value", efeitos com keyframes em qualquer ordem, automação de volume/pan com
  pontos/caneta/write-mode, speed ramps (FEATURES.md do
  `github.com/OnkelTheorie/schneidi`).
- **Troca de timeline pronta**: importa e exporta **FCP7 XML, OpenTimelineIO e
  EDL** (`export_timeline` / `import --timeline_file`) — "bring a cut over
  from Premiere Pro or DaVinci Resolve".
- **Ponte com o Pierrot**: hoje o Pierrot só grava `.Blanc` (inventário em
  curso) — a ponte seria **exportar FCP7 XML**, único dos três que carrega
  keyframes de motion (escala/posição/rotação/opacidade). **OTIO e EDL são só
  corte: animação PERDE.**
- **Licença**: schneidi = AGPL-3.0-only, Pierrot = GPL-3.0 → interoperar por
  **formato de arquivo** é livre; **nunca copiar código** (regra do repo,
  `Playback-Plano.md` §licença). Só design, como sempre.
- Já estudado como referência de design: `Arquivos/Arquitetura/Playback-Plano.md`.

### ⏳ Demais editores — pesquisa em andamento

- Inventário do que o `.Blanc` carrega de animação + o que já existe de
  import/export de projeto no código → em curso (agente).
- Veredito dos formatos-alvo (FCPXML, OTIO, MLT/Kdenlive, EDL, AAF) → em
  seguida, com evidência `arquivo:linha`.

---

## Requisitos: o que qualquer formato-alvo precisa carregar

> Preenchido pelo inventário do `.Blanc` (em curso): keyframes de
> escala/posição/rotação/opacidade, interpolação (Bezier com handles,
> elastic/bounce/back), transições com tipo/intensidade, speed/remapping,
> mesas/composições, efeitos por clipe/faixa/master.
