# Plano de ataque — v0.9.2 (temporário)

> **Arquivo de trabalho.** Lista do que vamos atacar nesta atualização.
> Conforme avançarmos, marcamos `[x]` aqui e **transferimos pro
> `ROADMAP.md`** — quando tudo estiver no roadmap, este arquivo sai.
>
> Criado em 2027-01-02, na abertura do ciclo 0.9.2 (branch `feature/aurora`).

---

## 1. OFX — o mais valioso (destrava a feature)

- [ ] **C1 — o parâmetro chegar ao plugin**
  - Causa raiz já descoberta (01/01, em execução com o NtscRs):
    `paramGetHandle` recebe `h = &inst + 32`, e no nosso
    `OfxEffectInstance` esse offset cai **dentro do `QString pluginId`**
    (magic lê lixo, nomes saem `"36"`,`"30"`).
  - Correção em2 passos:
    1. **layout** — posicionar um membro válido em offset32 (`props` tem
       8 bytes e encaixa em 24..32, empurrando `paramDefs` pra32);
    2. **recuperação segura** — `inst = h - 32` **só** depois de validar o
       magic em `h-32`, protegendo o caso de `h` não estar em instância.
  - ⚠️ A tentativa anterior (sem validação) deu **SIGABRT** — foi revertida.
- [ ] **A7 — contaminação entre clipes** (vem junto com o C1)
  - Instância cacheada por `pluginId` + `fx.params` vazio (vindo da faixa
    de efeitos) → o clipe herda os valores do anterior.
  - **Latente**: enquanto o C1 não resolve, nada chega ao plugin, então não
    está acontecendo. Corrigir os dois na mesma passada.
- [ ] **Validar** — `tst_ofx_plugins` está em SKIP com aviso
  **"C1 ABERTO"**; fica verde sozinho quando o parâmetro passar a chegar.

## 2. Fase 1 — estabilidade do Express/OFX

- [ ] **A8** — `Clip* m_currentClip` cru × `QVector::insert` no split →
  ponteiro pendurado, escrita em memória liberada. Trocar por ID e
  re-resolver (padrão do `ClipPropertiesWidget`).
- [ ] **A9** — fechar aba do frei0r não reconstrói `m_tabMap` → fecha a
  aba errada.
- [ ] **A13** — `ieClipDefine` copia o mapa antes do plugin escrever e vaza
  o `PropSetStorage`.
- [ ] **A1** — Express sem undo: Ctrl+Z descarta edição de parâmetro em
  silêncio. Padrão `editStart` + coalescência de700 ms (como o text dock).

> Já feito: A10, C5, C3, A12, C4, C2, A5, A6, A2 (ExportBake).

## 3. Fase 2 — contrato preview × export

- [ ] **A3** — tempo: preview usa absoluto, export usa relativo ao clipe →
  plugin dependente de tempo renderiza diferente no arquivo.
- [ ] **A4** — ordem do pipeline invertida (export faz fit→OFX e
  crop/máscara/nativos depois; preview faz crop→…→OFX).
- [ ] **A11** — `GetClipPreferences` com forma errada e resultado
  descartado → o plugin nunca escolhe componente/profundidade.
- [ ] **A14** — `speed ≠1` no bake: `timelineDur = dur/speed` × consumidor
  `-t dur*speed` — **confirmar em runtime**.

## 4. Text Animator (complementos)

- [ ] Propriedade **Blur In** (hoje: Opacidade, Posição Y, Escala, Tracking)
- [ ] **Ligar OFX e Mesa** — hoje os dois usam1 PNG estático por clipe, então
  texto animado **não anima** com esses efeitos (só preview e caminho
  padrão do export animam)
- [ ] Gating: presets de texto só afetam clipe de texto (hoje aplica em
  qualquer clipe sem efeito visível)

## 5. Performance — medir antes de otimizar

### 5a. Lainka — picos que travam a máquina (reportado pelo dono, 02/01)

**Sintoma:** picos altos de CPU ao aplicar LAINKA, chega a travar o PC.

**Diagnóstico (leitura do código):**

- Roda **na thread principal** em3 pontos do preview
  (`PreviewEffects.cpp:823`, `PreviewReady.cpp:372`,
  `PreviewRender.cpp:416/842`) — só o export (`LainkaRenderer`) roda fora.
- **Cópia profunda do quadro por passe**: `const QImage src = img;` com
  escrita in-place (`NativeFx.h:98,138,210,361`) → o COW desanexa →
  **8 MB @1080p / 33 MB @4K por passe**, e há vários passes (15 parâmetros).
- **Blur aproximado com duas escalações** (`NativeFx.h:296-298`) →
  **duas alocações + cópias por quadro**; mais uma em `:495`.

**O que já ajuda (não mexer):** `m_lainkaQuantizedTime` (não recalcula se
o tempo quantizado não mudou), `m_lainkaPrevFrame` (efeitos temporais),
`m_cropMemoTime`.

- [ ] **Buffer scratch reaproveitado** — uma `QImage` persistente por
  tamanho/formato em vez de alocar/desanexar por passe. **Maior retorno,
  menor risco.**
- [ ] **Cache do resultado** por `(clipId, tempo quantizado)` — se nada
  mudou, reusa o quadro já tratado.
- [ ] **Mover pro worker** — os coils `preview-layers` já existem; tirar o
  LAINKA da thread da UI resolve o travamento de vez.
- [ ] Blur sem escala dupla (scratch de trabalho no lugar do `scaled()`).
- [ ] **Medir antes e depois** com `PIERROT_PERF_DEBUG=1` (item5b).

### 5b. Medição geral

- [ ] **Rodar `PIERROT_PERF_DEBUG=1`** num projeto real (4K) e anotar o
  estágio que domina: `compositeNs`, `prefetchHit`, decode, pintura
- [ ] Decidir o alvo com número na mão (não no achismo)

Candidatos já mapeados no `ROADMAP.md`:

- [ ] **Smart render** — re-exportar trechos intactos com `stream copy`
- [ ] **Proxy por faixa** — `Track::proxyPreview` + perfil editável +
  proxy in-process
- [ ] **Consolidar decode multi-thread** (unificação já feita, falta
  consolidar)
- [ ] **RAM em 4K** — auditoria dos buffers
- [ ] **GPU na composição** — `MesaRenderer` é100% CPU
- [ ] **Métrica de abertura** e **benchmark no CI**

## 6. Extras e dívida

- [ ] **ToolsDock nos presets de workspace** — só `show()`, nunca restaura
  a largura (quem cresceu mantém o tamanho errado em qualquer preset)
- [ ] **Teste de corte a60 fps** — a arquitetura está correta (timer8ms +
  `firstGrid`), mas não há prova automatizada
- [ ] **Lainka pra Linux** — o `.ofx` atual é PE32+ do Windows, não carrega
  (o `tst_ofx_plugins` acusa `invalid ELF header`)
- [ ] **Strings óbitas** no `strings.txt` (9) + `gen_en.py`
- [ ] Médios/baixos da auditoria (§5 do
  `Relatorio-Auditoria-Ofx-Express.md`) — ~25 itens

---

## Ordem de ataque sugerida

1. **C1 + A7** (§1) — destrava a feature e é o que o teste já acusa
2. **Fase 1** (§2) — estabilidade, itens rápidos primeiro (A9, A13, A8, A1)
3. **Medir performance** (§5) — só a medição, a otimização vem depois
4. **Fase 2** (§3) — paridade preview × export
5. **Text Animator + extras** (§4, §6)

---

## 0. Bugs achados no uso prático (inbox)

> Aqui vão entrando **coisas pequenas** que aparecem no uso do dia a dia —
> as que não têm nem investigação ainda. **Não é pra implementar às cegas:**
> primeiro caçar o ponto de ataque (arquivo + linha ou passo de
> reprodução), anotar aqui, e só depois atacar.
>
> **Formato por item:**
> ```
> - [ ] <o que aparece> — <onde/reprodução> — <ponto de ataque: arquivo:linha>
> ```
> Quando sair daqui, vira item de verdade (§1–§6) ou vai pro ROADMAP.

*(vazio — primeira entrada quando aparecer no uso)*

