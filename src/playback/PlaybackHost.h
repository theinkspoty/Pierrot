// Pierrot — playback
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "colombina/models/Project.h"

class Clip;

// Contrato entre o motor de transporte (PlaybackEngine) e quem o hospeda
// (PreviewWidget, source monitor, preview externo, ...). O motor NÃO conhece
// Qt widgets, decoders ou renderers — só pede o que precisa por esta
// interface. Quem implementa (o adapter) traduz para decode/áudio/UI.
class PlaybackHost {
public:
    virtual ~PlaybackHost() = default;

    virtual void onSeek(double t) = 0;
    virtual void onPrefetch() = 0;
    virtual void onMixAudio(double t, bool reseek) = 0;
    virtual void onStartAudio(double t) = 0;
    virtual void onStopAudio() = 0;
    virtual void onStopPlaybackUI() {}
    virtual void onPlayheadMoved(double t) = 0;
    virtual void onStateChanged(bool playing) = 0;

    virtual double audioClockSec() const = 0;
    virtual const Clip* clipAt(double t) const { return nullptr; }

    virtual Project* project() const { return nullptr; }
};