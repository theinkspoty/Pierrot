// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/monitor/PreviewProfiler.h"

#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QMutexLocker>

#include <algorithm>
#include <cmath>

namespace {
// Relógio compartilhado: um QElapsedTimer estático é monotônico, sem custo de
// syscall (clock_gettime vDSO) e vale para todos os call sites.
QElapsedTimer& monoClock() {
    static QElapsedTimer t;
    if (!t.isValid()) t.start();
    return t;
}
} // namespace

PreviewProfiler& PreviewProfiler::instance() {
    static PreviewProfiler p;
    return p;
}

bool PreviewProfiler::active() {
    static const bool on = qEnvironmentVariableIsSet("PIERROT_PERF_DEBUG")
                        || qEnvironmentVariableIsSet("PIERROT_PERF_JSON");
    return on;
}

qint64 PreviewProfiler::nowNs() {
    return monoClock().nsecsElapsed();
}

void PreviewProfiler::beginSession(const QString& label, bool proxyWanted, double projectFps) {
    QMutexLocker l(&m_mutex);
    m_frames.clear();
    m_label = label;
    m_proxyWanted = proxyWanted;
    m_projectFps = projectFps;
    m_proxyFrames = 0;
    m_cuts = 0;
    m_compHits = 0;
    m_compMiss = 0;
    m_spanStart = -1.0;
    m_spanEnd = 0.0;
    m_stallMs = 0.0;
    m_stallMaxMs = 0.0;
    m_stallTotalMs = 0.0;
    m_stallEvents = 0;
    // Sistema magnético: contadores por bobina zeram por sessão; m_coilCount
    // (configuração) fica — não é estado de sessão.
    m_coilDispatches.clear();
    m_coilDeliveries.clear();
    m_coilLatNs.clear();
}

void PreviewProfiler::add(const Frame& f) {
    QMutexLocker l(&m_mutex);
    m_frames.append(f);
    if (f.proxy) ++m_proxyFrames;
    if (f.cut) ++m_cuts;
    m_stallMs = f.stallNs / 1e6;
    if (m_stallMs > m_stallMaxMs) m_stallMaxMs = m_stallMs;
    m_stallTotalMs += m_stallMs;
    if (m_stallMs > 5.0) ++m_stallEvents;

    const double end = f.playhead + 1.0 / std::max(1.0, f.fps);
    if (m_spanStart < 0.0 || f.playhead < m_spanStart) m_spanStart = f.playhead;
    if (end > m_spanEnd) m_spanEnd = end;
    // Só conta o que passou pelo caminho de composição: antes, todo quadro sem
    // composição (preview de camada única) era contado como "miss", o que
    // transformava um número honesto num alerta falso permanente.
    if (f.compositeEvaluated) {
        if (f.compositeHit) ++m_compHits; else ++m_compMiss;
    }
}

void PreviewProfiler::endSession() {
    // A sessão não é "fechada" por software: o fim é definido pelo chamador.
    // Mantido como ponto de extensão explícito para quando houver flush
    // intermediário (ex.: relatório a cada 30 s durante um teste longo).
}

// ── Sistema magnético: contadores por bobina ──────────────────────────────
// Chamados da thread da UI (handleFrameReady / kickFrameWorker), mesmo
// contrato do resto do profiler: push_back sob mutex, custo irrelevante.

void PreviewProfiler::setCoilCount(int n) {
    QMutexLocker l(&m_mutex);
    m_coilCount = std::max(0, n);
}

void PreviewProfiler::addCoilDispatch(int coil) {
    if (coil < 0) return;
    QMutexLocker l(&m_mutex);
    if (m_coilDispatches.size() <= coil) m_coilDispatches.resize(coil + 1);
    ++m_coilDispatches[coil];
}

void PreviewProfiler::addCoilDelivery(int coil, double latencyNs) {
    if (coil < 0) return;
    QMutexLocker l(&m_mutex);
    if (m_coilDeliveries.size() <= coil) m_coilDeliveries.resize(coil + 1);
    ++m_coilDeliveries[coil];
    if (latencyNs >= 0.0) {
        if (m_coilLatNs.size() <= coil) m_coilLatNs.resize(coil + 1);
        m_coilLatNs[coil].append(latencyNs);
    }
}

// Extrai um campo de duração (ns) do registro. Chamado só na hora de gerar o
// relatório — o if-chain custa irrelevante e evita offsetof/reinterpret_cast.
static bool frameField(const PreviewProfiler::Frame& f, const QString& field, double& out) {
    const QStringView v(field);
    if      (v == u"tickNs")        out = f.tickNs;
    else if (v == u"clockNs")       out = f.clockNs;
    else if (v == u"seekNs")        out = f.seekNs;
    else if (v == u"prefetchNs")    out = f.prefetchNs;
    else if (v == u"mixNs")         out = f.mixNs;
    else if (v == u"workerNs")      out = f.workerNs;
    else if (v == u"prefetchLatNs") out = f.prefetchLatNs;
    else if (v == u"paintNs")       out = f.paintNs;
    else if (v == u"compositeNs")   out = f.compositeNs;
    else if (v == u"resolveNs")     out = f.resolveNs;
    else return false;
    return true;
}

PreviewProfiler::Stats PreviewProfiler::stats(const QString& field) const {
    QMutexLocker l(&m_mutex);
    QVector<double> v;
    v.reserve(m_frames.size());
    for (const Frame& f : m_frames) {
        double d = 0.0;
        if (frameField(f, field, d)) v.append(d);
    }
    if (v.isEmpty()) return {};

    std::sort(v.begin(), v.end());
    Stats s;
    s.n = v.size();
    for (double d : v) s.mean += d;
    s.mean /= v.size();
    const auto q = [&](double p) {
        return v[std::min<qsizetype>(v.size() - 1, qsizetype(p * v.size()))];
    };
    s.p50 = q(0.50);
    s.p95 = q(0.95);
    s.p99 = q(0.99);
    s.max = v.last();
    // ns -> ms na saída: o relatório é lido em milissegundos.
    s.mean /= 1e6; s.p50 /= 1e6; s.p95 /= 1e6; s.p99 /= 1e6; s.max /= 1e6;
    return s;
}

int PreviewProfiler::frameCount() const {
    QMutexLocker l(&m_mutex);
    return m_frames.size();
}

qint64 PreviewProfiler::droppedTotal() const {
    QMutexLocker l(&m_mutex);
    qint64 last = 0;
    for (const Frame& f : m_frames) last = f.dropped;
    return last;
}

bool PreviewProfiler::wroteProxy() const {
    QMutexLocker l(&m_mutex);
    return m_proxyFrames > 0;
}

int PreviewProfiler::proxyFrames() const {
    QMutexLocker l(&m_mutex);
    return int(m_proxyFrames);
}

int PreviewProfiler::cuts() const {
    QMutexLocker l(&m_mutex);
    return int(m_cuts);
}

double PreviewProfiler::playbackSpan() const {
    QMutexLocker l(&m_mutex);
    return m_spanStart < 0.0 ? 0.0 : m_spanEnd - m_spanStart;
}

QString PreviewProfiler::label() const {
    QMutexLocker l(&m_mutex);
    return m_label;
}

double PreviewProfiler::projectFps() const {
    QMutexLocker l(&m_mutex);
    return m_projectFps;
}

QString PreviewProfiler::toJson() const {
    QMutexLocker l(&m_mutex);

    const auto fieldStats = [&](const char* name) {
        QVector<double> v;
        v.reserve(m_frames.size());
        for (const Frame& f : m_frames) {
            double d = 0.0;
            if (frameField(f, QString::fromLatin1(name), d)) v.append(d);
        }
        QJsonObject o;
        if (v.isEmpty()) { o.insert(QStringLiteral("n"), 0); return o; }
        std::sort(v.begin(), v.end());
        const auto q = [&](double p) {
            return v[std::min<qsizetype>(v.size() - 1, qsizetype(p * v.size()))] / 1e6;
        };
        double mean = 0.0;
        for (double d : v) mean += d;
        o.insert(QStringLiteral("n"), v.size());
        o.insert(QStringLiteral("meanMs"), mean / v.size() / 1e6);
        o.insert(QStringLiteral("p50Ms"), q(0.50));
        o.insert(QStringLiteral("p95Ms"), q(0.95));
        o.insert(QStringLiteral("p99Ms"), q(0.99));
        o.insert(QStringLiteral("maxMs"), v.last() / 1e6);
        return o;
    };

    int prefetchHits = 0, lowerReq = 0;
    int droppedLast = 0;
    long long skippedSum = 0;
    for (const Frame& f : m_frames) {
        if (f.prefetchHit) ++prefetchHits;
        lowerReq += f.lowerReq;
        droppedLast = f.dropped;
        skippedSum += f.skipped;
    }

    QJsonObject root;
    root.insert(QStringLiteral("label"), m_label);
    root.insert(QStringLiteral("proxyWanted"), m_proxyWanted);
    root.insert(QStringLiteral("projectFps"), m_projectFps);
    root.insert(QStringLiteral("frames"), m_frames.size());
    root.insert(QStringLiteral("playbackSpanSec"), m_spanEnd - std::max(0.0, m_spanStart));
    root.insert(QStringLiteral("stallMaxMs"), m_stallMaxMs);
    root.insert(QStringLiteral("stallTotalMs"), m_stallTotalMs);
    root.insert(QStringLiteral("stallEvents"), qint64(m_stallEvents));
    root.insert(QStringLiteral("proxyFrames"), qint64(m_proxyFrames));
    root.insert(QStringLiteral("sourceUsed"),
                m_proxyFrames > 0 ? QStringLiteral("proxy")
                                  : (m_frames.isEmpty() ? QStringLiteral("n/d")
                                                        : QStringLiteral("original")));
    root.insert(QStringLiteral("cuts"), qint64(m_cuts));
    // Contadores ACUMULADOS carimbados por frame (FrameCache e drops): o valor
    // da sessão é o MÁXIMO das amostras — são monotônicos. O back() anterior
    // lia só o registro do último tick; se nenhum worker chegou naquele tick,
    // o registro saía zerado e a métrica lia 0/0 em sessões longas (P2 do
    // relatório de estresse).
    qint64 fcHits = 0, fcMiss = 0, droppedTotal = 0;
    for (const Frame& f : m_frames) {
        if (qint64(f.cacheHits) > fcHits) fcHits = qint64(f.cacheHits);
        if (qint64(f.cacheMisses) > fcMiss) fcMiss = qint64(f.cacheMisses);
        if (f.droppedTotal > droppedTotal) droppedTotal = f.droppedTotal;
    }
    root.insert(QStringLiteral("droppedTotal"), droppedTotal);
    root.insert(QStringLiteral("cacheHits"), fcHits);
    root.insert(QStringLiteral("cacheMisses"), fcMiss);
    root.insert(QStringLiteral("skippedTotal"), skippedSum);
    // Quadros que o playhead pediu e o pipeline não entregou a tempo.
    root.insert(QStringLiteral("tickRateHz"),
                m_spanEnd > m_spanStart
                    ? double(m_frames.size()) / (m_spanEnd - m_spanStart) : 0.0);
    root.insert(QStringLiteral("prefetchHits"), prefetchHits);
    root.insert(QStringLiteral("compositeCacheHits"), qint64(m_compHits));
    root.insert(QStringLiteral("compositeCacheMisses"), qint64(m_compMiss));
    root.insert(QStringLiteral("lowerLayerReqs"), lowerReq);
    // ── Sistema magnético: entregas e latência POR BOBINA ──
    // Sem isto o A/B 1..N só tem `lay` (1 valor por tique — duas bobinas
    // entregando juntas se sobrescrevem) e a comparação subestima. Aqui
    // cada bobina aparece com dispatches, entregas e a distribuição da
    // latência própria; `dispatches - deliveries` = pedidos que a bobina
    // recebeu e ainda não devolveu (fim de sessão) ou que falharam.
    {
        const auto vecStats = [](const QVector<double>& v) {
            QJsonObject o;
            if (v.isEmpty()) { o.insert(QStringLiteral("n"), 0); return o; }
            QVector<double> s = v;
            std::sort(s.begin(), s.end());
            const auto q = [&](double p) {
                return s[std::min<qsizetype>(s.size() - 1, qsizetype(p * s.size()))] / 1e6;
            };
            double mean = 0.0;
            for (double d : s) mean += d;
            o.insert(QStringLiteral("n"), s.size());
            o.insert(QStringLiteral("meanMs"), mean / s.size() / 1e6);
            o.insert(QStringLiteral("p50Ms"), q(0.50));
            o.insert(QStringLiteral("p95Ms"), q(0.95));
            o.insert(QStringLiteral("maxMs"), s.last() / 1e6);
            return o;
        };
        QJsonObject coils;
        coils.insert(QStringLiteral("configured"), m_coilCount);
        QJsonArray dispatch, delivery, latency;
        const int n = std::max({m_coilCount, int(m_coilDispatches.size()),
                                int(m_coilDeliveries.size())});
        for (int i = 0; i < n; ++i) {
            dispatch.append(i < m_coilDispatches.size()
                                ? double(m_coilDispatches[i]) : 0.0);
            delivery.append(i < m_coilDeliveries.size()
                                ? double(m_coilDeliveries[i]) : 0.0);
            latency.append(vecStats(i < m_coilLatNs.size()
                                        ? m_coilLatNs[i] : QVector<double>{}));
        }
        coils.insert(QStringLiteral("dispatches"), dispatch);
        coils.insert(QStringLiteral("deliveries"), delivery);
        coils.insert(QStringLiteral("latencyMs"), latency);
        root.insert(QStringLiteral("coils"), coils);
    }
    {
        QJsonObject ticks;
        ticks.insert(QStringLiteral("tickNs"), fieldStats("tickNs"));
        ticks.insert(QStringLiteral("clockNs"), fieldStats("clockNs"));
        ticks.insert(QStringLiteral("seekNs"), fieldStats("seekNs"));
        ticks.insert(QStringLiteral("prefetchNs"), fieldStats("prefetchNs"));
        ticks.insert(QStringLiteral("mixNs"), fieldStats("mixNs"));
        root.insert(QStringLiteral("stages"), ticks);
    }
    {
        QJsonObject async_;
        async_.insert(QStringLiteral("workerNs"), fieldStats("workerNs"));
        async_.insert(QStringLiteral("prefetchLatNs"), fieldStats("prefetchLatNs"));
        root.insert(QStringLiteral("asyncStages"), async_);
    }
    {
        QJsonObject paint;
        paint.insert(QStringLiteral("paintNs"), fieldStats("paintNs"));
        paint.insert(QStringLiteral("compositeNs"), fieldStats("compositeNs"));
        paint.insert(QStringLiteral("resolveNs"), fieldStats("resolveNs"));
        root.insert(QStringLiteral("paintStages"), paint);
    }

    // Série completa: só com PIERROT_PERF_VERBOSE=1 (o JSON de resumo já basta
    // para o A/B; a série é para quando o número não explica o sintoma).
    if (qEnvironmentVariableIsSet("PIERROT_PERF_VERBOSE")) {
        QJsonArray arr;
        const auto dbl = [](double v) { return std::isfinite(v) ? v / 1e6 : 0.0; };
        for (const Frame& f : m_frames) {
            QJsonObject o;
            o.insert(QStringLiteral("seq"), f.seq);
            o.insert(QStringLiteral("fr"), qint64(f.frameIdx));
            o.insert(QStringLiteral("dseek"), f.decSeekNs / 1e6);
            o.insert(QStringLiteral("ddrop"), qint64(f.decDiscard));
            o.insert(QStringLiteral("dwork"), f.decWorkNs / 1e6);
            o.insert(QStringLiteral("ph"), f.playhead);
            o.insert(QStringLiteral("tick"), dbl(f.tickNs));
            o.insert(QStringLiteral("seek"), dbl(f.seekNs));
            o.insert(QStringLiteral("sui"), dbl(f.seekUiNs));
            o.insert(QStringLiteral("sfrm"), dbl(f.seekFrameNs));
            o.insert(QStringLiteral("slwr"), dbl(f.seekLowerNs));
            o.insert(QStringLiteral("sfa"), dbl(f.sfANs));
            o.insert(QStringLiteral("sfb"), dbl(f.sfBNs));
            o.insert(QStringLiteral("sfc"), dbl(f.sfCNs));
            o.insert(QStringLiteral("sfck"), dbl(f.sfCkNs));
            o.insert(QStringLiteral("sfcr"), dbl(f.sfCrNs));
            o.insert(QStringLiteral("sfrq"), dbl(f.sfRqNs));
            o.insert(QStringLiteral("pf"), dbl(f.prefetchNs));
            o.insert(QStringLiteral("mix"), dbl(f.mixNs));
            o.insert(QStringLiteral("wrk"), dbl(f.workerNs));
            o.insert(QStringLiteral("lay"), dbl(f.layerNs));
            o.insert(QStringLiteral("pflat"), dbl(f.prefetchLatNs));
            o.insert(QStringLiteral("paint"), dbl(f.paintNs));
            o.insert(QStringLiteral("comp"), dbl(f.compositeNs));
            o.insert(QStringLiteral("res"), dbl(f.resolveNs));
            o.insert(QStringLiteral("drop"), f.dropped);
            o.insert(QStringLiteral("skip"), f.skipped);
            o.insert(QStringLiteral("q"), f.queue);
            o.insert(QStringLiteral("layers"), f.layers);
            o.insert(QStringLiteral("lower"), f.lowerReq);
            o.insert(QStringLiteral("cmask"), int(f.coilMask));
            o.insert(QStringLiteral("px"), f.proxy);
            o.insert(QStringLiteral("pfhit"), f.prefetchHit);
            o.insert(QStringLiteral("chit"), f.compositeHit);
            o.insert(QStringLiteral("stall"), f.stallNs / 1e6);
            o.insert(QStringLiteral("wall"), double(f.wallMs));
            o.insert(QStringLiteral("cut"), f.cut);
            arr.append(o);
        }
        root.insert(QStringLiteral("series"), arr);
    }

    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

bool PreviewProfiler::dumpJson(const QString& path) const {
    const QString json = toJson();
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return false;
    return f.write(json.toUtf8()) >= 0;
}