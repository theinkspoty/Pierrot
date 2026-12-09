// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QVector>
#include <QtGlobal>

#include <algorithm>
#include <cmath>

// Reverb por CONVOLUÇÃO com IR gerado proceduralmente (Relatorio-Reverb-Plano
// — caminho A). O MESMO IR alimenta os dois lados:
//   preview → nossa convolução (AudioFxDsp);
//   export  → `afir` do ffmpeg com o arquivo gerado da mesma função;
// paridade POR CONSTRUÇÃO. Presets = perfis do gerador (RT60, damping,
// predelay, reflections iniciais, densidade do diffuse).
namespace ReverbIr {

struct Preset {
    const char* id;
    const char* label;
    double rt60;     // segundos (−60 dB)
    double damp;     // 0..1 (cauda mais escura)
    double predelay; // ms
    double early;    // 0..1 nível das reflections iniciais
    double density;  // 0..1 densidade do diffuse
};

inline const QVector<Preset>& presets() {
    static const QVector<Preset> p = {
        {"room_small", "Sala pequena", 0.40, 0.35, 5.0, 0.60, 0.70},
        {"room", "Sala", 0.80, 0.45, 8.0, 0.55, 0.75},
        {"hall", "Concert hall", 1.80, 0.35, 15.0, 0.45, 0.85},
        {"church", "Igreja", 3.00, 0.25, 25.0, 0.50, 0.90},
        {"plate", "Placa", 1.20, 0.65, 1.0, 0.30, 0.95},
        {"cavern", "Caverna", 4.00, 0.15, 40.0, 0.65, 0.60},
        {"doorway", "Porta", 0.30, 0.55, 3.0, 0.70, 0.55},
    };
    return p;
}

// Preset usado quando o projeto não guarda um (compat com os campos
// reverbMix/reverbSize atuais): sala média.
inline const Preset& defaultPreset() { return presets()[1]; }

// O slider "Tamanho da sala" (0..1) vira RT60 0,25..3,0 s — o MESMO
// mapeamento nos dois lados (o Schroeder antigo acoplava fb+damp e o
// export usava ganho de taps: nada disso era comparável).
inline double rt60ForSize(double size) {
    return 0.25 + 2.75 * std::clamp(size, 0.0, 1.0);
}

// Gera uma IR (mono) em float: predelay → taps de early reflection →
// cauda de ruído com decaimento exponencial (−60 dB em rt60) passando por
// um lowpass por amostra (damp). Determinística (xorshift com seed fixa):
// preview e export geram EXATAMENTE o mesmo IR. `seed` por canal (L/R com
// seeds diferentes = estéreo decorrelacionado).
inline QVector<float> generate(double sampleRate, double rt60, double damp,
                               double predelayMs, double early, double density,
                               quint32 seed) {
    const double rt = std::clamp(rt60, 0.05, 4.0);
    const int len = qMax(64, (int)std::lround(sampleRate * rt));
    const int pre =
        qMax(0, (int)std::lround(sampleRate * std::max(0.0, predelayMs) / 1000.0));
    QVector<float> ir(len, 0.0f);

    // xorshift32 — determinístico, sem <random> (mesmo resultado em
    // qualquer build/lado).
    quint32 s = seed ? seed : 1u;
    const auto rnd = [&s]() -> double {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return (double)s / 4294967296.0 * 2.0 - 1.0;
    };

    // Early reflections: taps crescentes até ~80 ms, alternando sinal.
    const int nTaps = 8 + (int)std::lround(std::clamp(density, 0.0, 1.0) * 16);
    for (int i = 0; i < nTaps; ++i) {
        const double frac = std::pow((double)(i + 1) / nTaps, 1.4);
        const int d = pre + (int)std::lround(frac * 0.08 * sampleRate);
        if (d >= len) break;
        ir[d] += (float)(early * (0.9 - 0.6 * frac) * (i % 2 ? -1.0 : 1.0)
                         * (0.5 + 0.5 * rnd()));
    }

    // Cauda diffuse: ruído × env exponencial (ln(1e-3)/rt60 = −60 dB) com
    // lowpass de1 polo (damp: 0 = brilhante, 1 = bem escuro).
    const double k = -6.907755278982137 / rt;
    const double a = 1.0 - 0.9 * std::clamp(damp, 0.0, 1.0);
    double lp = 0.0;
    for (int i = pre; i < len; ++i) {
        const double env = std::exp(k * ((double)i - pre) / sampleRate);
        const double n = rnd();
        lp += a * (n - lp);
        ir[i] += (float)(lp * env * (0.6 + 0.4 * std::clamp(density, 0.0, 1.0)));
    }

    // Energia unitária: nível de wet estável entre presets/tamanhos (o mix
    // do usuário é o único controlador de quantidade).
    double sum = 0.0;
    for (float v : ir) sum += (double)v * v;
    const double g = sum > 0.0 ? 1.0 / std::sqrt(sum) : 1.0;
    for (float& v : ir) v = (float)((double)v * g);
    return ir;
}

// Atalho: IR de um preset com o RT60 puxado do slider de tamanho.
inline QVector<float> generateFor(double sampleRate, const Preset& p,
                                  double size, quint32 seed) {
    return generate(sampleRate, rt60ForSize(size), p.damp, p.predelay,
                    p.early, p.density, seed);
}

} // namespace ReverbIr
