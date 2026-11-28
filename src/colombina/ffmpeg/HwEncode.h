// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

// Detector (com cache por sessão) dos encoders H.264 por hardware do ffmpeg do
// sistema. Prioridade: NVENC (NVIDIA → qualquer SO) → VAAPI (Linux/Intel/AMD).
// Devolve "" quando nenhum existe (aí o chamador usa o libx264 normalmente).
// Compartilhado entre o exportador e o ProxyManager — o proxy só aceita
// NVENC (VAAPI exige hwupload e é fácil de quebrar fora do export).

#pragma once

#include <QProcess>
#include <QString>

inline QString detectHwEncoder() {
    static QString cached = [] {
        QProcess p;
        p.start(QStringLiteral("ffmpeg"), QStringList() << QStringLiteral("-encoders"));
        if (!p.waitForFinished(8000)) return QString();
        const QString out = QString::fromUtf8(p.readAllStandardOutput());
        if (out.contains(QStringLiteral("h264_nvenc")))
            return QStringLiteral("h264_nvenc");
        if (out.contains(QStringLiteral("h264_vaapi")))
            return QStringLiteral("h264_vaapi");
        return QString();
    }();
    return cached;
}

// Encoder de hardware aceito para PROXY de vídeo. Só NVENC: VAAPI precisaria
// de hwupload/formato VA-API no filtro e quebra fácil com drivers variados.
inline QString detectProxyHwEncoder() {
    const QString e = detectHwEncoder();
    return (e == QStringLiteral("h264_nvenc")) ? e : QString();
}

// scale_cuda presente no ffmpeg do sistema? Sem ele o decode pode ir p/ GPU
// mas o resize volta p/ CPU (e o -hwaccel_output_format cuda falha no scale
// genérico). Cache por sessão, mesmo padrão do detectHwEncoder.
inline bool detectCudaScale() {
    static const bool ok = [] {
        QProcess p;
        p.start(QStringLiteral("ffmpeg"),
                QStringList() << QStringLiteral("-hide_banner")
                              << QStringLiteral("-filters"));
        if (!p.waitForFinished(8000)) return false;
        return QString::fromUtf8(p.readAllStandardOutput())
            .contains(QStringLiteral("scale_cuda"));
    }();
    return ok;
}

// Pipeline GPU completo p/ proxy: NVENC + scale_cuda (decode CUDA implícito
// em buildProxyVideoArgs com hwPipeline=true).
inline bool detectProxyGpuPipeline() {
    return !detectProxyHwEncoder().isEmpty() && detectCudaScale();
}
