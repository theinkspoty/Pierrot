// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "colombina/render/BackgroundBaker.h"

#include "colombina/ffmpeg/FFmpegEncoder.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <algorithm>
#include <cmath>

namespace {

// Serializa o bake: um por vez (o FFmpegEncoder não é thread-safe e o
// trabalho é CPU-bound — paralelo só faria dois encodes brigarem pelo
// núcleo). Quem chega depois espera e re-verifica o arquivo pronto.
QMutex& bakeMutex() {
    static QMutex m;
    return m;
}

// O ".part.mp4" mantém a extensão (o container é inferido por ela) e ainda
// assim é reconhecível na poda.
constexpr const char* kPartSuffix = ".part.mp4";

bool isPartFile(const QString& name) {
    return name.endsWith(QLatin1String(kPartSuffix));
}

} // namespace

QString Backgrounds::bakedDir() {
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
           + QStringLiteral("/backgrounds");
}

QString Backgrounds::bakedPath(const QString& id, const Params& p, int w,
                               int h) {
    // Mesma fonte + mesmos parâmetros → mesmo nome. É isso que faz o segundo
    // arrasto ser instantâneo e o que recria, com o MESMO caminho, um
    // arquivo apagado pela poda (o clipe velho volta a funcionar sozinho).
    const QString key =
        QStringLiteral("%1|%2|%3|%4|%5|%6|%7")
            .arg(id)
            .arg(p.a.name(QColor::HexArgb))
            .arg(p.b.name(QColor::HexArgb))
            .arg(p.c.name(QColor::HexArgb))
            .arg(p.scale, 0, 'f', 6)
            .arg(w)
            .arg(h);
    const QByteArray hash = QCryptographicHash::hash(key.toUtf8(),
                                                      QCryptographicHash::Md5)
                                .toHex();
    return bakedDir() + QLatin1Char('/')
           + QString::fromLatin1(hash) + QStringLiteral(".mp4");
}

bool Backgrounds::bakedExists(const QString& id, const Params& p, int w,
                              int h) {
    const QFileInfo fi(bakedPath(id, p, w, h));
    return fi.exists() && fi.size() > 0;
}

bool Backgrounds::encoderAvailable() {
    static QMutex m;
    static bool done = false;
    static bool ok = false;
    QMutexLocker lock(&m);
    if (done) return ok;

    // Probe barato: codifica UM quadro de 16×16 num temporário. Se o build
    // do FFmpeg não trouxer libx264 (ou o encoder falhar ao abrir), o
    // dock avisa em vez de assar 150 quadros para morrer no primeiro.
    QTemporaryDir tmp;
    if (tmp.isValid()) {
        const QString out = tmp.filePath(QStringLiteral("probe.mp4"));
        FFmpegEncoder enc;
        FFmpegEncoder::Options opts;
        opts.codec = QStringLiteral("libx264");
        opts.preset = QStringLiteral("ultrafast");
        ok = enc.open(out, 16, 16, 30.0, opts);
        if (ok) {
            QImage img(16, 16, QImage::Format_RGBA8888);
            img.fill(QColor(0, 0, 0));
            ok = enc.addFrame(img) && enc.finish();
        }
        enc.close();
    }
    done = true;
    if (!ok)
        qWarning().noquote()
            << "[fundos] encoder libx264 indisponível — bake desativado";
    return ok;
}

void Backgrounds::pruneBaked() {
    QDir dir(bakedDir());
    if (!dir.exists()) return;
    const QFileInfoList list =
        dir.entryInfoList(QStringList() << QStringLiteral("*.mp4"),
                          QDir::Files, QDir::NoSort);
    QStringList paths;
    for (const QFileInfo& fi : list)
        if (!isPartFile(fi.fileName())) paths.append(fi.absoluteFilePath());
    if (paths.size() <= kMaxBakedFiles) return;
    std::sort(paths.begin(), paths.end(), [](const QString& a, const QString& b) {
        return QFileInfo(a).lastModified() > QFileInfo(b).lastModified();
    });
    while (paths.size() > kMaxBakedFiles) QFile::remove(paths.takeLast());
}

QSize Backgrounds::bakeSize(int projectW, int projectH) {
    const double w = projectW > 0 ? projectW : 1280.0;
    const double h = projectH > 0 ? projectH : 720.0;
    const double k = std::min(1.0, double(kMaxBakeLongSide) / std::max(w, h));
    int bw = std::max(16, int(std::lround(w * k)));
    int bh = std::max(16, int(std::lround(h * k)));
    bw += bw & 1; // dimensões pares: yuv420p não aceita ímpar
    bh += bh & 1;
    return QSize(bw, bh);
}

QString Backgrounds::bake(const QString& id, const Params& p, int w, int h,
                          QString* error) {
    auto fail = [error](const QString& why) -> QString {
        if (error) *error = why;
        return QString();
    };

    if (w <= 0 || h <= 0) return fail(QStringLiteral("dimensão inválida"));
    if (!ids().contains(id)) return fail(QStringLiteral("padrão desconhecido: ") + id);
    if (!encoderAvailable())
        return fail(QStringLiteral("encoder libx264 indisponível"));

    const QString out = bakedPath(id, p, w, h);
    if (bakedExists(id, p, w, h)) return out; // cache hit fora do lock

    QMutexLocker lock(&bakeMutex());
    // Re-verifica depois de esperar a fila: outro thread pode ter assado
    // exatamente este fundo enquanto a gente dormia no mutex.
    if (bakedExists(id, p, w, h)) return out;

    if (!QDir().mkpath(bakedDir()))
        return fail(QStringLiteral("não criou ") + bakedDir());

    const QString tmp = out + QLatin1String(kPartSuffix);
    QFile::remove(tmp); // sobra de um bake interrompido

    FFmpegEncoder enc;
    FFmpegEncoder::Options opts;
    opts.codec = QStringLiteral("libx264");
    opts.preset = QStringLiteral("ultrafast"); // 150 quadros: rapidez > taxa
    opts.bitrate = 3'000'000;                  // fundo suave comprime bem
    opts.maxBFrames = 0;                       // sem B: início/loop sem atraso
    if (!enc.open(tmp, w, h, kLoopFps, opts)) {
        QFile::remove(tmp);
        return fail(QStringLiteral("não abriu o encoder"));
    }

    for (int fi = 0; fi < kLoopFrames; ++fi) {
        // fi/kLoopFps reproduz EXATAMENTE o quadro fi de frameAt(): a
        // sequência assada é a mesma que a miniatura desenha.
        const QImage img = draw(id, p, fi / double(kLoopFps), w, h);
        if (img.isNull()) {
            enc.close();
            QFile::remove(tmp);
            return fail(QStringLiteral("padrão devolveu imagem nula"));
        }
        if (!enc.addFrame(img)) {
            enc.close();
            QFile::remove(tmp);
            return fail(QStringLiteral("addFrame falhou no quadro %1").arg(fi));
        }
    }
    if (!enc.finish()) {
        enc.close();
        QFile::remove(tmp);
        return fail(QStringLiteral("finish falhou"));
    }
    enc.close();

    QFile::remove(out); // troca atômica de conteúdo (mesmo nome = mesmo fundo)
    if (!QFile::rename(tmp, out)) {
        QFile::remove(tmp);
        return fail(QStringLiteral("não renomeou o temporário"));
    }
    pruneBaked();
    if (error) error->clear();
    return out;
}
