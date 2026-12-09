// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

// Testes do ProjectExporter::buildCommand nos caminhos de ERRO — determinísticos
// e sem tocar o sistema de arquivos nem rodar o ffmpeg CLI. O caminho "feliz"
// (comando completo) é testado em outro lugar, pois depende de mídia real,
// encoders e renderização Mesa.

#include <QtTest>

#include <cmath>
#include <QFile>
#include <QFileInfo>

#include "colombina/export/ProjectExporter.h"
#include "colombina/export/LainkaRenderer.h"
#include "colombina/render/Transition.h"

class TestExporter : public QObject {
    Q_OBJECT

private slots:
    void emptyOutputPathFails();
    void emptyTimelineFails();
    void textClipDoesNotCrash();
    void transitionMotionDoesNotCrash();
    void audioEnvelopeEvaluatesPerFrame();
    void audioMixSumsWithoutNormalization();
    void audioDuplicateGeometryDeduped();
    void audioEnvelopeBaseAndPanCenter();
    void videoCutWindowRoundsOutward();
    void keyframeBoundaryRoundsOutwardClass();
    void lainkaBakesTextClip();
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

// A2 (H3 do Relatorio-Audio-Paridade.md): os somatórios `amix` do export
// usavam o default normalize=1 (÷inputs), enquanto o preview soma PURO —
// N diferente por faixa/projeto = balanceamento errado (medido no ffmpeg:
// 2 inputs → -24.1 dB no default vs -18.1 dB com normalize=0 — delta 6.0
// dB exato do ÷2). TODOS os amix do grafo (por faixa, final e dry/wet do reverb) precisam
// de normalize=0.
void TestExporter::audioMixSumsWithoutNormalization() {
    Project p;
    p.width = 1920; p.height = 1080; p.fps = 30.0;
    p.addTrack(true);
    p.addTrack(true);
    MediaItem m;
    m.id = QStringLiteral("m1");
    m.filePath = QStringLiteral("/fake/audio.wav");
    m.hasAudio = true;
    m.audioStreams = 1;
    m.duration = 8.0;
    p.media.append(m);

    // Faixa 1: 2 clipes → amix POR FAIXA (inputs=2).
    Clip c1;
    c1.id = QStringLiteral("a1"); c1.mediaId = QStringLiteral("m1");
    c1.pos = 0.0; c1.dur = 1.0; c1.in = 0.0;
    Clip c2;
    c2.id = QStringLiteral("a2"); c2.mediaId = QStringLiteral("m1");
    c2.pos = 1.0; c2.dur = 1.0; c2.in = 0.0;
    p.audioTracks[0].clips.append(c1);
    p.audioTracks[0].clips.append(c2);
    // Faixa 2: 1 clipe → amix FINAL entre as 2 faixas. Janela FORA da
    // geometria de a1/a2 — senão o dedupe do A4 (correto) o descarta e só
    // sobra1 amix (foi exatamente o que o teste pegou na primeira rodada).
    Clip c3;
    c3.id = QStringLiteral("a3"); c3.mediaId = QStringLiteral("m1");
    c3.pos = 3.0; c3.dur = 1.0; c3.in = 0.0;
    p.audioTracks[1].clips.append(c3);

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.wav");
    s.format = ExportSettings::WAV;
    s.width = 1920; s.height = 1080; s.fps = 30;
    QString error;
    const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));

    const QString all = cmd.join(QLatin1Char(' '));
    QVERIFY2(all.contains(QStringLiteral("amix=")),
             qPrintable(QStringLiteral("sem amix: %1").arg(all)));
    // Cada ocorrência de amix= deve declarar normalize=0 antes do '['.
    int from = 0;
    int mixes = 0;
    for (;;) {
        const int i = all.indexOf(QStringLiteral("amix="), from);
        if (i < 0) break;
        const int br = all.indexOf(QLatin1Char('['), i);
        QVERIFY2(br > i, qPrintable(QStringLiteral("amix sem label: %1").arg(all)));
        const QString seg = all.mid(i, br - i);
        QVERIFY2(seg.contains(QStringLiteral("normalize=0")),
                 qPrintable(QStringLiteral("amix sem normalize=0: %1").arg(seg)));
        from = br;
        ++mixes;
    }
    QVERIFY2(mixes >= 2,
             qPrintable(QStringLiteral("esperava por-faixa + final: %1").arg(all)));
}

// A4 (H4): o preview descarta duplicatas de mídia sobreposta por GEOMETRIA
// (AudioMixer.h:162-182 — mesmo arquivo+stream, janelas que se interceptam,
// vence o menor id); o export somava tudo (+6 dB e eco). Regras:
//  - cópia totalmente coberta → SEM input e SEM cadeia;
//  - cópia parcialmente coberta → sobrevive só fora da janela da vencedora
//    (gate between(t,…) na cadeia);
//  - uso não sobreposto da mesma mídia → intocado.
void TestExporter::audioDuplicateGeometryDeduped() {
    Project p;
    p.width = 1920; p.height = 1080; p.fps = 30.0;
    p.addTrack(true);
    p.addTrack(true);
    MediaItem m;
    m.id = QStringLiteral("m1");
    m.filePath = QStringLiteral("/fake/audio.wav");
    m.hasAudio = true;
    m.audioStreams = 1;
    m.duration = 10.0;
    p.media.append(m);

    const auto clip = [](const char* id, double pos, double dur, double vol) {
        Clip c;
        c.id = QString::fromLatin1(id);
        c.mediaId = QStringLiteral("m1");
        c.pos = pos; c.dur = dur; c.in = 0.0;
        c.volume = vol;
        return c;
    };
    // a1 [0,2] vence b1 [1,3] (menor id) → b1 janela parcial [2,3).
    p.audioTracks[0].clips.append(clip("a1", 0.0, 2.0, 0.666));
    p.audioTracks[1].clips.append(clip("b1", 1.0, 2.0, 0.555));
    // c1 sem sobreposição → intocado.
    p.audioTracks[1].clips.append(clip("c1", 4.0, 1.0, 0.444));
    // d1 [6,8] vs e1 [6,8] (duplicata exata) → e1 descartada.
    p.audioTracks[0].clips.append(clip("d1", 6.0, 2.0, 0.333));
    p.audioTracks[1].clips.append(clip("e1", 6.0, 2.0, 0.222));

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.wav");
    s.format = ExportSettings::WAV;
    s.width = 1920; s.height = 1080; s.fps = 30;
    QString error;
    const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));
    const QString all = cmd.join(QLatin1Char(' '));

    // e1 descartada:4 inputs (a1, b1, c1, d1) e o volume 0.222 não aparece.
    QCOMPARE(all.count(QStringLiteral("/fake/audio.wav")), 4);
    QVERIFY2(!all.contains(QStringLiteral("0.222")),
             qPrintable(QStringLiteral("duplicata exata sobreviveu: %1").arg(all)));
    QVERIFY2(!all.contains(QStringLiteral("0.333")) == false,
             qPrintable(QStringLiteral("vencedora d1 sumiu: %1").arg(all)));
    // b1 parcial: volume dela presente + gate da janela restante [2,3).
    QVERIFY2(all.contains(QStringLiteral("0.555")),
             qPrintable(QStringLiteral("b1 sumiu: %1").arg(all)));
    QVERIFY2(all.contains(QStringLiteral("between(t,2.000,3.000)")),
             qPrintable(QStringLiteral("sem gate da janela parcial: %1").arg(all)));
    QVERIFY2(all.contains(QStringLiteral("0.666"))
                 && all.contains(QStringLiteral("0.444")),
             qPrintable(QStringLiteral("clipe não relacionado sumiu: %1").arg(all)));
}

// A5 (H6, divergências #22 e #6 do relatório) + correção de regressão:
// (1) antes do 1º keyframe o preview devolve o valor BASE (kfValue:
//     `t < first → base`) e o export segurava o valor do 1º key desde o
//     início — kfExpr é compartilhado com vídeo/máscaras;
// (2) pan com envelope no centro precisava dar ganho 1.0 como no preview
//     (AudioMixer.h:570-576 |p| ≤ 1e-3 → unity), senão −3 dB;
// (3) a fronteira do 1º key é arredondada PRA FORA (piso no `lt`, teto no
//     `lte`): com num() de 3 casas o lt arredondava pra cima e o primeiro
//     FRAME da animação caía no ramo da base → "resetado" por 1 frame.
//     Key em 2/30 = 0,06666…: piso = 0.066, teto = 0.067.
void TestExporter::audioEnvelopeBaseAndPanCenter() {
    Project p;
    p.width = 1920; p.height = 1080; p.fps = 30.0;
    p.addTrack(true);
    MediaItem m;
    m.id = QStringLiteral("m1");
    m.filePath = QStringLiteral("/fake/audio.wav");
    m.hasAudio = true;
    m.audioStreams = 1;
    m.duration = 8.0;
    p.media.append(m);

    Clip c;
    c.id = QStringLiteral("a1");
    c.mediaId = QStringLiteral("m1");
    c.pos = 0.0; c.dur = 4.0; c.in = 0.0;
    c.kfVolume = {{2.0 / 30.0, 0.0}}; // key no frame2 (2/30): base antes dele
    p.audioTracks[0].clips.append(c);
    // Pan: base 0.0 (centro) até t=5 → o aeval tem de dar unity lá.
    p.audioTracks[0].kfPan = {{5.0, -1.0}};

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.wav");
    s.format = ExportSettings::WAV;
    s.width = 1920; s.height = 1080; s.fps = 30;
    QString error;
    const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));
    const QString all = cmd.join(QLatin1Char(' '));

    // (1) base antes do 1º key COM PISO: lt(t,0.066) — o frame 0,0667 não
    // pode cair no ramo da base (seria "resetado" por 1 frame).
    QVERIFY2(all.contains(QStringLiteral("if(lt(t,0.066),1.000,")),
             qPrintable(QStringLiteral("fronteira sem piso: %1").arg(all)));
    QVERIFY2(all.contains(QStringLiteral("if(lte(t,0.067),")),
             qPrintable(QStringLiteral("ramo V0 sem teto: %1").arg(all)));
    QVERIFY2(!all.contains(QStringLiteral("if(lt(t,0.067),")),
             qPrintable(QStringLiteral("lt arredondado pra cima (bug): %1").arg(all)));
    // (2) pan com envelope: caso de centro (unity) presente no aeval.
    QVERIFY2(all.contains(QStringLiteral("aeval='val(0)*")),
             qPrintable(QStringLiteral("sem aeval de pan: %1").arg(all)));
    QVERIFY2(all.contains(QStringLiteral("0.001),1,sqrt")),
             qPrintable(QStringLiteral("sem caso de centro do pan: %1").arg(all)));
}

// S1 (Relatorio-Export-Sintomas.md): `num()` de 3 casas arredondava pra
// CIMA na fronteira do corte → o enable do clipe de entrada abria depois do
// frame do corte e o de saída estava em EOF → 1 frame preto (eof_action=pass
// sobre o fundo). Janelas arredondadas PRA FORA: piso no início, teto no fim.
// Corte em 2/30 = 0,06666…: num() daria "between(t,0.067," (bugado);
// numFloor3 dá "between(t,0.066," (cobre o frame 0,0667).
void TestExporter::videoCutWindowRoundsOutward() {
    Project p;
    p.width = 1920; p.height = 1080; p.fps = 30.0;
    p.addTrack(false);
    MediaItem m;
    m.id = QStringLiteral("m1");
    m.filePath = QStringLiteral("/fake/v.mp4");
    m.hasVideo = true;
    m.width = 1920; m.height = 1080; m.fps = 30.0;
    m.duration = 4.0;
    p.media.append(m);

    Clip a;
    a.id = QStringLiteral("v1");
    a.mediaId = QStringLiteral("m1");
    a.pos = 0.0; a.dur = 2.0 / 30.0; a.in = 0.0; // dura2 frames @30fps
    Clip b;
    b.id = QStringLiteral("v2");
    b.mediaId = QStringLiteral("m1");
    b.pos = 2.0 / 30.0; b.dur = 1.0; b.in = 0.0; // corte exato no frame2
    p.videoTracks[0].clips.append(a);
    p.videoTracks[0].clips.append(b);

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.mp4");
    s.width = 1920; s.height = 1080; s.fps = 30;
    QString error;
    const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));
    const QString all = cmd.join(QLatin1Char(' '));

    // Início com PISO: 0,06666… → 0.066 (num() daria 0.067 = frame preto).
    QVERIFY2(all.contains(QStringLiteral("between(t,0.066,")),
             qPrintable(QStringLiteral("janela sem piso (bug S1): %1").arg(all)));
    QVERIFY2(!all.contains(QStringLiteral("between(t,0.067,")),
             qPrintable(QStringLiteral("início arredondado pra cima: %1").arg(all)));
    // Fim com TETO: ceil3(0,06666…) = 0.067.
    QVERIFY2(all.contains(QStringLiteral("between(t,0.000,0.067)")),
             qPrintable(QStringLiteral("fim sem teto: %1").arg(all)));
}

// Cobertura de CLASSE do bug de fronteira de keyframe (regressão do A5b):
// para o1º key em QUALQUER posição de frame (n≡0,1,2 mod 3 em 30 fps), o
// ramo "antes do 1º key" (`lt`) precisa usar o PISO e o ramo V0 (`lte`) o
// TETO — nunca o contrário (lt com teto = primeiro frame da animação
// "resetado"). Este teste é a rede: se alguém mexer no kfExpr e voltar a
// arredondar pra dentro, ele vermelha aqui.
void TestExporter::keyframeBoundaryRoundsOutwardClass() {
    Project p;
    p.width = 1920; p.height = 1080; p.fps = 30.0;
    p.addTrack(true);
    MediaItem m;
    m.id = QStringLiteral("m1");
    m.filePath = QStringLiteral("/fake/audio.wav");
    m.hasAudio = true;
    m.audioStreams = 1;
    m.duration = 8.0;
    p.media.append(m);

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.wav");
    s.format = ExportSettings::WAV;
    s.width = 1920; s.height = 1080; s.fps = 30;

    for (int n = 1; n <= 5; ++n) { // cobre n≡0,1,2 mod 3 (0,100 / 0,033 / 0,066)
        p.audioTracks[0].clips.clear();
        Clip c;
        c.id = QStringLiteral("a1");
        c.mediaId = QStringLiteral("m1");
        c.pos = 0.0; c.dur = 4.0; c.in = 0.0;
        c.kfVolume = {{n / 30.0, 0.5}};
        p.audioTracks[0].clips.append(c);

        QString error;
        const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
        QVERIFY2(!cmd.isEmpty(), qPrintable(error));
        const QString all = cmd.join(QLatin1Char(' '));

        const double t = n / 30.0;
        const QString fl = QString::number(std::floor(t * 1000.0) / 1000.0, 'f', 3);
        const QString ce = QString::number(std::ceil(t * 1000.0 - 1e-9) / 1000.0, 'f', 3);
        QVERIFY2(all.contains(QStringLiteral("if(lt(t,%1),").arg(fl)),
                 qPrintable(QStringLiteral("n=%1: lt sem piso (esperado %2): %3")
                                .arg(n).arg(fl).arg(all)));
        QVERIFY2(all.contains(QStringLiteral("if(lte(t,%1),").arg(ce)),
                 qPrintable(QStringLiteral("n=%1: lte sem teto (esperado %2): %3")
                                .arg(n).arg(ce).arg(all)));
        if (fl != ce)
            QVERIFY2(!all.contains(QStringLiteral("if(lt(t,%1),").arg(ce)),
                     qPrintable(QStringLiteral("n=%1: lt com teto (bug de regressão): %2")
                                    .arg(n).arg(all)));
    }
}

// L6 (Relatorio-Texto-Lainka.md): o pré-render LAINKA morria para clipes de
// TEXTO ("Mídia %1 não encontrada" — isText não tem mediaId) e o texto caía
// no fallback parcial de7 filtros ffmpeg (faltavam warp/dust/scratch/onion…).
// Agora a fonte é o PNG do texto (estático, canvas do projeto) e o MESMO
// lainkaApplyFx dos clips de vídeo roda em cima — bake completo.
void TestExporter::lainkaBakesTextClip() {
    Project p;
    p.width = 1920; p.height = 1080; p.fps = 30.0;
    p.addTrack(false);
    Clip c;
    c.id = QStringLiteral("t1");
    c.isText = true;
    c.pos = 0.0; c.dur = 0.5; c.in = 0.0;
    c.text.text = QStringLiteral("LAINKA");
    c.lainkaEnabled = true;
    p.videoTracks[0].clips.append(c);

    QString error;
    const QString out = LainkaRenderer::renderClip(p, QStringLiteral("t1"), 30,
                                                   nullptr, &error);
    QVERIFY2(!out.isEmpty(), qPrintable(error));
    QVERIFY2(QFileInfo::exists(out), qPrintable(out));
    QFile::remove(out);
}

// QTEST_MAIN (QGuiApplication) e não APPLESS: buildCommand de um clipe de
// texto chama textrender::layout() → QFontMetricsF → QFontDatabase, que com
// Qt 6.4+ chama qFatal("Must construct a QGuiApplication...") quando só há
// QCoreApplication — o teste morria em execução e deixava o CI vermelho.
// Headless: o CI exporta QT_QPA_PLATFORM=offscreen no passo do ctest.
QTEST_MAIN(TestExporter)
#include "tst_exporter.moc"
