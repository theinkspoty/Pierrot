// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/audio/LynxDsp.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

constexpr float kAntiDenormal = 1.0e-30f;

inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

} // namespace

// ─────────────────────────────────────────────────────────────────────────
// Reverb LS — plate clássica (topologia própria a partir de literatura):
// mono → 4 allpasses de difusão → predelay → tanque de duas metades com
// realimentação cruzada (LP de damping + allpass + delay × decay) → taps
// de saída espelhados em L/R.
// ─────────────────────────────────────────────────────────────────────────

void ReverbLs::setup(double size) {
    size_ = clampf(float(size), 0.0f, 1.0f);
    // Escala de tamanho: delays do tanque entre ~16 e ~47 ms + predelay
    // 5–40 ms. Maior size → tanque maior e RT60 mais longo.
    const float scale = 0.55f + 0.90f * size_; // 0.55..1.45
    const int preLen = int(0.005 * PitchShiftGranular::kFs)
                     + int(size_ * 0.035 * PitchShiftGranular::kFs);
    pre.setup(std::max(1, preLen));

    // Difusão de entrada: allpasses curtos, ganho ~0.6.
    const int apBase = int(0.0042 * PitchShiftGranular::kFs * scale);
    inAp[0].setup(std::max(8, apBase + 11), 0.62f);
    inAp[1].setup(std::max(8, apBase + 37), 0.60f);
    inAp[2].setup(std::max(8, apBase + 59), 0.64f);
    inAp[3].setup(std::max(8, apBase + 83), 0.58f);

    // Tanque: dois delays descorrelacionados e um allpass por metade.
    tankDl[0].setup(std::max(16, int(0.0293 * PitchShiftGranular::kFs * scale)));
    tankDl[1].setup(std::max(16, int(0.0371 * PitchShiftGranular::kFs * scale)));
    tankAp[0].setup(std::max(8, int(0.0051 * PitchShiftGranular::kFs * scale)), 0.55f);
    tankAp[1].setup(std::max(8, int(0.0067 * PitchShiftGranular::kFs * scale)), 0.52f);

    // RT60 ~0.4..3.5 s; decay por round-trip de ~33 ms.
    const double rt60 = 0.40 + 3.10 * double(size_);
    decay = clampf(float(std::pow(10.0, -3.0 * 0.033 / rt60)), 0.20f, 0.96f);

    // Taps de saída em frações fixas do delay de cada metade.
    tapA0 = tankDl[0].len / 3;
    tapA1 = tankDl[0].len / 2;
    tapB0 = tankDl[1].len / 4;
    tapB1 = tankDl[1].len / 2;

    reset();
    ready_ = true;
}

void ReverbLs::reset() noexcept {
    for (auto& a : inAp) { std::fill(a.buf.begin(), a.buf.end(), 0.0f); a.pos = 0; }
    for (auto& a : tankAp) { std::fill(a.buf.begin(), a.buf.end(), 0.0f); a.pos = 0; }
    for (auto& d : tankDl) { std::fill(d.buf.begin(), d.buf.end(), 0.0f); d.pos = 0; }
    std::fill(pre.buf.begin(), pre.buf.end(), 0.0f);
    pre.pos = 0;
    dampY[0] = dampY[1] = 0.0f;
}

void ReverbLs::process(const float* inL, const float* inR,
                       float* outL, float* outR, int n) noexcept {
    if (n <= 0) return;
    if (!ready_) {
        std::memcpy(outL, inL, size_t(n) * sizeof(float));
        std::memcpy(outR, inR, size_t(n) * sizeof(float));
        return;
    }
    // Coeficiente do LP de damping no laço (mais aberto quando size é
    // pequeno; mais escuro quando a sala é grande).
    const float dampK = 0.35f + 0.45f * size_;

    for (int i = 0; i < n; ++i) {
        // Entrada: média mono + anti-denormal.
        float x = (inL[i] + inR[i]) * 0.5f + kAntiDenormal;

        for (auto& a : inAp) x = a.tick(x);

        const float z = pre.read();
        pre.write(x);

        // Metade A: lê a realimentação da metade B (escrita no passo
        // anterior da amostra), aplica damping e soma com o predelay.
        const float fbB = tankDl[1].read();
        dampY[0] += dampK * (fbB - dampY[0]);
        tankDl[0].write(tankAp[0].tick(z + dampY[0] * decay));

        // Metade B: espelhado, lê o que A acabou de escrever.
        const float fbA = tankDl[0].read();
        dampY[1] += dampK * (fbA - dampY[1]);
        tankDl[1].write(tankAp[1].tick(z + dampY[1] * decay));

        // Saída: quatro taps descorrelacionados com spread L/R.
        const float a0 = tankDl[0].tap(tapA0);
        const float a1 = tankDl[0].tap(tapA1);
        const float b0 = tankDl[1].tap(tapB0);
        const float b1 = tankDl[1].tap(tapB1);
        outL[i] = a0 * 0.55f + b0 * 0.35f + a1 * 0.25f;
        outR[i] = b0 * 0.55f + a0 * 0.35f + b1 * 0.25f;
    }
}

// ─────────────────────────────────────────────────────────────────────────
// Pitch Shift granular — overlap-add com janela seno², histórico circular
// compartilhado L/R, spawn periódico cobrindo a duração de saída.
// ─────────────────────────────────────────────────────────────────────────

void PitchShiftGranular::setup(double cents, double mix) {
    cents_ = std::clamp(cents, -1200.0, 1200.0);
    mix_ = std::clamp(mix, 0.0, 1.0);
    ratio_ = std::pow(2.0, cents_ / 1200.0);

    // Grão de saída ~72 ms; cobertura com 50% de sobreposição.
    grainLen_ = int(0.072 * kFs);
    grainLen_ = std::clamp(grainLen_, 256, kGrainMax);
    spawnEvery_ = std::max(1, grainLen_ / 2);

    // Histórico: o grão pode ler até ratio× o próprio comprimento.
    const int need = int(double(grainLen_) * std::max(1.0, ratio_)) + 64;
    histLen_ = std::min(kHistMax, std::max(grainLen_ * 2, need));
    histL_ = QVector<float>(size_t(histLen_), 0.0f);
    histR_ = QVector<float>(size_t(histLen_), 0.0f);
    histW_ = 0;

    // Janela seno² (zero nas pontas do grão → sem costura).
    win_ = QVector<float>(size_t(grainLen_) + 1, 0.0f);
    for (int i = 0; i <= grainLen_; ++i) {
        const double ph = double(i) / double(grainLen_);
        const double w = std::sin(M_PI * ph);
        win_[size_t(i)] = float(w * w);
    }

    for (auto& g : grains_) g = Grain{};
    countdown_ = 0;
    ready_ = true;
}

void PitchShiftGranular::reset() noexcept {
    histL_.fill(0.0f);
    histR_.fill(0.0f);
    histW_ = 0;
    for (auto& g : grains_) g = Grain{};
    countdown_ = 0;
}

void PitchShiftGranular::spawnGrain(double inputPos) {
    for (auto& g : grains_) {
        if (g.active) continue;
        g.active = true;
        g.remain = grainLen_;
        g.pos = inputPos;
        g.step = ratio_;
        return;
    }
    // Sem slot livre: reinicia o mais antigo (mantém a cobertura).
    Grain* oldest = &grains_[0];
    for (auto& g : grains_)
        if (g.remain < oldest->remain) oldest = &g;
    oldest->active = true;
    oldest->remain = grainLen_;
    oldest->pos = inputPos;
    oldest->step = ratio_;
}

void PitchShiftGranular::process(float* interleaved, int frames) noexcept {
    if (!ready_ || frames <= 0) return;
    if (mix_ <= 0.001 || std::fabs(ratio_ - 1.0) < 1e-4) {
        // Bypass (mix 0 ou razão ~1): só mantém o histórico em dia para
        // a virada de parâmetro não começar defasada.
        for (int i = 0; i < frames; ++i) {
            histL_[size_t(histW_)] = interleaved[2 * i];
            histR_[size_t(histW_)] = interleaved[2 * i + 1];
            if (++histW_ >= histLen_) histW_ = 0;
        }
        return;
    }

    const float dry = float(1.0 - mix_);
    const float wet = float(mix_);

    for (int i = 0; i < frames; ++i) {
        const float inL = interleaved[2 * i];
        const float inR = interleaved[2 * i + 1];

        histL_[size_t(histW_)] = inL;
        histR_[size_t(histW_)] = inR;

        if (--countdown_ <= 0) {
            countdown_ = spawnEvery_;
            spawnGrain(double(histW_));
        }

        // Overlap-add dos grãos ativos.
        float accL = 0.0f, accR = 0.0f;
        for (auto& g : grains_) {
            if (!g.active) continue;
            int idx = int(g.pos) % histLen_;
            if (idx < 0) idx += histLen_;
            const int i1 = (idx + 1) % histLen_;
            const float frac = float(g.pos - std::floor(g.pos));
            const float sl = histL_[size_t(idx)]
                           + (histL_[size_t(i1)] - histL_[size_t(idx)]) * frac;
            const float sr = histR_[size_t(idx)]
                           + (histR_[size_t(i1)] - histR_[size_t(idx)]) * frac;
            const int done = grainLen_ - g.remain;
            const float w = win_[size_t(done)];
            accL += sl * w;
            accR += sr * w;

            g.pos += g.step;
            if (g.pos >= double(histLen_)) g.pos -= double(histLen_);
            if (g.pos < 0.0) g.pos += double(histLen_);
            if (--g.remain <= 0) g.active = false;
        }

        // Janela seno² com 50% de sobreposição soma ~1 no steady state;
        // fator 2 cobre a energia da soma de grãos.
        interleaved[2 * i]     = dry * inL + wet * clampf(accL * 2.0f, -1.5f, 1.5f);
        interleaved[2 * i + 1] = dry * inR + wet * clampf(accR * 2.0f, -1.5f, 1.5f);

        if (++histW_ >= histLen_) histW_ = 0;
    }
}

// ─────────────────────────────────────────────────────────────────────────
// LynxAudioFx — orquestra pitch → Reverb LS no contrato do AudioFx.
// ─────────────────────────────────────────────────────────────────────────

LynxAudioFx::LynxAudioFx() = default;

void LynxAudioFx::configure(bool lsReverb, double lsMix, double lsSize,
                            bool pitch, double pitchCents) {
    const quint64 key =
        (lsReverb ? quint64(1) : 0u)
        + (quint64(std::llround(std::clamp(lsMix, 0.0, 1.0) * 100.0)) << 1)
        + (quint64(std::llround(std::clamp(lsSize, 0.0, 1.0) * 100.0)) << 9)
        + (pitch ? (quint64(1) << 17) : quint64(0))
        + (quint64(std::llround(std::clamp(pitchCents, -1200.0, 1200.0)
                                + 1200.0)) << 18);
    if (key == key_) return;
    key_ = key;

    lsOn_ = lsReverb && lsMix > 0.01;
    pitchOn_ = pitch && std::fabs(pitchCents) > 0.5;

    if (lsOn_) ls_.setup(std::clamp(lsSize, 0.0, 1.0));
    if (pitchOn_) pitch_.setup(pitchCents, 1.0);

    active_ = lsOn_ || pitchOn_;
    if (active_) resetState();
}

void LynxAudioFx::resetState() {
    ls_.reset();
    pitch_.reset();
}

void LynxAudioFx::process(int16_t* buf, int frames) {
    if (!active_ || frames <= 0) return;

    if (inter_.size() < frames * 2) inter_.resize(frames * 2);
    float* inter = inter_.data();

    // S16 → float interleaved.
    for (int i = 0; i < frames * 2; ++i)
        inter[i] = buf[i] / 32768.0f;

    // Ordem: pitch (corrige a fonte) → Reverb LS (ambiente).
    if (pitchOn_)
        pitch_.process(inter, frames);

    if (lsOn_) {
        // Desentrelaça → plate → volta a entrelaçar.
        if (tmpL_.size() < frames) {
            tmpL_.resize(frames);
            tmpR_.resize(frames);
        }
        float* l = tmpL_.data();
        float* r = tmpR_.data();
        for (int i = 0; i < frames; ++i) {
            l[i] = inter[2 * i];
            r[i] = inter[2 * i + 1];
        }
        ls_.process(l, r, l, r, frames);
        for (int i = 0; i < frames; ++i) {
            inter[2 * i] = l[i];
            inter[2 * i + 1] = r[i];
        }
    }

    // float → S16 com clamp.
    for (int i = 0; i < frames * 2; ++i)
        buf[i] = int16_t(std::lround(clampf(inter[i], -1.0f, 1.0f) * 32767.0f));
}
