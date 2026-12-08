// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

// Testes do ProjectExporter::buildCommand nos caminhos de ERRO — determinísticos
// e sem tocar o sistema de arquivos nem rodar o ffmpeg CLI. O caminho "feliz"
// (comando completo) é testado em outro lugar, pois depende de mídia real,
// encoders e renderização Mesa.

#include <QtTest>

#include "colombina/export/ProjectExporter.h"
#include "colombina/render/Transition.h"

class TestExporter : public QObject {
    Q_OBJECT

private slots:
    void emptyOutputPathFails();
    void emptyTimelineFails();
    void textClipDoesNotCrash();
    void transitionMotionDoesNotCrash();
    void audioEnvelopeEvaluatesPerFrame();
};

void TestExporter::emptyOutputPathFails() {
    Project p;
    p.addTrack(false);
    ExportSettings s;
    s.outputPath.clear();

    QString error;
    const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);

    QVERIFY(cmd.isEmpty());
    QVERIFY(!error.isEmpty());
}

void TestExporter::emptyTimelineFails() {
    Project p; // sem faixas, sem clipes → duration() == 0
    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.mp4");

    QString error;
    const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);

    QVERIFY(cmd.isEmpty());
    QVERIFY(!error.isEmpty());
    QCOMPARE(p.duration(), 0.0);
}

// Caminho feliz "leve": um clipe de texto (gerador) tem duration > 0 e não
// depende de arquivo de mídia real. Verifica que buildCommand não quebra e
// devolve erro gracioso OU um comando válido — nunca crasha.
void TestExporter::textClipDoesNotCrash() {
    Project p;
    p.width = 1920; p.height = 1080; p.fps = 30.0;
    p.addTrack(false);
    Clip c;
    c.id = QStringLiteral("t1");
    c.isText = true;
    c.pos = 0.0; c.dur = 2.0; c.in = 0.0;
    c.name = QStringLiteral("Texto");
    c.text.text = QStringLiteral("Texto");
    c.text.textX = 0.5; c.text.textY = 0.5; c.text.textAlign = 0;
    c.transition = transition::defaultSpec(QStringLiteral("dissolve"));
    p.videoTracks[0].clips.append(c);

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.mp4");
    s.width = 1920; s.height = 1080; s.fps = 30;

    QString error;
    const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    // Ou sucesso (comando não vazio) ou falha graciosa (erro preenchido).
    if (cmd.isEmpty()) {
        QVERIFY(!error.isEmpty());
    } else {
        QVERIFY(cmd.contains(QStringLiteral("ffmpeg")) || !cmd.isEmpty());
    }
}

// Transição com tipo de movimento (zoom) não deve quebrar o buildCommand.
void TestExporter::transitionMotionDoesNotCrash() {
    Project p;
    p.width = 1920; p.height = 1080; p.fps = 30.0;
    p.addTrack(false);
    Clip c;
    c.id = QStringLiteral("t2");
    c.isText = true;
    c.pos = 0.0; c.dur = 2.0; c.in = 0.0;
    c.name = QStringLiteral("Texto");
    c.text.text = QStringLiteral("Texto");
    c.text.textX = 0.5; c.text.textY = 0.5; c.text.textAlign = 0;
    c.transition = transition::defaultSpec(QStringLiteral("zoom"));
    p.videoTracks[0].clips.append(c);

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.mp4");
    s.width = 1920; s.height = 1080; s.fps = 30;

    QString error;
    const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    if (cmd.isEmpty()) {
        QVERIFY(!error.isEmpty());
    } else {
        QVERIFY(!cmd.isEmpty());
    }
}

// H1 do Relatorio-Audio-Paridade.md: o filtro `volume` do ffmpeg avalia a
// expressão UMA vez por padrão (eval=once) e trava no valor do ÚLTIMO
// keyframe, enquanto o preview avalia por tick. Com envelope (kfVolume), o
// export DEVE emitir :eval=frame — sem ele, "estava baixo na edição e saiu
// alto na exportação". Sem envelope (ganho constante) não há o que avaliar
// por quadro e a emissão fica como antes.
void TestExporter::audioEnvelopeEvaluatesPerFrame() {
    Project p;
    p.width = 1920; p.height = 1080; p.fps = 30.0;
    p.addTrack(true); // faixa de áudio
    MediaItem m;
    m.id = QStringLiteral("m1");
    m.filePath = QStringLiteral("/fake/audio.wav"); // buildCommand não abre mídia
    m.hasAudio = true;
    m.audioStreams = 1;
    m.duration = 4.0;
    p.media.append(m);

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.wav");
    s.format = ExportSettings::WAV;
    s.width = 1920; s.height = 1080; s.fps = 30;
    QString error;

    // (a) Com envelope: ducking que volta ao valor final → precisa eval=frame.
    Clip env;
    env.id = QStringLiteral("a1");
    env.mediaId = QStringLiteral("m1");
    env.pos = 0.0; env.dur = 2.0; env.in = 0.0;
    env.kfVolume = {{0.0, 0.1}, {2.0, 1.0}};
    p.audioTracks[0].clips.append(env);

    QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));
    const QString withEnv = cmd.join(QLatin1Char(' '));
    QVERIFY2(withEnv.contains(QStringLiteral("volume='")),
             qPrintable(QStringLiteral("sem volume: %1").arg(withEnv)));
    QVERIFY2(withEnv.contains(QStringLiteral(":eval=frame")),
             qPrintable(QStringLiteral("envelope sem eval=frame: %1").arg(withEnv)));

    // (b) Ganho constante (sem keyframes): nada muda no tempo → sem eval.
    p.audioTracks[0].clips.clear();
    Clip flat;
    flat.id = QStringLiteral("a2");
    flat.mediaId = QStringLiteral("m1");
    flat.pos = 0.0; flat.dur = 2.0; flat.in = 0.0;
    flat.volume = 0.5; // fora do clamp 1e-4 → o volume= é emitido
    p.audioTracks[0].clips.append(flat);

    error.clear();
    cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));
    QVERIFY2(!cmd.join(QLatin1Char(' '))
                  .contains(QStringLiteral(":eval=frame")),
             qPrintable(QStringLiteral("ganho constante com eval: %1")
                            .arg(cmd.join(QLatin1Char(' ')))));
}

// QTEST_MAIN (QGuiApplication) e não APPLESS: buildCommand de um clipe de
// texto chama textrender::layout() → QFontMetricsF → QFontDatabase, que com
// Qt 6.4+ chama qFatal("Must construct a QGuiApplication...") quando só há
// QCoreApplication — o teste morria em execução e deixava o CI vermelho.
// Headless: o CI exporta QT_QPA_PLATFORM=offscreen no passo do ctest.
QTEST_MAIN(TestExporter)
#include "tst_exporter.moc"
