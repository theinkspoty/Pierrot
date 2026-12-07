// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ProxyManager.h"

#include "HwEncode.h"
#include "ProxyArgs.h"
#include "laartman/Decoder.h"

#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QCryptographicHash>
#include <QMutexLocker>
#include <QSettings>
#include <QtDebug>

#ifdef Q_OS_UNIX
#include <sys/resource.h>
#endif

namespace {

QString ffmpegExe() {
    return QStringLiteral("ffmpeg");
}

// Prioridade ABSOLUTA do processo filho (padrão nice 15): a fila de proxy
// roda em background e não pode disputar CPU em igualdade com a UI/testes —
// é o que editores profissionais fazem (render abaixo da prioridade da app).
// setpriority (não `nice -n`): o comando nice é RELATIVO ao nice do pai e o
// shell/app podem nascer com nice negativo (ex.: -4 → nice -n 15 virava 11).
// proxyNice=0 desliga; env PIERROT_PROXY_NICE sobrescreve na largada.
int proxyNiceLevel() {
    bool ok = false;
    const int envN = qEnvironmentVariableIntValue("PIERROT_PROXY_NICE", &ok);
    if (ok && envN >= 0) return envN;
    return QSettings().value(QStringLiteral("proxyNice"), 15).toInt();
}

// HW encode no proxy: default LIGADO (proxyHwEncode). Env
// PIERROT_PROXY_HW=0/1 força; só NVENC é aceito (ver HwEncode.h).
bool proxyHwEncodeEnabled() {
    const QByteArray env = qgetenv("PIERROT_PROXY_HW");
    if (!env.isEmpty())
        return env != "0" && env != "false" && env != "off";
    return QSettings().value(QStringLiteral("proxyHwEncode"), true).toBool();
}
}

// ── ProxyWorker ─────────────────────────────────────────────────────────

void ProxyWorker::process(const QString& srcPath, const QString& proxyPath) {
    // Transcoda para H.264 baixo bitrate, escala 1920 na maior dimensão
    // (mantém AR), vídeo-apenas (-an). Pipeline GPU completo quando há
    // NVENC+scale_cuda (decode+resize+encode na placa); senão libx264.
    // Gera arquivo temporário e move por cima só quando terminado, para
    // nunca deixar um proxy parcial.
    // O temporário PRECISA manter a extensão do container: com "...mp4.tmp" o
    // ffmpeg não consegue inferir o formato de saída e aborta com exit 234
    // ("Unable to choose an output format"), o que fazia TODA geração de proxy
    // falhar silenciosamente, em qualquer resolução.
    const QString tmp = proxyPath + QStringLiteral(".tmp.mp4");
    QFile::remove(tmp);

    const bool hwOn = proxyHwEncodeEnabled();
    const QString hwCodec = hwOn ? detectProxyHwEncoder() : QString();
    const bool gpuPipeline = hwOn && detectProxyGpuPipeline();
    QStringList ffArgs = buildProxyVideoArgs(srcPath, tmp, hwCodec, gpuPipeline);

    QProcess proc;
    const int niceLevel = proxyNiceLevel();

    auto startAndWait = [&](const QStringList& args) -> int {
        // Retorna exit code, ou -1 se não iniciou, -2 se timeout.
        proc.start(ffmpegExe(), args);
        if (!proc.waitForStarted(5000)) return -1;
#ifdef Q_OS_UNIX
        if (niceLevel > 0) {
            // Prioridade absoluta após o start (setpriority não é relativa).
            setpriority(PRIO_PROCESS, static_cast<id_t>(proc.processId()),
                        niceLevel);
        }
#else
        Q_UNUSED(niceLevel);
#endif
        if (!proc.waitForFinished(1200000)) { // 20 min de teto
            proc.kill();
            proc.waitForFinished(2000);
            return -2;
        }
        return proc.exitCode();
    };

    // Sempre loga o caminho escolhido (GPU/software) — sem isso dá pra
    // confundir "NVENC não detectado" com "fila travada" só olhando o silêncio.
    const QByteArray encLabel =
        hwCodec.isEmpty() ? QByteArrayLiteral("libx264") : hwCodec.toUtf8();
    qInfo("[proxy] encode=%s pipeline=%s nice=%d",
          encLabel.constData(), gpuPipeline ? "gpu" : "cpu-scale", niceLevel);

    int code = startAndWait(ffArgs);
    // Fallback: o pipeline GPU falhou (fonte sem nvdec, codec raro, driver).
    // Re-tenta 1× em software puro antes de desistir do arquivo.
    if (gpuPipeline && code != 0) {
        qWarning("[proxy] pipeline GPU falhou (exit %d) em %s — fallback software",
                 code, qPrintable(srcPath));
        QFile::remove(tmp);
        ffArgs = buildProxyVideoArgs(srcPath, tmp, QString(), false);
        code = startAndWait(ffArgs);
    }

    if (code == -1) {
        qWarning("[proxy] nao consegui iniciar ffmpeg para %s: %s",
                 qPrintable(srcPath), qPrintable(proc.errorString()));
        emit proxyFailed(srcPath);
        return;
    }
    if (code == -2) {
        qWarning("[proxy] tempo esgotado (20 min) em %s", qPrintable(srcPath));
        emit proxyFailed(srcPath);
        return;
    }
    if (code != 0 || !QFileInfo::exists(tmp)) {
        // A falha era silenciosa: o preview só continuava usando o original e
        // nada indicava por quê. A cauda do stderr do ffmpeg é o que separa
        // "codec ausente", "disco cheio" e "fonte corrompida".
        const QByteArray errTail = proc.readAllStandardError().right(600);
        qWarning("[proxy] ffmpeg falhou (exit %d) em %s\n%s",
                 code, qPrintable(srcPath), errTail.constData());
        QFile::remove(tmp);
        emit proxyFailed(srcPath);
        return;
    }
    if (!QFile::rename(tmp, proxyPath)) {
        qWarning("[proxy] rename falhou (%s -> %s)",
                 qPrintable(tmp), qPrintable(proxyPath));
        QFile::remove(tmp);
        emit proxyFailed(srcPath);
        return;
    }
    qInfo("[proxy] pronto: %s (%lld KB)",
          qPrintable(srcPath), static_cast<long long>(QFileInfo(proxyPath).size() / 1024));
    emit proxyReady(srcPath, proxyPath);
}

// ── ProxyManager ────────────────────────────────────────────────────────

ProxyManager& ProxyManager::instance() {
    static ProxyManager mgr;
    return mgr;
}

ProxyManager::~ProxyManager() {
    if (m_thread) {
        m_thread->quit();
        m_thread->wait(3000);
    }
}

ProxyManager::ProxyManager() {
    m_enabled = QSettings().value("proxiesEnabled", true).toBool();
    // Limiar sobrescrevível: o padrão ignora fontes < 2560px, o que numa
    // biblioteca só 1080p significa proxy nunca gerado — e o proxy é gerado a
    // 1920px, então para uma fonte 1080p ele ainda é uma reencode bem mais
    // barata de decodificar. PIERROT_PROXY_MIN_WIDTH=<px> sobrescreve na
    // largada (0 = não filtrar por largura); o valor escolhido em
    // Configurações fica em "proxyMinWidth".
    bool ok = false;
    const int envW = qEnvironmentVariableIntValue("PIERROT_PROXY_MIN_WIDTH", &ok);
    if (ok && envW >= 0) {
        m_thresholdWidth = envW;
    } else {
        m_thresholdWidth = QSettings().value(QStringLiteral("proxyMinWidth"),
                                             kThresholdWidth).toInt();
    }
    QDir().mkpath(proxyDir());
    m_stateFile = proxyDir() + QStringLiteral("/metadata.json");
    loadState();

    m_thread = new QThread(this);
    m_worker = new ProxyWorker;
    m_worker->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(this, &ProxyManager::startJob, m_worker, &ProxyWorker::process,
            Qt::QueuedConnection);
    connect(m_worker, &ProxyWorker::proxyReady,
            this, &ProxyManager::onProxyReady, Qt::QueuedConnection);
    connect(m_worker, &ProxyWorker::proxyFailed,
            this, &ProxyManager::onProxyFailed, Qt::QueuedConnection);
    m_thread->start();
}

QString ProxyManager::proxyDir() const {
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
           + QStringLiteral("/proxies");
}

QString ProxyManager::proxyPathFor(const QString& srcPath) const {
    // Hash do caminho → nome de arquivo seguro e estável no disco.
    const QByteArray h = QCryptographicHash::hash(srcPath.toUtf8(), QCryptographicHash::Md5).toHex();
    return proxyDir() + QStringLiteral("/") + QString::fromLatin1(h) + QStringLiteral(".mp4");
}

QString ProxyManager::resolveVideo(const QString& srcPath) const {
    QMutexLocker l(&m_mutex);
    if (!m_enabled || !m_projectUsesProxies || srcPath.isEmpty()) return srcPath;
    if (m_small.contains(srcPath)) return srcPath;
    // Memoizado: sem isto cada chamada fazia MD5 do caminho completo +
    // QStandardPaths::writableLocation() + QFile::exists() (um stat), tudo sob
    // o mutex — e isso é chamado várias vezes por quadro só para descobrir que
    // a resposta não mudou. Custo medido: 0,13 ms por quadro (era ~1/3 do tick
    // inteiro com proxy ligado).
    const auto it = m_resolved.constFind(srcPath);
    if (it != m_resolved.constEnd()) return it.value();
    const QString proxy = proxyPathFor(srcPath);
    const QString out = (m_map.value(srcPath) == proxy && QFile::exists(proxy))
                            ? proxy : srcPath;
    m_resolved.insert(srcPath, out);
    return out;
}

void ProxyManager::probeAndQueue(const QString& srcPath) {
    if (srcPath.isEmpty()) return;
    // Probe completo só quando o chamador NÃO tem o resultado à mão (o caminho
    // da importação usa a variante com largura e evita este probe extra — que
    // rodava na UI thread e dobrcava o custo de arquivo grande).
    const MediaInfo info = Decoder::probe(srcPath);
    probeAndQueue(srcPath, info.hasVideo, info.width);
}

void ProxyManager::probeAndQueue(const QString& srcPath, bool hasVideo, int width) {
    QMutexLocker l(&m_mutex);
    if (!m_enabled) { return; }
    if (srcPath.isEmpty()) return;
    if (m_small.contains(srcPath)) { return; }
    if (m_failed.contains(srcPath)) { return; }
    const QString proxy = proxyPathFor(srcPath);
    if (m_map.value(srcPath) == proxy && QFile::exists(proxy)) { return; }
    if (m_map.contains(srcPath)) { return; }
    if (m_pending.contains(srcPath)) { return; }
    if (m_activeSrc == srcPath) { return; }

    if (!hasVideo) { m_small.insert(srcPath); return; }
    // Registrar ANTES da decisão de largura: toda fonte com vídeo é candidata
    // potencial, e é esta lista que permite reavaliar quando o limiar muda.
    // Largura 0 = desconhecida: não sobrescreve uma largura já sabida.
    auto known = m_videoSrcs.find(srcPath);
    if (known != m_videoSrcs.end()) {
        if (width > 0) known.value() = width;
    } else {
        m_videoSrcs.insert(srcPath, width);
    }
    if (width > 0 && width < m_thresholdWidth) {
        m_small.insert(srcPath);
        return;
    }

    // Candidata a proxy: sempre registrada, mesmo com a preferência do projeto
    // desligada (assim, ao reativar, dá para enfileirar sem re-probar do zero).
    // Preferência do projeto OFF: preview usa o original e nada é gerado agora.
    if (!m_projectUsesProxies) { return; }

    m_pending.insert(srcPath);
    const bool busy = !m_pending.isEmpty() || m_running;
    const int pending = m_pending.size();
    const bool running = m_running;
    l.unlock();
    emit busyChanged(busy);
    emit progressChanged(pending, running);
    pump();
}

// Preferência do projeto: quando liga de novo, re-enfileira a geração das
// candidatas conhecidas que ainda não têm proxy. NÃO mexe em proxies já
// gerados (cache reutilizável) nem nos descartados (m_failed: não re-tentar).
void ProxyManager::setProjectUsesProxies(bool on) {
    {
        QMutexLocker l(&m_mutex);
        m_projectUsesProxies = on;
    }
    if (!on) return;
    QVector<QPair<QString, int>> toQueue;
    {
        QMutexLocker l(&m_mutex);
        for (auto it = m_videoSrcs.cbegin(); it != m_videoSrcs.cend(); ++it) {
            const QString proxy = proxyPathFor(it.key());
            const bool has = m_map.value(it.key()) == proxy && QFile::exists(proxy);
            if (!has) toQueue.append({it.key(), it.value()});
        }
    }
    // Reusa a largura guardada no registro — sem re-probar cada fonte.
    for (const auto& e : toQueue)
        probeAndQueue(e.first, true, e.second);
}

bool ProxyManager::busy() const {
    QMutexLocker l(&m_mutex);
    return !m_pending.isEmpty() || m_running;
}

QString ProxyManager::activeSource() const {
    QMutexLocker l(&m_mutex);
    return m_activeSrc;
}

int ProxyManager::failedCount() const {
    QMutexLocker l(&m_mutex);
    return int(m_failed.size());
}

void ProxyManager::setThresholdWidth(int px) {
    px = qMax(0, px);
    QStringList toQueue;
    {
        QMutexLocker l(&m_mutex);
        if (px == m_thresholdWidth) return;
        m_thresholdWidth = px;
        QSettings().setValue(QStringLiteral("proxyMinWidth"), px);
        // Reavalia: o cache de "pequeno" é por decisão de limiar — limpa para
        // que fontes recém-candidatas (largura >= novo limiar caído) sejam
        // reconsideradas no re-enfileiramento abaixo.
        m_small.clear();
        for (auto it = m_videoSrcs.cbegin(); it != m_videoSrcs.cend(); ++it) {
            const QString& src = it.key();
            const int w = it.value();
            if (w > 0 && w < px) continue; // ainda pequena
            const QString proxy = proxyPathFor(src);
            const bool has = m_map.value(src) == proxy && QFile::exists(proxy);
            if (!has && !m_failed.contains(src) && !m_pending.contains(src)
                && m_activeSrc != src)
                toQueue.append(src);
        }
    }
    for (const QString& s : toQueue)
        probeAndQueue(s, true, 0); // largura desconhecida aqui: m_videoSrcs decide
}

int ProxyManager::thresholdWidth() const {
    QMutexLocker l(&m_mutex);
    return m_thresholdWidth;
}


void ProxyManager::pump() {
    if (m_running || m_pending.isEmpty()) return;
    QString src = *m_pending.begin();
    m_pending.remove(src);
    m_activeSrc = src;
    m_running = true;
    emit busyChanged(true);
    emit progressChanged(m_pending.size(), true);
    emit startJob(src, proxyPathFor(src));
}

void ProxyManager::onProxyReady(const QString& srcPath, const QString& proxyPath) {
    {
        QMutexLocker l(&m_mutex);
        m_map.insert(srcPath, proxyPath);
        m_resolved.insert(srcPath, proxyPath);
    }
    saveState(); // I/O outside mutex to avoid blocking resolveVideo()
    m_running = false;
    m_activeSrc.clear();
    emit proxyReady(srcPath);
    emit busyChanged(!m_pending.isEmpty() || m_running);
    emit progressChanged(m_pending.size(), m_running);
    pump();
}

void ProxyManager::onProxyFailed(const QString& srcPath) {
    {
        QMutexLocker l(&m_mutex);
        m_failed.insert(srcPath);
        // O proxy não veio: a fonte volta a ser o original.
        m_resolved.remove(srcPath);
    }
    saveState(); // I/O outside mutex to avoid blocking resolveVideo()
    m_running = false;
    m_activeSrc.clear();
    emit proxyFailed(srcPath);
    emit busyChanged(!m_pending.isEmpty() || m_running);
    emit progressChanged(m_pending.size(), m_running);
    pump();
}

void ProxyManager::clear() {
    m_pending.clear();
    m_activeSrc.clear();
    // Não apaga proxies existentes (são cache reutilizável); só zera a fila.
}

void ProxyManager::loadState() {
    QFile f(m_stateFile);
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    const QJsonObject obj = doc.object();
    const QJsonArray arr = obj.value(QStringLiteral("proxies")).toArray();
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        m_map.insert(o.value(QStringLiteral("src")).toString(),
                     o.value(QStringLiteral("proxy")).toString());
        m_resolved.clear(); // revalidado na primeira resolveVideo()
    }
    m_small.clear();
    // Valida: se o proxy sumiu do disco, remove do estado (será re-gerado).
    QMutableHashIterator<QString, QString> it(m_map);
    while (it.hasNext()) {
        it.next();
        if (!QFile::exists(it.value()))
            it.remove();
    }
}

void ProxyManager::saveState() const {
    QFile f(m_stateFile);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    QJsonArray arr;
    for (auto it = m_map.cbegin(); it != m_map.cend(); ++it) {
        QJsonObject o;
        o.insert(QStringLiteral("src"), it.key());
        o.insert(QStringLiteral("proxy"), it.value());
        arr.append(o);
    }
    QJsonObject root;
    root.insert(QStringLiteral("proxies"), arr);
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
}
