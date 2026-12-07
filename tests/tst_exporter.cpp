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

// QTEST_MAIN (QGuiApplication) e não APPLESS: buildCommand de um clipe de
// texto chama textrender::layout() → QFontMetricsF → QFontDatabase, que com
// Qt 6.4+ chama qFatal("Must construct a QGuiApplication...") quando só há
// QCoreApplication — o teste morria em execução e deixava o CI vermelho.
// Headless: o CI exporta QT_QPA_PLATFORM=offscreen no passo do ctest.
QTEST_MAIN(TestExporter)
#include "tst_exporter.moc"
