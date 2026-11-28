// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

// Montagem dos argumentos do ffmpeg para um proxy de vídeo. Função pura
// (sem I/O, sem QProcess) para ser testável sem rodar o ffmpeg de verdade.
// Política alinhada com editores profissionais: pipeline GPU completo
// (nvdec + scale_cuda + nvenc) quando disponível, fallback software, e o
// chamador deve rodar o processo com baixa prioridade (nice) para não
// sufocar a UI.

#pragma once

#include <QString>
#include <QStringList>

// hwCodec: "h264_nvenc" (proxy HW) ou vazio (cai no libx264).
// hwPipeline: TRUE exige hwCodec nvenc E escala em GPU (scale_cuda).
//   - TRUE  → -hwaccel cuda (decode GPU) + scale_cuda + nvenc: CPU quase ociosa
//   - FALSE → scale CPU + (nvenc se hwCodec, senão libx264)
// Qualidade espelha o caminho software: CRF/cq 28 — leve o suficiente para
// preview sem inflar o cache.
inline QStringList buildProxyVideoArgs(const QString& srcPath,
                                       const QString& outPath,
                                       const QString& hwCodec,
                                       bool hwPipeline = false) {
    const bool gpu = hwPipeline && hwCodec == QStringLiteral("h264_nvenc");
    QStringList args;
    args << QStringLiteral("-y");
    if (gpu) {
        // Decodificação na GPU (NVDEC) e frames permanecem em superfícies CUDA
        // até o scale_cuda — sem isto o decode+scale sozinhos comem 4–6 cores.
        args << QStringLiteral("-hwaccel") << QStringLiteral("cuda")
             << QStringLiteral("-hwaccel_output_format") << QStringLiteral("cuda");
    }
    args << QStringLiteral("-i") << srcPath;
    if (gpu) {
        // Vírgula dentro de min() precisa de escape no graph do filtro.
        args << QStringLiteral("-vf")
             << QStringLiteral("scale_cuda=min(1920\\,iw):-2");
    } else {
        args << QStringLiteral("-vf")
             << QStringLiteral("scale='min(1920,iw)':-2");
    }
    args << QStringLiteral("-c:v")
         << (hwCodec.isEmpty() ? QStringLiteral("libx264") : hwCodec);
    if (hwCodec == QStringLiteral("h264_nvenc")) {
        // NVENC: -cq == qualidade VBR (0–51, mesmo espírito do CRF 28).
        args << QStringLiteral("-preset") << QStringLiteral("p4")
             << QStringLiteral("-cq") << QStringLiteral("28");
    } else {
        args << QStringLiteral("-preset") << QStringLiteral("veryfast")
             << QStringLiteral("-crf") << QStringLiteral("28");
    }
    args << QStringLiteral("-an")
         << QStringLiteral("-sn")
         << outPath;
    return args;
}
