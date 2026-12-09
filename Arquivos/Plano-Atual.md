# Plano atual (fila viva)

> "Vai anotando o que a gente vai fazer" — documento VIVO: a fila em ordem
> de ataque, atualizado a cada entrega (status + commit). Ideias completas
> em `Ideias-usuario.md`; planos técnicos detalhados nos relatórios.

**Atualizado em:** 2026-12-09

---

##✅ Entregues recentemente (working tree, commit no seu ritmo)

0. **Central de mídia sem repetição** — `importPaths` dedupe por caminho +
   aviso de ignorados (Ideias #2);
0.5 **OFX host v2: P1 + P2** (item1 abaixo, detalhado).

##🔴 Imediato (em andamento)

1. **OFX host v2** ✅ **P1 + P2 ENTREGUES** (working tree, commit no seu
   ritmo): profundidade honesta (só Byte), `GetClipPreferences`,
   `IsIdentity` (pula render), **`Begin/EndSequenceRender`** com bracket
   automático (abre no1º frame, fecha em salto/volta >0.5s e no destroy) =
   plugins temporais destravados. **Restam:** RoD (P1.5 — adiado com
   justativa: nosso host compõe frame inteiro) e **P3** (tiles/threads/
   cache de sequência — fase de performance, depois);
2. **Referências Vegas** → usuário vai juntar prints em
   `~/Pierrot-medicoes/referencias-vegas/` → eu leio e gero o mapeamento
   referência → specs (alimenta a #16 do v0.9 e separa o que é funcional
   já no0.8);
3. **`addr2line` do crash + nome do plugin** → **bloqueado no usuário**
   (P0 do host v2: SIGSEGV drawClipText→applyOfxEffects).

## 🟡 Próximos (sem dependência externa)

4. **Cabeçalho de faixa minimizável** (Ideias #7): `kHeaderW=150` fixo →
   estado + alternância + QSettings;
5. **Reverb — núcleo A** (`Relatorio-Reverb-Plano.md` §4): ConvReverb
   particionada (fftRadix2) no AudioFxDsp → `afir` no export → dropdown de
   presets;
6. **Unificar v2**: rodar os pré-renders (OFX/frei0r) no projeto temporário
   do "unificar" (hoje avisa e perde);
7. **S2 resto**: O2 (bake estilo bobinas) ou O3 (supersample) — O1 já
   entregue;
8. **S3 tick**: de-click no export (crossfade de costura);
9. **Undo estrutural**: padronizar em pré + motor restaura-e-popa
   (`Relatorio-Undo-2-Acoes.md` §5) — instrumentação já entregue;
10. **A4?** não — A4 entregue. **A5 entregue.** Pendências de áudio restam:
    **A3 loudnorm** (decisão a/b/c do usuário) e **teto do master**
    (decisão, adiada);

## ⏳ Dependências do usuário

- **A3**: escolher a/b/c (recomendação: b);
- **Teto do master** (granulado): clip vs limiter (adiado);
- **Referências Vegas** (pasta);
- **Teste de trabalho bruto** do checklist (`plano-teste-trabalho.md`);
- **Commits**: ritmo dele (última leva: `8c0a5d9` + `930bf65`).

## 📅 Futuro

- **v0.9**: passe de aparência nível Vegas (Ideias #16, com as specs das
  referências);
- **FCP7 XML** (compatibilidade com Premiere/Resolve/schneidi —
  `Relatorio-Compatibilidade-Editores.md`);
- **Fase D**: ferramentas profissionais de áudio (EQ pro com analisador,
  LPF/HPF/notch, presets — `Relatorio-Audio-Paridade.md` §5);
- Limpeza de mídias duplicadas existentes (Ideias #14);
- OFX: P2 (`BeginSequenceRender` — temporais) e P3 (tiles/threads/cache).
