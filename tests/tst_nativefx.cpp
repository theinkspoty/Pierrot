// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Testes dos efeitos nativos de vídeo (NativeFx.h). O contrato é paridade
// por construção: função pura sobre QImage, tempo alinhado a frame e grão
// determinístico por (id do clipe, tempo) → preview e bake do export
// produzem os mesmos quadros. Estes testes travam o look "Peaky"
// (color grading sombrio): paridade neutra, preservação de alpha,
// escurecimento, clamp e determinismo do grão.

#include <QtTest>

#include "colombina/render/NativeFx.h"

namespace {

QImage sampleImage(int w = 48, int h = 32) {
    QImage img(w, h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < w; ++x)
            row[x] = qRgba((x * 255) / (w - 1), (y * 255) / (h - 1),
                           ((x + y) * 255) / (w + h - 2), 255);
    }
    // Alfa variável num canto: o look não pode mexer no canal alfa.
    for (int y = 0; y < 8; ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < 8; ++x)
            row[x] = qRgba(qRed(row[x]), qGreen(row[x]), qBlue(row[x]), 128);
    }
    return img;
}

int maxChannelDelta(const QImage& a, const QImage& b) {
    int worst = 0;
    for (int y = 0; y < a.height(); ++y) {
        const QRgb* ra = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        const QRgb* rb = reinterpret_cast<const QRgb*>(b.constScanLine(y));
        for (int x = 0; x < a.width(); ++x) {
            worst = qMax(worst, qAbs(qRed(ra[x]) - qRed(rb[x])));
            worst = qMax(worst, qAbs(qGreen(ra[x]) - qGreen(rb[x])));
            worst = qMax(worst, qAbs(qBlue(ra[x]) - qBlue(rb[x])));
            worst = qMax(worst, qAbs(qAlpha(ra[x]) - qAlpha(rb[x])));
        }
    }
    return worst;
}

// Parâmetros neutros: exposição 0 stop, contraste 1.0, saturação 1.0 e
// zero de teal/âmbar/vinheta/grão → o quadro tem de passar intacto.
void applyNeutral(QImage& img, const QString& id = QStringLiteral("c1"),
                  double t = 0.0) {
    NativeFx::peaky(img, 0.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.0, id, t);
}

} // namespace

class TestNativeFx : public QObject {
    Q_OBJECT

private slots:
    void hasFxGatesOnPeakyEnabled();
    void neutralParamsLeaveImageUntouched();
    void lookDarkensMidGray();
    void alphaIsPreserved();
    void channelsStayInByteRange();
    void grainIsDeterministicPerClipAndTime();
    void applyClipFxRunsPeaky();
};

void TestNativeFx::hasFxGatesOnPeakyEnabled() {
    Clip c;
    QVERIFY(!NativeFx::hasFx(c));
    c.peakyEnabled = true;
    QVERIFY(NativeFx::hasFx(c));
}

void TestNativeFx::neutralParamsLeaveImageUntouched() {
    const QImage src = sampleImage();
    QImage dst = src;
    applyNeutral(dst);
    // Tolerância de 1 por canal (ida e volta por float em 8 bits).
    QVERIFY(maxChannelDelta(src, dst) <= 1);

    // E desligado: applyClipFx nem toca na imagem.
    Clip c;
    QImage untouched = src;
    NativeFx::applyClipFx(untouched, c, 0.0);
    QCOMPARE(untouched.constBits(), src.constBits());
}

void TestNativeFx::lookDarkensMidGray() {
    QImage img(16, 16, QImage::Format_ARGB32);
    img.fill(qRgba(128, 128, 128, 255));
    const int before = qRed(reinterpret_cast<const QRgb*>(img.constScanLine(0))[0]);

    // Defaults do look (documentação Peaky): exposição -0.25 stops,
    // contraste 1.25 e saturação 0.60.
    NativeFx::peaky(img, -0.25, 1.25, 0.60, 0.08, 0.05, 0.35, 0.03,
                    QStringLiteral("c1"), 0.0);

    const QRgb p = reinterpret_cast<const QRgb*>(img.constScanLine(0))[0];
    // Cinza médio cai (exposição baixa) e a saturação se aproxima do cinza.
    QVERIFY(qRed(p) < before);
    QVERIFY(qBlue(p) < before);
    // Alfa intacto.
    QCOMPARE(qAlpha(p), 255);
}

void TestNativeFx::alphaIsPreserved() {
    const QImage src = sampleImage();
    QImage dst = src;
    NativeFx::peaky(dst, -0.5, 1.4, 0.3, 0.15, 0.1, 0.5, 0.08,
                    QStringLiteral("c1"), 0.0);
    for (int y = 0; y < dst.height(); ++y) {
        const QRgb* ra = reinterpret_cast<const QRgb*>(src.constScanLine(y));
        const QRgb* rb = reinterpret_cast<const QRgb*>(dst.constScanLine(y));
        for (int x = 0; x < dst.width(); ++x)
            QCOMPARE(qAlpha(rb[x]), qAlpha(ra[x]));
    }
}

void TestNativeFx::channelsStayInByteRange() {
    // Parâmetros agressivos (limites do model/serialização) não podem
    // estourar o byte: o kernel faz clamp antes de escrever.
    QImage img = sampleImage();
    NativeFx::peaky(img, 1.0, 2.0, 0.0, 0.5, 0.4, 1.0, 0.2,
                    QStringLiteral("c1"), 0.5);
    for (int y = 0; y < img.height(); ++y) {
        const QRgb* row = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const QRgb p = row[x];
            QVERIFY(qRed(p) >= 0 && qRed(p) <= 255);
            QVERIFY(qGreen(p) >= 0 && qGreen(p) <= 255);
            QVERIFY(qBlue(p) >= 0 && qBlue(p) <= 255);
        }
    }
}

void TestNativeFx::grainIsDeterministicPerClipAndTime() {
    // Mesma entrada + mesmo (id, tempo) → byte a byte idêntico.
    QImage a = sampleImage();
    QImage b = sampleImage();
    NativeFx::peaky(a, 0.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.05,
                    QStringLiteral("c1"), 1.0);
    NativeFx::peaky(b, 0.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.05,
                    QStringLiteral("c1"), 1.0);
    QCOMPARE(maxChannelDelta(a, b), 0);

    // Tempo diferente → o grão anima (preview ≠ quadro vizinho).
    QImage c = sampleImage();
    NativeFx::peaky(c, 0.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.05,
                    QStringLiteral("c1"), 2.0);
    QVERIFY(maxChannelDelta(a, c) > 0);

    // Outro clipe com o mesmo tempo → ruído diferente (sem vazamento
    // de estado entre clipes).
    QImage d = sampleImage();
    NativeFx::peaky(d, 0.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.05,
                    QStringLiteral("c2"), 1.0);
    QVERIFY(maxChannelDelta(a, d) > 0);
}

void TestNativeFx::applyClipFxRunsPeaky() {
    const QImage src = sampleImage();
    Clip c;
    c.peakyEnabled = true;
    c.peakyVignette = 0.5; // garante diferença clara sem depender do grão

    QImage dst = src;
    NativeFx::applyClipFx(dst, c, 0.0);
    // A vinheta escurece a borda em relação ao original — pega o canto
    // SUPERIOR DIREITO (branco no sample): o superior esquerdo é preto
    // e não fica mais escuro.
    const int cx = src.width() - 1;
    const QRgb cornerBefore = reinterpret_cast<const QRgb*>(src.constScanLine(0))[cx];
    const QRgb cornerAfter = reinterpret_cast<const QRgb*>(dst.constScanLine(0))[cx];
    QVERIFY(qRed(cornerAfter) < qRed(cornerBefore));
    // Sem o flag, a cadeia não roda.
    c.peakyEnabled = false;
    QImage idle = src;
    NativeFx::applyClipFx(idle, c, 0.0);
    QCOMPARE(idle.constBits(), src.constBits());
}

QTEST_APPLESS_MAIN(TestNativeFx)
#include "tst_nativefx.moc"
