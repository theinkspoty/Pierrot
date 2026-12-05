// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QMutex>
#include <QString>
#include <list>
#include <memory>

class FFmpegDecoder;

// Pool GLOBAL de decodificadores "quentes" por caminho de arquivo.
//
// Diferente do antigo DecoderPool, NÃO há lease exclusivo nem flag `busy`. Todo
// acesso é compartilhado: várias threads podem segurar o mesmo decoder, e a
// serialização interna do próprio FFmpegDecoder (m_mutex) garante a segurança.
//
// A consequência de desenho é a importante: get()/acquire() NUNCA devolvem
// nullptr por "ocupado". Se o caminho já existe, ele é reusado (ref-counted);
// se não existe e o pool passou do teto, o mais frio é despejado (LRU); se não
// houver o que despejar, o pool abre além do teto por um instante. Assim não
// existe caminho que recuse acesso a uma fonte — e a classe de falha "sem slot
// / ocupado" (quadro vazio por bloqueio) deixa de existir por construção.
//
// Uso:
//   SourcePool& pool = SourcePool::instance();
//   std::shared_ptr<FFmpegDecoder> dec = pool.acquire(path);
//   if (dec) { ... dec->frameAt(t); }   // dec sobrevive ao despejo do pool
//
// O ponteiro shared_ptr mantém a entrada viva mesmo que o pool a despeje, então
// quem já está decodificando nunca perde o decoder no meio do quadro.
//
// release() é mantido apenas por compatibilidade de chamada e é no-op: não há
// posse a devolver. O lastUseMs é atualizado no acquire e no release, para a
// evicção LRU refletir a última utilização real.
class SourcePool {
public:
    // Instância global do processo. Capacidade: PIERROT_DECODER_POOL=<n>
    // (mín. 2), padrão 10.
    static SourcePool& instance();

    explicit SourcePool(int capacity);
    ~SourcePool();

    // Devolve um decoder aberto em `path` (reusa o quente ou abre agora).
    // NUNCA devolve nullptr por "ocupado" — só se o open() falhar de fato.
    std::shared_ptr<FFmpegDecoder> acquire(const QString& path);

    // Compatibilidade: não há lease a devolver. Atualiza o LRU e retorna.
    void release(const QString& path);

    // ── Slot de handoff do prefetch (L4) ─────────────────────────────────
    // O prefetch (thread bg) e a reprodução (FrameWorker) NÃO podem dividir a
    // mesma instância: frameAt() segura o m_mutex 0,5–1,4 s (seek+GOP num
    // H.264 42 Mbps) e o outro thread trava (wrk até 1960 ms medido). O
    // prefetch prepara um decoder À PARTE, posicionado no ponto de corte; no
    // corte a reprodução adota (takeWarm) e o anterior é aposentado
    // (retireWarm) para o próximo prefetch reusar sem re-open.
    // borrowWarm: devolve o slot do caminho (reusa se o prefetch ainda não
    // foi adotado, ou o aposentado se houver); cria+abre fora do lock se vazio.
    // `role` = quem pode adotar (WarmTop/WarmLayer): o slot do topo e o da
    // camada são distintos mesmo quando os dois cortes usam o MESMO caminho
    // (faixas empilhadas do mesmo arquivo) — sem o papel, a camada roubaria
    // o slot do topo no mesmo tick e o topo pagava GOP no corte.
    enum WarmRole { WarmTop = 0, WarmLayer = 1 };
    std::shared_ptr<FFmpegDecoder> borrowWarm(const QString& path, int role, double t);
    // takeWarm: remove do slot e devolve (chamado no corte). O slot é por
    // (path, papel): o worker do topo só leva slots WarmTop, o de camadas
    // só WarmLayer — cada um com seu decoder preparado, sem roubo.
    std::shared_ptr<FFmpegDecoder> takeWarm(const QString& path, int role);
    // true se o SLOT deste papel já está preparado para ESTE alvo (path+t).
    // Guard por alvo, não por caminho: em projeto de arquivo único todos os
    // cortes têm o mesmo path — um hasWarm(path) simples skipava o warm de
    // todos os cortes depois do primeiro (medido: warm só em t=14.1/16.3).
    bool hasWarm(const QString& path, double t, int role) const;
    // retireWarm: devolve um decoder adotado para o slot de reuso (evita
    // re-open a cada corte em projeto de arquivo único). No-op se `dec` não
    // veio do warm.
    void retireWarm(const std::shared_ptr<FFmpegDecoder>& dec);

    // Alias histórico de acquire() (visão compartilhada). Mantido para os
    // chamadores existentes.
    std::shared_ptr<FFmpegDecoder> acquireShared(const QString& path) {
        return acquire(path);
    }

    // Nº de arquivos atualmente abertos (para diagnóstico/overlay).
    int count() const;

    // Já existe entrada aberta para este caminho (quente)?
    bool contains(const QString& path) const;

private:
    struct Entry {
        std::shared_ptr<FFmpegDecoder> dec; // criado no .cpp
        qint64 lastUseMs = 0;               // último acquire/release (LRU)
    };

    // Slot quente do handoff: (path,papel) → decoder preparado pelo prefetch
    // (em voo ou aguardando adoção no corte). Um por par; substituído no
    // borrow se o anterior nunca foi adotado.
    struct WarmEntry {
        std::shared_ptr<FFmpegDecoder> dec;
        double t = 0.0;  // alvo posicionado (fonte); p/ hasWarm(path, t, role)
    };
    QHash<QString, WarmEntry> m_warm;
    // Decoders adotados pela reprodução e devolvidos: o próximo prefetch do
    // mesmo caminho reusa (posição velha, sem re-open) em vez de abrir outro.
    QHash<QString, std::shared_ptr<FFmpegDecoder>> m_retired;

    // Despeja entradas ociosas (use_count==1: só o próprio mapa segura) até o
    // mapa ter `keep` entradas. Nunca despeja uma entrada em uso por alguém de
    // fora (o shared_ptr mantém vivo); se nada for ocioso, retorna sem despejar
    // e o pool ultrapassa o teto temporariamente.
    void evictIdleLocked(int keep);

    int m_capacity;
    mutable QMutex m_mutex;
    QHash<QString, std::shared_ptr<Entry>> m_entries;
    QElapsedTimer m_clock;
};
