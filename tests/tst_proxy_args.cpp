// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

// Contrato da montagem de args do proxy (ProxyArgs.h): fallback software,
// caminho NVENC, e os invariantes que já quebraram uma vez (extensão .mp4 no
// saída, -an/-sn, escala 1920). Não roda o ffmpeg.

#include <QtTest>

#include "colombina/ffmpeg/ProxyArgs.h"

class TstProxyArgs : public QObject {
    Q_OBJECT
private slots:
    void softwareFallback();
    void nvencPath();
    void gpuPipeline();
    void gpuPipelineFallsBackFlags();
    void keepsContainerExtension();
    void stripsAudioAndSubs();
};

void TstProxyArgs::softwareFallback() {
    const QStringList a = buildProxyVideoArgs(
        QStringLiteral("/in/src.mov"), QStringLiteral("/out/p.mp4"), QString());
    QVERIFY(a.contains(QStringLiteral("libx264")));
    QVERIFY(!a.contains(QStringLiteral("h264_nvenc")));
    QVERIFY(!a.contains(QStringLiteral("-hwaccel")));
    QVERIFY(a.contains(QStringLiteral("-crf")));
    QVERIFY(a.contains(QStringLiteral("28")));
    QVERIFY(a.contains(QStringLiteral("veryfast")));
}

void TstProxyArgs::nvencPath() {
    const QStringList a = buildProxyVideoArgs(
        QStringLiteral("/in/src.mov"), QStringLiteral("/out/p.mp4"),
        QStringLiteral("h264_nvenc"));
    const int c = a.indexOf(QStringLiteral("-c:v"));
    QVERIFY(c >= 0);
    QCOMPARE(a.at(c + 1), QStringLiteral("h264_nvenc"));
    // Qualidade VBR no espírito do CRF 28 (equivalente profissional).
    QVERIFY(a.contains(QStringLiteral("-cq")));
    QVERIFY(a.contains(QStringLiteral("28")));
    QVERIFY(!a.contains(QStringLiteral("-crf")));
    // Só encode na GPU: decode/scale continuam em CPU neste modo.
    QVERIFY(!a.contains(QStringLiteral("-hwaccel")));
    QVERIFY(a.contains(QStringLiteral("scale='min(1920,iw)':-2")));
}

void TstProxyArgs::gpuPipeline() {
    const QStringList a = buildProxyVideoArgs(
        QStringLiteral("/in/src.mov"), QStringLiteral("/out/p.mp4"),
        QStringLiteral("h264_nvenc"), /*hwPipeline=*/true);
    const int hw = a.indexOf(QStringLiteral("-hwaccel"));
    QVERIFY(hw >= 0);
    QCOMPARE(a.at(hw + 1), QStringLiteral("cuda"));
    QVERIFY(a.contains(QStringLiteral("-hwaccel_output_format")));
    QVERIFY(a.contains(QStringLiteral("scale_cuda=min(1920\\,iw):-2")));
    const int c = a.indexOf(QStringLiteral("-c:v"));
    QCOMPARE(a.at(c + 1), QStringLiteral("h264_nvenc"));
    // Não mistura scale CPU no modo GPU.
    QVERIFY(!a.contains(QStringLiteral("scale='min(1920,iw)':-2")));
}

void TstProxyArgs::gpuPipelineFallsBackFlags() {
    // hwPipeline sem nvenc é ignorado (flags de GPU inúteis sem o encoder).
    const QStringList a = buildProxyVideoArgs(
        QStringLiteral("/in/src.mov"), QStringLiteral("/out/p.mp4"),
        QString(), /*hwPipeline=*/true);
    QVERIFY(!a.contains(QStringLiteral("-hwaccel")));
    QVERIFY(a.contains(QStringLiteral("libx264")));
}

void TstProxyArgs::keepsContainerExtension() {
    // Regressão: saída "...mp4.tmp" (sem .mp4 final) fazia o ffmpeg abortar
    // com "Unable to choose an output format" e TODA fila de proxy falhar.
    const QStringList a = buildProxyVideoArgs(
        QStringLiteral("/in/a.mp4"), QStringLiteral("/cache/x.mp4.tmp.mp4"),
        QString());
    QCOMPARE(a.last(), QStringLiteral("/cache/x.mp4.tmp.mp4"));
    QVERIFY(a.last().endsWith(QStringLiteral(".mp4")));
}

void TstProxyArgs::stripsAudioAndSubs() {
    const QStringList a = buildProxyVideoArgs(
        QStringLiteral("/in/a.mp4"), QStringLiteral("/out/p.mp4"),
        QStringLiteral("h264_nvenc"));
    QVERIFY(a.contains(QStringLiteral("-an")));
    QVERIFY(a.contains(QStringLiteral("-sn")));
    QVERIFY(a.contains(QStringLiteral("scale='min(1920,iw)':-2")));
}

QTEST_GUILESS_MAIN(TstProxyArgs)
#include "tst_proxy_args.moc"
