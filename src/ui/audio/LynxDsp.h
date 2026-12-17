// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

// DSP próprio dos efeitos "LS" do preview: Reverb LS (plate) e Pitch Shift
// granular. Implementação original do Pierrot — algoritmos clássicos de
// literatura (Schroeder/Dattorro, granular overlap-add), sem código de
// terceiros. Contrato igual ao AudioFxFallback: configure/resetState/process
// em S16 interleaved 48 kHz, estado entre chunks, hash de parâmetros.

#include <cstdint>

#include <QVector>

class ReverbLs {
public:
    // size 0..1: escala os delays do tanque e o tempo de decaimento.
    void setup(double size);

    // Processa buffers separados L/R (float −1..1). out pode ser in.
    void process(const float* inL, const float* inR,
                 float* outL, float* outR, int n) noexcept;

    void reset() noexcept;

private:
    struct Ap {
        QVector<float> buf;
        int len = 1;
        int pos = 0;
        float g = 0.5f;
        void setup(int length, float coeff) {
            len = length < 1 ? 1 : length;
            buf = QVector<float>(size_t(len), 0.0f);
            pos = 0;
            g = coeff;
        }
        inline float tick(float x) noexcept {
            const float y = buf[size_t(pos)] - g * x;
            buf[size_t(pos)] = x + g * y;
            if (++pos >= len) pos = 0;
            return y;
        }
    };
    struct Delay {
        QVector<float> buf;
        int len = 1;
        int pos = 0;
        void setup(int length) {
            len = length < 1 ? 1 : length;
            buf = QVector<float>(size_t(len), 0.0f);
            pos = 0;
        }
        inline float read() const noexcept { return buf[size_t(pos)]; }
        inline void write(float v) noexcept {
            buf[size_t(pos)] = v;
            if (++pos >= len) pos = 0;
        }
        // Amóstre `off` amostras atrás do escritor (tap de saída).
        inline float tap(int off) const noexcept {
            int k = pos - off;
            while (k < 0) k += len;
            return buf[size_t(k)];
        }
    };

    // Entrada: 4 allpasses em série + predelay.
    Ap inAp[4];
    Delay pre;
    // Tanque de duas metades com realimentação cruzada × decay + damping.
    Ap tankAp[2];
    Delay tankDl[2];
    float dampY[2] {}; // saída do LP de damping por metade
    int tapA0 = 0, tapA1 = 0, tapB0 = 0, tapB1 = 0;
    float decay = 0.7f;
    float size_ = 0.5f;
    bool ready_ = false;
};

class PitchShiftGranular {
public:
    static constexpr int kFs = 48000;

    // cents −1200..+1200; mix 0..1 (dry/wet). Prepara para 48 kHz.
    void setup(double cents, double mix);

    // Processa L/R interleaved float −1..1 in place.
    void process(float* interleaved, int frames) noexcept;

    void reset() noexcept;

    // Latência em frames (grãos precisam de histórico).
    int latencyFrames() const noexcept { return grainLen_; }

private:
    static constexpr int kMaxGrains = 16;
    static constexpr int kGrainMax = 8192;   // ~170 ms @48k
    static constexpr int kHistMax = 16384;   // ~341 ms

    struct Grain {
        bool active = false;
        int remain = 0;      // frames restantes do grão (saída)
        double pos = 0.0;    // posição de leitura na história
        double step = 1.0;   // razão de leitura por frame de saída
    };

    QVector<float> histL_, histR_;  // circular
    int histLen_ = 0;
    int histW_ = 0;
    QVector<float> win_;            // janela seno²
    Grain grains_[kMaxGrains];
    int grainLen_ = 0;
    int spawnEvery_ = 0;
    int countdown_ = 0;
    double ratio_ = 1.0;
    double mix_ = 1.0;
    double cents_ = 0.0;
    bool ready_ = false;

    void spawnGrain(double inputPos);
};

// Estágio combinado (clipe e faixa): pitch granular → Reverb LS.
// Contrato idêntico ao AudioFx (configure/hash/reset/process S16).
class LynxAudioFx {
public:
    LynxAudioFx();

    void configure(bool lsReverb, double lsMix, double lsSize,
                   bool pitch, double pitchCents);
    void resetState();
    void process(int16_t* buf, int frames);

private:
    static constexpr int kCh = 2;

    quint64 key_ = ~quint64(0);
    bool active_ = false;
    bool lsOn_ = false;
    bool pitchOn_ = false;
    ReverbLs ls_;
    PitchShiftGranular pitch_;
    QVector<float> inter_;  // scratch interleaved L/R p/ o granular
    QVector<float> tmpL_, tmpR_; // scratch desentrelaçado p/ o plate
};
