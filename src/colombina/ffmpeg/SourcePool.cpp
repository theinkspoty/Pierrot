// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "colombina/ffmpeg/SourcePool.h"

#include "laartman/core/FFmpegDecoder.h"

SourcePool& SourcePool::instance() {
    static SourcePool pool([] {
        bool ok = false;
        const int n = qEnvironmentVariableIntValue("PIERROT_DECODER_POOL", &ok);
        return (ok && n >= 2) ? n : 10;
    }());
    return pool;
}

SourcePool::SourcePool(int capacity)
    : m_capacity(qMax(2, capacity)) {
    m_clock.start();
}

SourcePool::~SourcePool() {
    // As threads de decode já foram paradas (PreviewWidget::~) antes deste
    // ponto; os FFmpegDecoder restantes morrem aqui, fechando seus arquivos.
    QMutexLocker l(&m_mutex);
    m_entries.clear();
}

std::shared_ptr<FFmpegDecoder> SourcePool::acquire(const QString& path) {
    std::shared_ptr<Entry> e;
    {
        QMutexLocker l(&m_mutex);
        auto it = m_entries.find(path);
        if (it != m_entries.end()) {
            it.value()->lastUseMs = m_clock.elapsed();
            e = it.value();
        } else {
            // Caminho novo: despeja ociosos (LRU) até sobrar 1 slot. Se nada
            // for ocioso, segue além do teto (derrubar decoder em uso é pior
            // que memória temporária) — nunca devolvemos nullptr por "cheio".
            evictIdleLocked(m_capacity - 1);
            e = std::make_shared<Entry>();
            e->dec = std::make_shared<FFmpegDecoder>();
            e->lastUseMs = m_clock.elapsed();
            m_entries.insert(path, e);
        }
    }
    // open() é lento (~500-800ms): fora do mutex do pool. O FFmpegDecoder
    // serializa aberturas concorrentes do MESMO decoder (checagem idempotente
    // sob o lock dele). Falha de open remove a entrada.
    if (!e->dec->isOpen() && !e->dec->open(path)) {
        QMutexLocker l(&m_mutex);
        if (m_entries.value(path) == e) m_entries.remove(path);
        return nullptr;
    }
    return e->dec;
}

void SourcePool::release(const QString& path) {
    // Não há lease a devolver: o acesso é compartilhado. Só atualiza o LRU para
    // que a evicção reflita a última utilização real.
    QMutexLocker l(&m_mutex);
    auto it = m_entries.find(path);
    if (it != m_entries.end()) it.value()->lastUseMs = m_clock.elapsed();
}

// ── Slot de handoff do prefetch ─────────────────────────────────────────────
// Ver SourcePool.h: o prefetch prepara um decoder À PARTE (nunca partilha o
// m_mutex com a reprodução); no corte a reprodução adota via takeWarm.

// Key do slot quente: POR (path, papel). Um slot por path conflitava quando
// o frame0 do TOPO e o warm da CAMADA miravam o mesmo arquivo (faixas
// empilhadas): o borrowWarm de um papel devolvia nullptr para o outro e o
// prefetch falhava em loop (31 re-pedidos medidos no corte em8.367).
static QString warmKey(const QString& path, int role) {
    return role == SourcePool::WarmLayer ? path + QChar(1) : path;
}

std::shared_ptr<FFmpegDecoder> SourcePool::borrowWarm(const QString& path, int role, double t) {
    const QString key = warmKey(path, role);
    {
        QMutexLocker l(&m_mutex);
        auto it = m_warm.find(key);
        if (it != m_warm.end()) { // mesmo papel: reusa (o chamador reposiciona c/ frameAt)
            it->t = t;
            return it->dec;
        }
        auto r = m_retired.find(path);
        if (r != m_retired.end()) { // reusa o aposentado: sem re-open
            m_warm.insert(key, WarmEntry{r.value(), t});
            m_retired.erase(r);
            return m_warm.value(key).dec;
        }
    }
    // open() é lento (~500-800ms): FORA do lock, como no acquire().
    auto dec = std::make_shared<FFmpegDecoder>();
    if (!dec->open(path)) return nullptr;
    {
        QMutexLocker l(&m_mutex);
        // Teto idêntico ao do aposentado: prefetch abandonado (usuário deu
        // scrub antes do corte) não pode acumular decoders abertos.
        if (!m_warm.contains(key) && m_warm.size() >= 8) m_warm.clear();
        m_warm.insert(key, WarmEntry{dec, t});
    }
    return dec;
}

std::shared_ptr<FFmpegDecoder> SourcePool::takeWarm(const QString& path, int role) {
    QMutexLocker l(&m_mutex);
    auto it = m_warm.find(warmKey(path, role));
    if (it == m_warm.end()) return nullptr;
    std::shared_ptr<FFmpegDecoder> dec = it->dec;
    m_warm.erase(it);
    return dec;
}

bool SourcePool::hasWarm(const QString& path, double t, int role) const {
    QMutexLocker l(&m_mutex);
    auto it = m_warm.find(warmKey(path, role));
    // Tol de0,5s: warm do MESMO alvo (re-push a cada tick da janela) é skipado;
    // alvo novo (próximo corte do arquivo único) tem |Δt| grande → re-warm.
    return it != m_warm.end() && std::fabs(it->t - t) <= 0.5;
}

void SourcePool::retireWarm(const std::shared_ptr<FFmpegDecoder>& dec) {
    if (!dec) return;
    QMutexLocker l(&m_mutex);
    // Teto: cada entrada segura um decoder ABERTO. Retenção é só otimização
    // (evita re-open no próximo prefetch do mesmo caminho) — acima do teto,
    // descarta tudo e reabre sob demanda. Um por caminho, então o crescimento
    // é por nº de arquivos distintos já cortados.
    if (!m_retired.contains(dec->source()) && m_retired.size() >= 8)
        m_retired.clear();
    m_retired.insert(dec->source(), dec);
}

int SourcePool::count() const {
    QMutexLocker l(&m_mutex);
    return m_entries.size();
}

bool SourcePool::contains(const QString& path) const {
    QMutexLocker l(&m_mutex);
    return m_entries.contains(path);
}

void SourcePool::evictIdleLocked(int keep) {
    while ((int)m_entries.size() > keep) {
        QString victim;
        qint64 oldest = m_clock.elapsed() + 1; // sentinela
        for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
            const std::shared_ptr<Entry>& e = it.value();
            // Ocioso = sem ninguém de fora segurando o shared_ptr
            // (use_count==1: só o próprio mapa).
            if (e->dec.use_count() > 1) continue;
            if (e->lastUseMs < oldest) {
                oldest = e->lastUseMs;
                victim = it.key();
            }
        }
        if (victim.isEmpty()) return; // tudo em uso: não há o que despejar
        m_entries.remove(victim); // shared_ptr do entry destrói o decoder
    }
}
