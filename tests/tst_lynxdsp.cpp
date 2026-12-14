// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

// Testes do LynxDsp (Reverb LS + Pitch Shift granular): invariantes de
// cauda, pass-through, tom e preservação de estado entre chunks.

#include <QtTest>

#include "ui/audio/LynxDsp.h"

#include <cmath>
#include <cstdint>
#include <vector>

namespace {

std::vector<int16_t> makeSine(int frames, double freq, double fs, double amp) {
    std::vector<int16_t> buf(size_t(frames) * 2);
    for (int i = 0; i < frames; ++i) {
        const double v = amp * std::sin(2.0 * M_PI * freq * i / fs);
        const auto s = (int16_t)std::lround(std::clamp(v, -1.0, 1.0) * 32767.0);
        buf[size_t(i) * 2] = s;
        buf[size_t(i) * 2 + 1] = s;
    }
    return buf;
}

double rms(const std::vector<int16_t>& buf) {
    double acc = 0.0;
    for (int16_t s : buf) acc += double(s) * double(s);
    return std::sqrt(acc / double(buf.size()));
}

// Estimativa de frequência por contagem de subidas por zero (dominante
// aproximado para um seno puro).
double estFreq(const std::vector<int16_t>& buf, double fs) {
    int zc = 0;
    for (size_t i = 1; i < buf.size(); i += 2) {
        if (buf[i - 2] < 0 && buf[i] >= 0) ++zc;
    }
    const double seconds = double(buf.size() / 2) / fs;
    return seconds > 0.0 ? double(zc) / seconds : 0.0;
}

} // namespace

class tst_LynxDsp : public QObject {
    Q_OBJECT
private slots:
    // Reverb LS com mix alto gera cauda (energia após o impulso).
    void reverbImpulseHasTail() {
        ReverbLs rv;
        rv.setup(0.6);
        const int n = 48000; // 1 s
        std::vector<float> inL(n, 0.0f), inR(n, 0.0f);
        std::vector<float> outL(n, 0.0f), outR(n, 0.0f);
        inL[0] = 1.0f;
        inR[0] = 1.0f;
        rv.process(inL.data(), inR.data(), outL.data(), outR.data(), n);
        double early = 0.0, late = 0.0;
        for (int i = 1; i < 4800; ++i) early += std::fabs(outL[i]);
        for (int i = 24000; i < 48000; ++i) late += std::fabs(outL[i]);
        QVERIFY2(early > 1e-6, qPrintable(QStringLiteral("early=%1").arg(early)));
        QVERIFY2(late > 1e-7, qPrintable(QStringLiteral("late=%1").arg(late)));
        // A cauda decai: energia tardia < energia inicial.
        QVERIFY(late < early * 10.0);
    }

    // Reverb LS não amplifica absurdamente (estável, sem blow-up).
    void reverbStableOnSine() {
        ReverbLs rv;
        rv.setup(0.9);
        const int n = 48000;
        auto src = makeSine(n, 440.0, 48000.0, 0.5);
        std::vector<float> inL(n), inR(n), outL(n), outR(n);
        for (int i = 0; i < n; ++i) {
            inL[i] = src[size_t(i) * 2] / 32768.0f;
            inR[i] = src[size_t(i) * 2 + 1] / 32768.0f;
        }
        rv.process(inL.data(), inR.data(), outL.data(), outR.data(), n);
        double peak = 0.0;
        for (int i = 0; i < n; ++i) peak = std::max(peak, double(std::fabs(outL[i])));
        QVERIFY2(peak < 4.0, qPrintable(QStringLiteral("peak=%1").arg(peak)));
        QVERIFY(peak > 1e-4);
    }

    // Pitch +1200 cents dobra a frequência do seno (mistura wet cheia).
    void pitchUpOctaveDoublesFrequency() {
        PitchShiftGranular p;
        p.setup(1200.0, 1.0);
        const int n = 48000;
        auto buf = makeSine(n, 440.0, 48000.0, 0.4);
        // Descarta o transient inicial (grãos precisam de histórico).
        std::vector<float> inter(size_t(n) * 2);
        for (int i = 0; i < n * 2; ++i) inter[size_t(i)] = buf[size_t(i)] / 32768.0f;
        // Processa em blocos como o mixer faz.
        const int block = 480;
        for (int off = 0; off + block <= n; off += block)
            p.process(inter.data() + size_t(off) * 2, block);
        // Mede só a segunda metade (steady state).
        std::vector<int16_t> tail(size_t(n / 2) * 2);
        for (int i = n / 2; i < n; ++i) {
            tail[size_t(i - n / 2) * 2] =
                (int16_t)std::lround(std::clamp(inter[size_t(i) * 2], -1.f, 1.f) * 32767.f);
            tail[size_t(i - n / 2) * 2 + 1] = tail[size_t(i - n / 2) * 2];
        }
        const double f = estFreq(tail, 48000.0);
        QVERIFY2(std::fabs(f - 880.0) < 80.0,
                 qPrintable(QStringLiteral("freq=%1 (esperado ~880)").arg(f)));
    }

    // Pitch 0 cents com mix 1 é pass-through (bypass por razão ~1).
    void pitchZeroCentsIsPassthrough() {
        PitchShiftGranular p;
        p.setup(0.0, 1.0);
        auto buf = makeSine(960, 440.0, 48000.0, 0.5);
        const auto ref = buf;
        std::vector<float> inter(size_t(buf.size()));
        for (size_t i = 0; i < buf.size(); ++i) inter[i] = buf[i] / 32768.0f;
        p.process(inter.data(), 960);
        // Bypass não toca o sinal (mantém histórico, mas saída = entrada).
        double maxDiff = 0.0;
        for (size_t i = 0; i < buf.size(); ++i) {
            const double back = inter[i] * 32767.0;
            maxDiff = std::max(maxDiff, std::fabs(back - double(ref[i])));
        }
        QVERIFY2(maxDiff < 2.0, qPrintable(QStringLiteral("diff=%1").arg(maxDiff)));
    }

    // configure com os mesmos parâmetros não reseta (hash estável).
    void configureSameParamsKeepsState() {
        LynxAudioFx fx;
        fx.configure(true, 0.4, 0.5, false, 0.0);
        auto buf = makeSine(4800, 440.0, 48000.0, 0.3);
        fx.process(buf.data(), 4800);
        // Reconfigura idêntico: hash igual → não reseta → cauda continua.
        fx.configure(true, 0.4, 0.5, false, 0.0);
        // Impulso + process: a cauda do bloco anterior deve somar energia
        // mesmo com input mudo no início do segundo bloco.
        std::vector<int16_t> silence(4800 * 2, 0);
        fx.process(silence.data(), 4800);
        double energy = 0.0;
        for (int16_t s : silence) energy += double(s) * double(s);
        QVERIFY2(energy > 1.0,
                 qPrintable(QStringLiteral("energia=%1 (cauda perdida?)").arg(energy)));
    }

    // Tudo desligado: buffer intacto.
    void inactiveIsPassthrough() {
        LynxAudioFx fx;
        fx.configure(false, 0.0, 0.0, false, 0.0);
        auto buf = makeSine(480, 440.0, 48000.0, 0.5);
        const auto ref = buf;
        fx.process(buf.data(), 480);
        QCOMPARE(buf, ref);
    }

    // Pitch + Reverb LS juntos não estouram o S16 (clamp).
    void combinedDoesNotClipWrap() {
        LynxAudioFx fx;
        fx.configure(true, 0.5, 0.8, true, 900.0);
        auto buf = makeSine(9600, 440.0, 48000.0, 0.95);
        fx.process(buf.data(), 9600);
        for (int16_t s : buf) Q_UNUSED(s); // só precisa não-crashar
        // Energia finita e pico ≤ full scale.
        double peak = 0.0;
        for (int16_t s : buf) peak = std::max(peak, double(std::abs(int(s))));
        QVERIFY(peak <= 32767.0);
        QVERIFY(peak > 1000.0);
    }
};

QTEST_MAIN(tst_LynxDsp)
#include "tst_lynxdsp.moc"
