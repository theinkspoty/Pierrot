// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

// Teste do motor de fundos animados (colombina/render):
//   1. determinismo — mesma entrada, mesmo quadro;
//   2. fechamento do loop — draw(t=0) É draw(t=5) byte a byte em TODOS os
//      padrões, não só nos que a UI usa (é o que garante que o MP4 não tem
//      costura no ponto de repetição);
//   3. id desconhecido devolve imagem nula (o chamador decide, nunca um
//      fundo preto disfarçado de sucesso);
//   4. bake —150 quadros viram um MP4 de 5 s válido, e o cache reutiliza
//      o arquivo. Pula se o build do FFmpeg não tiver libx264.

#include <QtTest>

#include "colombina/render/BackgroundBaker.h"
#include "colombina/render/BackgroundPatterns.h"
#include "laartman/core/FFmpegDecoder.h"

#include <QDebug>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <cstring>

namespace {

bool sameImage(const QImage& a, const QImage& b) {
    if (a.isNull() || b.isNull()) return false;
    if (a.size() != b.size() || a.format() != b.format()) return false;
    if (a.bytesPerLine() != b.bytesPerLine()) return false;
    return std::memcmp(a.constBits(), b.constBits(),
                       size_t(a.bytesPerLine()) * size_t(a.height())) == 0;
}

} // namespace

class tst_backgrounds : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void frameAtQuantizaParaAGrade();
    void todosOsPadroesSaoDeterministicos();
    void todosOsPadroesFechamOLoop();
    void idDesconhecidoDevolveNulo();
    void bakeSizeRespeitaOTeto();
    void bakeGerarMp4DeCincoSegundos();
    void bakeReaproveitaOCache();
    void bakeNoTamanhoRealDoProjeto(); // só com PIERROT_BAKE_BENCH=1
};

void tst_backgrounds::initTestCase() {
    // Desvia o bake para o diretório de teste do Qt: o teste não pode
    // poluir (nem depender do) o cache real do usuário.
    QStandardPaths::setTestModeEnabled(true);
}

void tst_backgrounds::frameAtQuantizaParaAGrade() {
    QCOMPARE(Backgrounds::frameAt(0.0), 0);
    // O fim do loop cai no MESMO quadro do início: é aí que o ciclo fecha.
    QCOMPARE(Backgrounds::frameAt(Backgrounds::kLoopSeconds), 0);
    QCOMPARE(Backgrounds::frameAt(2.0 * Backgrounds::kLoopSeconds), 0);
    QCOMPARE(Backgrounds::frameAt(-0.5), Backgrounds::kLoopFrames - 15);
    QCOMPARE(Backgrounds::frameAt(1.0 / Backgrounds::kLoopFps), 1);
    // Um quadro antes do fim é o último da grade, nunca "fora".
    const double last = (Backgrounds::kLoopFrames - 1) / double(Backgrounds::kLoopFps);
    QCOMPARE(Backgrounds::frameAt(last), Backgrounds::kLoopFrames - 1);
    QVERIFY(Backgrounds::frameAt(last) < Backgrounds::kLoopFrames);
}

void tst_backgrounds::todosOsPadroesSaoDeterministicos() {
    const QStringList all = Backgrounds::ids();
    QVERIFY2(all.size() >= 10, "catálogo pequeno demais para uma v1");
    // Dois tamanhos, um deles ímpar: é no ímpar que a matemática de linha
    // (horizonte, espelho, arredondamento para par) costuma escorregar e
    // deixar pixel por escrever — que aparece aqui como não-determinismo.
    const QSize sizes[] = {QSize(96, 54), QSize(97, 53)};
    for (const QString& id : all) {
        Backgrounds::Params p;
        for (const QSize& sz : sizes) {
            const QImage a = Backgrounds::draw(id, p, 1.25, sz.width(), sz.height());
            const QImage b = Backgrounds::draw(id, p, 1.25, sz.width(), sz.height());
            QVERIFY2(!a.isNull(),
                     qPrintable(QStringLiteral("%1 devolveu nulo").arg(id)));
            QVERIFY2(sameImage(a, b),
                     qPrintable(QStringLiteral("%1 não é determinístico em %2×%3")
                                    .arg(id)
                                    .arg(sz.width())
                                    .arg(sz.height())));
        }
    }
}

void tst_backgrounds::todosOsPadroesFechamOLoop() {
    const QStringList all = Backgrounds::ids();
    for (const QString& id : all) {
        // Parâmetros fora do padrão também têm que fechar: é o campo que a
        // UI usa livremente (cores/escala), então o teste varre variações.
        QVector<Backgrounds::Params> variants;
        variants.append(Backgrounds::Params{});
        Backgrounds::Params dark;
        dark.a = QColor(3, 40, 12);
        dark.b = QColor(255, 90, 10);
        dark.c = QColor(200, 255, 120);
        dark.scale = 0.6;
        variants.append(dark);
        Backgrounds::Params light;
        light.a = QColor(255, 255, 255);
        light.b = QColor(0, 0, 0);
        light.c = QColor(90, 90, 255);
        light.scale = 1.8;
        variants.append(light);
        for (const Backgrounds::Params& p : variants) {
            // Tamanho ímpar de propósito: é onde a aritmética de linha (e
            // qualquer pixel não pintado) costuma aparecer.
            const QImage a = Backgrounds::draw(id, p, 0.0, 81, 49);
            const QImage b =
                Backgrounds::draw(id, p, Backgrounds::kLoopSeconds, 81, 49);
            const QImage c =
                Backgrounds::draw(id, p, 3.0 * Backgrounds::kLoopSeconds, 81, 49);
            QVERIFY2(!a.isNull(), qPrintable(id));
            QVERIFY2(sameImage(a, b),
                     qPrintable(QStringLiteral("%1 não fecha o loop em 5 s")
                                    .arg(id)));
            QVERIFY2(sameImage(a, c),
                     qPrintable(QStringLiteral("%1 não fecha o loop em 15 s")
                                    .arg(id)));
        }
    }
}

void tst_backgrounds::idDesconhecidoDevolveNulo() {
    const QImage img = Backgrounds::draw(QStringLiteral("nao-existe"),
                                         Backgrounds::Params{}, 0.0, 64, 36);
    QVERIFY(img.isNull());
    QVERIFY(Backgrounds::ids().contains(QStringLiteral("checker")));
    QVERIFY(Backgrounds::ids().contains(QStringLiteral("waterMirror")));
}

void tst_backgrounds::bakeSizeRespeitaOTeto() {
    const QSize big = Backgrounds::bakeSize(3840, 2160);
    QCOMPARE(big.width(), Backgrounds::kMaxBakeLongSide);
    QVERIFY(big.height() > 0);
    QCOMPARE(big.width() % 2, 0);
    QCOMPARE(big.height() % 2, 0);
    // Proporção preservada (±1 px de arredondamento para par).
    QVERIFY(qAbs(big.width() / double(big.height()) - 3840.0 / 2160.0) < 0.02);

    const QSize small = Backgrounds::bakeSize(640, 360);
    QCOMPARE(small, QSize(640, 360)); // abaixo do teto não cresce nem encolhe

    // Projeto sem tamanho definido cai num padrão seguro (par, ≤ teto).
    const QSize fallback = Backgrounds::bakeSize(0, 0);
    QVERIFY(fallback.width() > 0 && fallback.height() > 0);
    QCOMPARE(fallback.width() % 2, 0);
    QVERIFY(fallback.width() <= Backgrounds::kMaxBakeLongSide);
}

void tst_backgrounds::bakeGerarMp4DeCincoSegundos() {
    if (!Backgrounds::encoderAvailable())
        QSKIP("encoder libx264 indisponível neste build do FFmpeg");

    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    Backgrounds::Params p;
    const QString path = Backgrounds::bake(QStringLiteral("checker"), p, 128, 72);
    QVERIFY2(!path.isEmpty(), "bake devolveu vazio");
    QVERIFY2(QFileInfo(path).size() > 0, "MP4 vazio");

    const FFmpegMediaInfo info = FFmpegDecoder::probe(path);
    QVERIFY2(info.hasVideo, "o fundo assado não tem stream de vídeo");
    QCOMPARE(info.width, 128);
    QCOMPARE(info.height, 72);
    QVERIFY2(qAbs(info.fps - Backgrounds::kLoopFps) < 0.01,
             qPrintable(QStringLiteral("fps do fundo: %1").arg(info.fps)));
    QVERIFY2(qAbs(info.duration - Backgrounds::kLoopSeconds) < 0.25,
             qPrintable(QStringLiteral("duração do fundo: %1 (esperado %2)")
                            .arg(info.duration)
                            .arg(Backgrounds::kLoopSeconds)));

    // O primeiro e o último quadro do arquivo são o mesmo instante do
    // loop: se algum padrão escapasse da quantização, apareceria aqui como
    // duração errada ou como quadro faltando no fim.
    FFmpegDecoder dec;
    dec.setHardwareDecodeAllowed(false);
    QVERIFY2(dec.open(path), "não abriu o fundo assado");
    const QImage first = dec.frameAt(0.0, 128);
    const QImage last = dec.frameAt(Backgrounds::kLoopSeconds - 1.0 / 30.0, 128);
    QVERIFY(!first.isNull());
    QVERIFY(!last.isNull());
    dec.close();
}

void tst_backgrounds::bakeReaproveitaOCache() {
    if (!Backgrounds::encoderAvailable())
        QSKIP("encoder libx264 indisponível neste build do FFmpeg");

    Backgrounds::Params p;
    p.a = QColor(10, 20, 30);
    p.b = QColor(200, 120, 40);
    p.c = QColor(255, 255, 255);
    p.scale = 1.25;

    const QString path = Backgrounds::bake(QStringLiteral("bubbles"), p, 96, 54);
    QVERIFY(!path.isEmpty());
    QVERIFY(Backgrounds::bakedExists(QStringLiteral("bubbles"), p, 96, 54));

    // Mesmos parâmetros → mesmo caminho (é o que faz o 2º arrasto ser
    // instantâneo e o que refaz, com o MESMO nome, um arquivo podado).
    const QString again = Backgrounds::bake(QStringLiteral("bubbles"), p, 96, 54);
    QCOMPARE(again, path);

    // Parâmetros diferentes → arquivo diferente (cores não se misturam).
    p.scale = 0.75;
    QVERIFY(Backgrounds::bakedPath(QStringLiteral("bubbles"), p, 96, 54) != path);

    // Padrão desconhecido nunca assa nada.
    QString err;
    QVERIFY(Backgrounds::bake(QStringLiteral("inexistente"), p, 96, 54, &err)
                .isEmpty());
    QVERIFY(!err.isEmpty());
}

// Medição do custo do 1º arrasto (o que o usuário vai sentir). Opt-in para
// não inflar o tempo da suíte: PIERROT_BAKE_BENCH=1 ./tst_backgrounds
void tst_backgrounds::bakeNoTamanhoRealDoProjeto() {
    if (!qEnvironmentVariableIsSet("PIERROT_BAKE_BENCH"))
        QSKIP("bench opt-in: PIERROT_BAKE_BENCH=1");
    if (!Backgrounds::encoderAvailable())
        QSKIP("encoder libx264 indisponível neste build do FFmpeg");

    const QSize sz = Backgrounds::bakeSize(1920, 1080);
    QVERIFY(sz.width() <= Backgrounds::kMaxBakeLongSide);

    const QStringList ids = {QStringLiteral("checker"), QStringLiteral("bubbles"),
                             QStringLiteral("plasma"), QStringLiteral("tvStatic"),
                             QStringLiteral("waterMirror")};
    for (const QString& id : ids) {
        QElapsedTimer t;
        t.start();
        const QString path = Backgrounds::bake(id, Backgrounds::Params{},
                                               sz.width(), sz.height());
        const qint64 ms = t.elapsed();
        QVERIFY2(!path.isEmpty(), qPrintable(id));
        qInfo().noquote() << QStringLiteral("%1 %2×%3 → %4 ms (%5 KB)")
                                 .arg(id)
                                 .arg(sz.width())
                                 .arg(sz.height())
                                 .arg(ms)
                                 .arg(QFileInfo(path).size() / 1024);
        // Limpa para o próximo padrão não reutilizar o cache e mascarar o
        // tempo (o cache hit é o caso bom, não o que se quer medir).
        QFile::remove(path);
    }
}

QTEST_MAIN(tst_backgrounds)
#include "tst_backgrounds.moc"
