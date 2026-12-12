// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "MediaCache.h"
#include "colombina/CrashReporter.h"
#include "colombina/util.h"
#include "colombina/ffmpeg/ProxyManager.h"

#include <QThread>
#include <QMetaType>
#include <QMetaObject>
#include <QDebug>
#include <QFileInfo>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QCryptographicHash>
#include <QDataStream>
#include <cmath>
#include <algorithm>

namespace {
constexpr int kPeaksPerSecond = 1000;
constexpr int kThumbMaxWidth = 160;
constexpr int kMaxPeakCache = 64;
constexpr int kMaxThumbCache = 512;
constexpr int kMaxThumbPending = 192;
constexpr int kMaxPeakPending = 32;
// Cache DISCO de thumbs (~/.cache/pierrot/thumbs/): PNGs de ~160px (~5-20 KB).
// Poderiam ficar órfãos quando a fonte é alterada (o hash do nome muda), então
// a poda mantém no máximo kMaxDiskThumbs arquivos mais recentes.
constexpr int kMaxDiskThumbs = 4096;
// Cache DISCO de picos (~/.cache/pierrot/peaks/): binário min+máx por bucket
// (~2,4 MB por 5 min de áudio a 1000 bps). Sem ele, reabrir um projeto com
// LRU estourado re-decodificava o stream de áudio INTEIRO para a waveform.
constexpr int kMaxDiskPeaks = 512;
constexpr quint32 kPeaksMagic = 0x504B5332; // "PKS2" — v2: min/máx por
// amostra (frameBuckets); a v1 gravava o range do frame inteiro num bucket
// só e a onda saía como penteira. Bump invalida caches antigos no disco.
constexpr qint32 kPeaksMaxBuckets = 2'500'000;

QImage loadImageThumb(const QString& path, int maxWidth) {
    QImage img(path);
    if (img.isNull()) return img;
    if (maxWidth > 0 && img.width() > maxWidth) {
        img = img.scaledToWidth(maxWidth, Qt::SmoothTransformation);
    }
    return img;
}

double thumbKey(double seconds) {
    return std::round(seconds * 10.0) / 10.0;
}

// Bucket sentinela da capa embutida (attached pic): não é um instante da
// timeline, então fica fora da faixa [0, duração) dos buckets reais (todos
// ≥ 0) e não colide com nenhum. Reusa TODO o maquinário das thumbs — disco,
// pendentes, falhas, LRU, epoch — em vez de duplicar tudo de novo.
constexpr double kCoverBucket = -1.0;

QString thumbDiskDir() {
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
           + QStringLiteral("/thumbs");
}

// Caminho determinístico por (fonte + bucket). O mtime+size da FONTE entram no
// hash: se a mídia for re-gerada/alterada, o nome muda e o thumb antigo é
// naturalmente ignorado (mesmo disco → mesmo thumb, sem sidecar).
QString thumbDiskPath(const QString& filePath, double bucket, qint64 srcMtime,
                      qint64 srcSize) {
    const int b = (int)std::lround(bucket * 10.0);
    const QByteArray h = QCryptographicHash::hash(
        (filePath + QLatin1Char('|') + QString::number(srcMtime) + QLatin1Char('|')
         + QString::number(srcSize) + QLatin1Char('|') + QString::number(b)).toUtf8(),
        QCryptographicHash::Md5).toHex();
    return thumbDiskDir() + QLatin1Char('/') + QString::fromLatin1(h)
           + QLatin1String(".png");
}

// Poda simples por contagem: quando passa o teto, apaga os PNGs mais antigos
// (a pilha de thumbs nunca cresce sem limite entre projetos).
void pruneThumbDisk() {
    QDir dir(thumbDiskDir());
    if (!dir.exists()) return;
    const QFileInfoList list = dir.entryInfoList(QStringList() << QStringLiteral("*.png"),
                                                 QDir::Files, QDir::NoSort);
    if (list.size() <= kMaxDiskThumbs) return;
    QStringList paths;
    for (const QFileInfo& fi : list) paths.append(fi.absoluteFilePath());
    std::sort(paths.begin(), paths.end(),
              [](const QString& a, const QString& b) {
                  return QFileInfo(a).lastModified() > QFileInfo(b).lastModified();
              });
    while (paths.size() > kMaxDiskThumbs) {
        QFile::remove(paths.takeLast());
    }
}

// I/O de disco no worker (fora da UI thread). Modo PNG: pequeno e lossless —
// o conteúdo exibido nunca depende de um codec específico para carregar.
bool saveThumbToDisk(const QImage& img, const QString& path) {
    QDir().mkpath(thumbDiskDir());
    if (!img.save(path, "PNG")) return false;
    pruneThumbDisk();
    return true;
}

// ── Cache em disco dos picos de áudio ──────────────────────────────────
// Mesma ideia do thumb: nome por hash (fonte + mtime + size + stream), então
// mídia alterada ignora o arquivo antigo naturalmente; poda por contagem.
QString peaksDiskDir() {
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
           + QStringLiteral("/peaks");
}

QString peaksDiskPath(const QString& filePath, int streamIndex, qint64 srcMtime,
                      qint64 srcSize) {
    const QByteArray h = QCryptographicHash::hash(
        (filePath + QLatin1Char('|') + QString::number(srcMtime) + QLatin1Char('|')
         + QString::number(srcSize) + QLatin1Char('|')
         + QString::number(streamIndex)).toUtf8(),
        QCryptographicHash::Md5).toHex();
    return peaksDiskDir() + QLatin1Char('/') + QString::fromLatin1(h)
           + QLatin1String(".peaks");
}

void prunePeaksDisk() {
    QDir dir(peaksDiskDir());
    if (!dir.exists()) return;
    const QFileInfoList list = dir.entryInfoList(QStringList() << QStringLiteral("*.peaks"),
                                                 QDir::Files, QDir::NoSort);
    if (list.size() <= kMaxDiskPeaks) return;
    QStringList paths;
    for (const QFileInfo& fi : list) paths.append(fi.absoluteFilePath());
    std::sort(paths.begin(), paths.end(),
              [](const QString& a, const QString& b) {
                  return QFileInfo(a).lastModified() > QFileInfo(b).lastModified();
              });
    while (paths.size() > kMaxDiskPeaks) {
        QFile::remove(paths.takeLast());
    }
}

bool savePeaksToDisk(const FFmpegAudioPeaks& p, const QString& path) {
    if (p.min.isEmpty() || p.min.size() != p.max.size()) return false;
    QDir().mkpath(peaksDiskDir());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    QDataStream out(&f);
    out.setVersion(QDataStream::Qt_5_15);
    out << kPeaksMagic << qint32(p.bucketsPerSecond) << qint32(p.min.size());
    out.writeRawData(reinterpret_cast<const char*>(p.min.constData()),
                     p.min.size() * int(sizeof(float)));
    out.writeRawData(reinterpret_cast<const char*>(p.max.constData()),
                     p.max.size() * int(sizeof(float)));
    if (out.status() != QDataStream::Ok) {
        f.close();
        QFile::remove(path);
        return false;
    }
    prunePeaksDisk();
    return true;
}

bool loadPeaksFromDisk(const QString& path, FFmpegAudioPeaks& out) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    QDataStream in(&f);
    in.setVersion(QDataStream::Qt_5_15);
    quint32 magic = 0;
    qint32 bps = 0;
    qint32 n = 0;
    in >> magic >> bps >> n;
    if (in.status() != QDataStream::Ok || magic != kPeaksMagic
        || bps <= 0 || n <= 0 || n > kPeaksMaxBuckets) {
        QFile::remove(path); // corrompido/legado: descarta e regrava na hora
        return false;
    }
    out.min.resize(n);
    out.max.resize(n);
    const int bytes = n * int(sizeof(float));
    if (in.readRawData(reinterpret_cast<char*>(out.min.data()), bytes) != bytes
        || in.readRawData(reinterpret_cast<char*>(out.max.data()), bytes) != bytes) {
        QFile::remove(path);
        out = FFmpegAudioPeaks();
        return false;
    }
    out.bucketsPerSecond = bps;
    return true;
}
}

CacheWorker::CacheWorker(QObject* parent) : QObject(parent) {}

void CacheWorker::generatePeaks(const QString& filePath, int streamIndex,
                                int bucketsPerSecond) {
    // Reusa o cache em disco quando a fonte não mudou: o decode completo do
    // stream de áudio é o passo mais caro da waveform (um WAV de 200 MB é
    // lido INTEIRO); sem isto, reabrir um projeto com o LRU de RAM estourado
    // re-decodificava tudo de novo.
    QFileInfo src(filePath);
    const QString path = peaksDiskPath(filePath, streamIndex,
                                       src.lastModified().toMSecsSinceEpoch(),
                                       src.size());
    FFmpegAudioPeaks peaks;
    if (loadPeaksFromDisk(path, peaks)) {
        emit peaksReady(filePath, streamIndex, peaks);
        return;
    }
    peaks = FFmpegDecoder::audioPeaks(filePath, bucketsPerSecond, streamIndex);
    if (!peaks.min.isEmpty())
        savePeaksToDisk(peaks, path);
    emit peaksReady(filePath, streamIndex, peaks);
}

void CacheWorker::generateThumb(const QString& filePath, double seconds) {
    // Um único pedido: o mesmo pipeline do lote (disco → decode → salva).
    generateThumbs(filePath, QList<double>() << thumbKey(seconds));
}

// Vários instantes do mesmo arquivo: ordena para decodificar em sequência e
// reaproveitar o decoder aberto (sem re-abrir o arquivo a cada pedido).
// Reusa thumbs do disco (~/.cache/pierrot/thumbs/) quando o arquivo não mudou;
// o que não existe é decodificado e salvo — reabrir um projeto não precisa
// re-decodificar os mesmos instantes.
void CacheWorker::generateThumbs(const QString& filePath, const QList<double>& seconds) {
    if (seconds.isEmpty()) return;
    QFileInfo src(filePath);
    const qint64 srcMtime = src.lastModified().toMSecsSinceEpoch();
    const qint64 srcSize = src.size();

    // Capa embutida (bucket sentinela): o pedido não é um instante da
    // timeline — é o attached_pic do container (JPEG/PNG pronto, sem decode
    // de vídeo). Ramo AQUI, antes de abrir o decoder: num arquivo de áudio
    // não existe stream de vídeo para decodificar.
    if (seconds.contains(kCoverBucket)) {
        const QString path = thumbDiskPath(filePath, kCoverBucket, srcMtime, srcSize);
        QImage img;
        if (QFile::exists(path)) {
            img.load(path);
            if (img.isNull()) QFile::remove(path);
        }
        if (img.isNull()) {
            img = FFmpegDecoder::embeddedCover(filePath);
            if (!img.isNull()) {
                if (img.width() > kThumbMaxWidth)
                    img = img.scaledToWidth(kThumbMaxWidth, Qt::SmoothTransformation);
                saveThumbToDisk(img, path);
            }
        }
        // Nula (sem capa) também emite: o MediaCache marca falha e não
        // re-pede — a Central fica no ícone genérico sem gastar I/O.
        emit thumbReady(filePath, kCoverBucket, img);
        return;
    }

    const bool isImage = isImageFile(filePath);

    // Imagem estática: todas as thumbnails são a mesma imagem carregada via
    // QImage, e um único PNG no disco cobre todos os buckets.
    if (isImage) {
        const double bucket = 0.0;
        const QString path = thumbDiskPath(filePath, bucket, srcMtime, srcSize);
        QImage img;
        if (QFile::exists(path)) {
            img.load(path);
            if (img.isNull()) QFile::remove(path);
        }
        if (img.isNull()) {
            img = loadImageThumb(filePath, kThumbMaxWidth);
            if (!img.isNull() && saveThumbToDisk(img, path)) {
                for (double s : seconds)
                    emit thumbReady(filePath, thumbKey(s), img);
                return;
            }
        }
        if (!img.isNull()) {
            for (double s : seconds)
                emit thumbReady(filePath, thumbKey(s), img);
            return;
        }
        for (double s : seconds)
            emit thumbReady(filePath, thumbKey(s), QImage());
        return;
    }

    const QString vpath = ProxyManager::instance().resolveVideo(filePath);
    if (!m_decoder.isOpen() || m_decoder.source() != vpath) {
        m_decoder.open(vpath);
    }
    QList<double> sorted = seconds;
    std::sort(sorted.begin(), sorted.end());
    for (double s : sorted) {
        const double k = thumbKey(s);
        const QString path = thumbDiskPath(filePath, k, srcMtime, srcSize);
        QImage img;
        if (QFile::exists(path)) {
            img.load(path);
            if (img.isNull()) QFile::remove(path);
        }
        if (img.isNull() && m_decoder.isOpen()) {
            img = m_decoder.frameAt(s, kThumbMaxWidth);
            if (!img.isNull()) saveThumbToDisk(img, path);
        }
        emit thumbReady(filePath, k, img);
    }
    m_decoder.releaseBuffers();
}

MediaCache& MediaCache::instance() {
    static MediaCache cache;
    return cache;
}

MediaCache::MediaCache() {
    qRegisterMetaType<FFmpegAudioPeaks>("FFmpegAudioPeaks");
    qRegisterMetaType<QList<double>>("QList<double>");

    // Dois workers em threads separadas: gerar os picos de um áudio longo
    // não deve travar a geração de thumbnails (e vice-versa).
    m_peaksThread = new CrashReporter::TrackedThread("cache-picos", this);
    m_peaksWorker = new CacheWorker;
    m_peaksWorker->moveToThread(m_peaksThread);
    connect(m_peaksThread, &QThread::finished, m_peaksWorker, &QObject::deleteLater);
    connect(m_peaksWorker, &CacheWorker::peaksReady,
            this, &MediaCache::onPeaksReady, Qt::QueuedConnection);
    // Prioridade baixa: cache é conteúdo estático; nunca deve disputar com o
    // decode em tempo real do preview.
    m_peaksThread->setPriority(QThread::LowPriority);
    m_peaksThread->start();

    m_thumbsThread = new CrashReporter::TrackedThread("cache-thumbs", this);
    m_thumbsWorker = new CacheWorker;
    m_thumbsWorker->moveToThread(m_thumbsThread);
    connect(m_thumbsThread, &QThread::finished, m_thumbsWorker, &QObject::deleteLater);
    connect(m_thumbsWorker, &CacheWorker::thumbReady,
            this, &MediaCache::onThumbReady, Qt::QueuedConnection);
    m_thumbsThread->setPriority(QThread::LowPriority);
    m_thumbsThread->start();
}

MediaCache::~MediaCache() {
    if (m_peaksThread) {
        m_peaksThread->quit();
        m_peaksThread->wait(2000);
    }
    if (m_thumbsThread) {
        m_thumbsThread->quit();
        m_thumbsThread->wait(2000);
    }
}

const FFmpegAudioPeaks& MediaCache::peaks(const QString& filePath, int streamIndex) const {
    const auto it = m_peaks.constFind(qMakePair(filePath, streamIndex));
    if (it == m_peaks.constEnd()) return m_emptyPeaks;
    touchPeaks(qMakePair(filePath, streamIndex));
    return it.value();
}

QImage MediaCache::thumb(const QString& filePath, double seconds) const {
    const auto key = qMakePair(filePath, thumbKey(seconds));
    const auto it = m_thumbs.constFind(key);
    if (it == m_thumbs.constEnd()) return QImage();
    touchThumb(key);
    return it.value();
}

bool MediaCache::hasPeaks(const QString& filePath, int streamIndex) const {
    return m_peaks.contains(qMakePair(filePath, streamIndex));
}

void MediaCache::requestPeaks(const QString& filePath, int streamIndex) {
    if (!m_peaksWorker) return;
    const auto key = qMakePair(filePath, streamIndex);
    if (m_peaksPending.size() >= kMaxPeakPending) return;
    if (m_peaks.contains(key) || m_peaksPending.contains(key)) return;
    if (m_playbackActive) {
        // Reproduzindo: a varredura de picos lê o arquivo inteiro e disputa
        // E/S com o decode em tempo real (stutter no primeiro play após abrir
        // um projeto). Adia como os thumbs; liberado ao pausar.
        if (m_peaksDeferred.size() >= kMaxPeakPending) return;
        m_peaksDeferred.insert(key);
        return;
    }
    const bool wasBusy = busy();
    m_peaksPending.insert(key, m_epoch);
    QMetaObject::invokeMethod(m_peaksWorker, "generatePeaks", Qt::QueuedConnection,
                              Q_ARG(QString, filePath), Q_ARG(int, streamIndex),
                              Q_ARG(int, kPeaksPerSecond));
    if (!wasBusy) emit busyChanged(true);
}

void MediaCache::requestThumb(const QString& filePath, double seconds) {
    if (!m_thumbsWorker) return;
    if (m_thumbsPending.size() >= kMaxThumbPending) return;
    const double k = thumbKey(seconds);
    const auto key = qMakePair(filePath, k);
    if (m_thumbs.contains(key) || m_thumbsPending.contains(key)
        || m_thumbsFailed.contains(key)) return;
    const bool wasBusy = busy();
    if (m_playbackActive) {
        // Reproduzindo: o thumb é estático, pode esperar. Evita que a
        // decodificação em background dispute CPU com o preview e cause
        // stutter. Os pedidos são liberados ao pausar (setPlaybackActive).
        if (m_thumbsDeferred.size() >= kMaxThumbPending) return;
        m_thumbsDeferred.insert(key);
        return;
    }
    m_thumbsPending.insert(key, m_epoch);
    QMetaObject::invokeMethod(m_thumbsWorker, "generateThumb", Qt::QueuedConnection,
                              Q_ARG(QString, filePath), Q_ARG(double, k));
    if (!wasBusy) emit busyChanged(true);
}

QImage MediaCache::cover(const QString& filePath) const {
    return thumb(filePath, kCoverBucket);
}

void MediaCache::requestCover(const QString& filePath) {
    // Mesmo caminho das thumbs (pendente/falhou/adiado/epoch/disco) sob o
    // bucket sentinela — ver kCoverBucket.
    requestThumb(filePath, kCoverBucket);
}

void MediaCache::requestThumbs(const QString& filePath, const QList<double>& seconds) {
    if (!m_thumbsWorker) return;
    // Filtra apenas os instantes ainda não disponíveis/pendentes e envia um
    // único pedido: o worker decodifica todos de uma vez na mesma passada.
    QList<double> missing;
    for (double s : seconds) {
        if (missing.size() >= kMaxThumbPending) break;
        const double k = thumbKey(s);
        const auto key = qMakePair(filePath, k);
        if (m_thumbs.contains(key) || m_thumbsPending.contains(key)
            || m_thumbsFailed.contains(key)) continue;
        if (m_playbackActive) {
            if (m_thumbsDeferred.size() >= kMaxThumbPending) break;
            m_thumbsDeferred.insert(key);
            continue;
        }
        m_thumbsPending.insert(key, m_epoch);
        missing.append(k);
    }
    if (missing.isEmpty()) return;
    const bool wasBusy = busy();
    QMetaObject::invokeMethod(m_thumbsWorker, "generateThumbs", Qt::QueuedConnection,
                              Q_ARG(QString, filePath), Q_ARG(QList<double>, missing));
    if (!wasBusy) emit busyChanged(true);
}

void MediaCache::setPlaybackActive(bool active) {
    m_playbackActive = active;
    if (active) return;
    // Pausou: libera os pedidos adiados, agrupando por arquivo para aproveitar
    // uma única passada de decodificação por caminho.
    QHash<QString, QList<double>> wantByFile;
    for (auto it = m_thumbsDeferred.constBegin(); it != m_thumbsDeferred.constEnd(); ++it) {
        const auto key = *it;
        if (m_thumbs.contains(key) || m_thumbsFailed.contains(key)) continue;
        if (m_thumbsPending.contains(key)) continue;
        wantByFile[key.first].append(key.second);
    }
    m_thumbsDeferred.clear();
    const bool wasBusy = busy();
    for (auto it = wantByFile.constBegin(); it != wantByFile.constEnd(); ++it) {
        if (m_thumbsPending.size() >= kMaxThumbPending) break;
        QList<double> missing;
        for (double s : it.value()) {
            if (m_thumbsPending.size() >= kMaxThumbPending) break;
            const auto key = qMakePair(it.key(), thumbKey(s));
            if (m_thumbs.contains(key) || m_thumbsFailed.contains(key)
                || m_thumbsPending.contains(key)) continue;
            m_thumbsPending.insert(key, m_epoch);
            missing.append(thumbKey(s));
        }
        if (missing.isEmpty()) continue;
        QMetaObject::invokeMethod(m_thumbsWorker, "generateThumbs", Qt::QueuedConnection,
                                  Q_ARG(QString, it.key()), Q_ARG(QList<double>, missing));
    }
    // Picos adiados durante a reprodução: enfileira agora que a CPU/E/S estão
    // livres. Um invoke por arquivo/stream (a varredura é por passada única).
    for (auto it = m_peaksDeferred.constBegin(); it != m_peaksDeferred.constEnd(); ++it) {
        if (m_peaksPending.size() >= kMaxPeakPending) break;
        const auto key = *it;
        if (m_peaks.contains(key) || m_peaksPending.contains(key)) continue;
        m_peaksPending.insert(key, m_epoch);
        QMetaObject::invokeMethod(m_peaksWorker, "generatePeaks", Qt::QueuedConnection,
                                  Q_ARG(QString, key.first), Q_ARG(int, key.second),
                                  Q_ARG(int, kPeaksPerSecond));
    }
    m_peaksDeferred.clear();
    if (!wasBusy && busy()) emit busyChanged(true);
}

void MediaCache::clear() {
    const bool wasBusy = busy();
    ++m_epoch;
    m_peaks.clear();
    m_peaksOrder.clear();
    m_thumbs.clear();
    m_thumbsFailed.clear();
    m_thumbsOrder.clear();
    m_peaksPending.clear();
    m_thumbsPending.clear();
    m_thumbsDeferred.clear();
    m_peaksDeferred.clear();
    if (wasBusy) emit busyChanged(false);
}

void MediaCache::onPeaksReady(const QString& filePath, int streamIndex,
                              const FFmpegAudioPeaks& peaks) {
    const auto key = qMakePair(filePath, streamIndex);
    const auto it = m_peaksPending.constFind(key);
    if (it == m_peaksPending.constEnd()) return;            // já limpo/descartado
    if (it.value() != m_epoch) {                            // projeto antigo
        m_peaksPending.remove(key);
        return;
    }
    m_peaksPending.erase(it);
    m_peaks[key] = peaks;
    m_peaksOrder.removeOne(key);
    m_peaksOrder.append(key);
    evictPeaks();
    emit waveformReady(filePath, streamIndex);
    if (!busy()) emit busyChanged(false);
}

void MediaCache::onThumbReady(const QString& filePath, double seconds, const QImage& image) {
    const auto key = qMakePair(filePath, thumbKey(seconds));
    const auto it = m_thumbsPending.constFind(key);
    if (it == m_thumbsPending.constEnd()) return;           // já limpo/descartado
    if (it.value() != m_epoch) {                            // projeto antigo
        m_thumbsPending.remove(key);
        return;
    }
    m_thumbsPending.erase(it);
    if (image.isNull()) {
        m_thumbsFailed.insert(key);
        if (!busy()) emit busyChanged(false);
        return;
    }
    m_thumbs[key] = image;
    m_thumbsOrder.removeOne(key);
    m_thumbsOrder.append(key);
    evictThumbs();
    // Bucket sentinela = capa embutida: sinal próprio, senão a Central
    // (que só olha thumbnailReady p/ itens com vídeo) ignoraria o resultado.
    if (key.second == kCoverBucket)
        emit coverReady(filePath);
    else
        emit thumbnailReady(filePath, thumbKey(seconds));
    if (!busy()) emit busyChanged(false);
}

bool MediaCache::busy() const {
    return !m_peaksPending.isEmpty() || !m_thumbsPending.isEmpty();
}

void MediaCache::touchPeaks(const QPair<QString, int>& key) const {
    const int i = m_peaksOrder.indexOf(key);
    if (i >= 0 && i < m_peaksOrder.size() - 1)
        m_peaksOrder.move(i, m_peaksOrder.size() - 1);
}

void MediaCache::touchThumb(const QPair<QString, double>& key) const {
    const int i = m_thumbsOrder.indexOf(key);
    if (i >= 0 && i < m_thumbsOrder.size() - 1)
        m_thumbsOrder.move(i, m_thumbsOrder.size() - 1);
}

void MediaCache::evictPeaks() {
    while (m_peaks.size() > kMaxPeakCache && !m_peaksOrder.isEmpty()) {
        const QPair<QString, int> oldest = m_peaksOrder.takeFirst();
        m_peaks.remove(oldest);
    }
}

void MediaCache::evictThumbs() {
    while (m_thumbs.size() > kMaxThumbCache && !m_thumbsOrder.isEmpty()) {
        const auto oldest = m_thumbsOrder.takeFirst();
        m_thumbs.remove(oldest);
    }
}
