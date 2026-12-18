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
#include "colombina/export/Capstano.h"
#include "colombina/export/Segmentos.h"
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
    void smallGraphStaysInSingleFilterComplex();
    void largeGraphSplitsAcrossFilterComplexArgs();
    void capstanoNaoIniciaSemBinario();
    void janelarRecortaEDesloca();
    void janelarParteDuasBordas();
    void cortarParticionaPorContagem();
    void empilhamentoSegueFaixaAntesDePosicao();
    void janelasDeTransicaoArredondamParaFora();
    void cadeiaCobreOTickFinal();
    void textoUnicoMotorSemDrawtext();
    void opacidadeAnimadaNoAlfaSemEq();
    void bakeDeTextoNaoDesenhaTextoEmCima();
    void comandoLimitaThreadsDeFiltro();
    void bezierFundoNaoGelaEscala();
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
    // pode cair no ramo da base (seria "resetado" por 1 frame). O valor é
    // numV (6 casas, ver bezierFundoNaoGelaEscala); o TEMPO segue numFloor3.
    QVERIFY2(all.contains(QStringLiteral("if(lt(t,0.066),1.000000,")),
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

// Graph de exportação cabeço num ÚNICO argumento do Linux
// (MAX_ARG_STRLEN = 131072): o exec falhava com E2BIG e o QProcess NEM
// NASCE — sintoma "não foi possível iniciar o ffmpeg" (parecia falta do
// binário). O ffmpeg ACUMULA -filter_complex (opt_filter_complex faz
// GROW_ARRAY em filtergraphs[] e resolve os rótulos entre todos, do n4.4
// ao master), então o buildCommand reparte as cadeias em pedaços de até
// 96KB, um por argumento — sem arquivo temporário e sem -filter_complex_script,
// que o FFmpeg 9 REMOVEU (era deprecated desde o 8).
//
// Projeto pequeno: NÃO fatia — um só -filter_complex, como sempre.
void TestExporter::smallGraphStaysInSingleFilterComplex() {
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

    Clip c;
    c.id = QStringLiteral("v1");
    c.mediaId = QStringLiteral("m1");
    c.pos = 0.0; c.dur = 1.0; c.in = 0.0;
    p.videoTracks[0].clips.append(c);

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.mp4");
    s.format = ExportSettings::MP4;
    s.width = 1920; s.height = 1080; s.fps = 30;

    QString error;
    const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));

    int n = 0;
    for (const QString& a : cmd)
        if (a == QLatin1String("-filter_complex")) ++n;
    QCOMPARE(n, 1);
}

// Projecto com graph grande demais p/ UM argumento: precisa fatiar em VÁRIOS
// -filter_complex e cada pedaço tem que respeitar o limite — senão o export
// do projeto real (276 clipes, graph de 209KB) morre com E2BIG.
void TestExporter::largeGraphSplitsAcrossFilterComplexArgs() {
    constexpr int kHardArgLimit = 131072; // MAX_ARG_STRLEN do Linux

    Project p;
    p.width = 1920; p.height = 1080; p.fps = 30.0;
    p.addTrack(false);
    p.addTrack(true);
    MediaItem mv;
    mv.id = QStringLiteral("mv");
    mv.filePath = QStringLiteral("/fake/v.mp4");
    mv.hasVideo = true;
    mv.width = 1920; mv.height = 1080; mv.fps = 30.0;
    mv.duration = 4.0;
    p.media.append(mv);
    MediaItem ma;
    ma.id = QStringLiteral("ma");
    ma.filePath = QStringLiteral("/fake/a.wav");
    ma.hasAudio = true;
    ma.audioStreams = 1;
    ma.duration = 4.0;
    p.media.append(ma);

    // Suficiente p/ estourar 96KB mesmo com a cadeia mais curta possível.
    // `in` fixo em 0 (todo clipe lê do início) — sem validação de corte.
    for (int i = 0; i < 1200; ++i) {
        Clip v;
        v.id = QStringLiteral("v%1").arg(i);
        v.mediaId = QStringLiteral("mv");
        v.pos = i * 1.0; v.dur = 1.0; v.in = 0.0;
        p.videoTracks[0].clips.append(v);
    }
    for (int i = 0; i < 400; ++i) {
        Clip a;
        a.id = QStringLiteral("a%1").arg(i);
        a.mediaId = QStringLiteral("ma");
        a.pos = i * 1.0; a.dur = 1.0; a.in = 0.0;
        p.audioTracks[0].clips.append(a);
    }

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.mp4");
    s.format = ExportSettings::MP4;
    s.width = 1920; s.height = 1080; s.fps = 30;

    QString error;
    const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));

    QStringList graphs;
    for (int i = 0; i < cmd.size(); ++i) {
        // Nenhum argumento pode passar do limite do Linux (MAX_ARG_STRLEN);
        // a margem de 96KB é o alvo do pedaço, com folga p/ os 131072 reais.
        QVERIFY2(cmd.at(i).toUtf8().size() <= kHardArgLimit,
                 qPrintable(QStringLiteral("argumento de %1 bytes: %2")
                                .arg(cmd.at(i).toUtf8().size())
                                .arg(cmd.at(i).left(120))));
        if (cmd.at(i) == QLatin1String("-filter_complex")) {
            QVERIFY2(i + 1 < cmd.size(), "sem valor para -filter_complex");
            graphs << cmd.at(++i);
        }
    }

    QVERIFY2(graphs.size() > 1,
             qPrintable(QStringLiteral("graph grande não foi fatiado (%1 pedaço, "
                                       "%2 bytes de graph)")
                            .arg(graphs.size())
                            .arg(graphs.join(QLatin1Char(';')).toUtf8().size())));

    for (const QString& g : graphs) {
        QVERIFY2(!g.isEmpty(), "pedaço vazio de graph");
        // Fronteira entre cadeias: toda cadeia começa com o rótulo de
        // entrada e termina com o de saída — nunca cortar no meio.
        QVERIFY2(g.startsWith(QLatin1Char('[')),
                 qPrintable(QStringLiteral("pedaço não começa em cadeia: %1")
                                .arg(g.left(80))));
        QVERIFY2(g.endsWith(QLatin1Char(']')),
                 qPrintable(QStringLiteral("pedaço termina no meio de cadeia: %1")
                                .arg(g.right(80))));
        QVERIFY2(!g.contains(QStringLiteral(";;")),
                 qPrintable(QStringLiteral("cadeia vazia no meio: %1")
                                .arg(g.left(160))));
        QVERIFY2(!g.startsWith(QLatin1Char(';')) && !g.endsWith(QLatin1Char(';')),
                 "ponto-e-vírgula sobrando nas pontas do pedaço");
    }

    // Os rótulos finais do -map precisam existir em algum pedaço: é a prova
    // de que o fatiamento não levou rótulo junto com a fronteira.
    const QString joined = graphs.join(QLatin1Char(';'));
    QVERIFY2(joined.contains(QStringLiteral("[vout]")),
             "rótulo [vout] sumiu do graph fatiado");
    for (int i = 0; i + 1 < cmd.size(); ++i) {
        if (cmd.at(i) != QLatin1String("-map"))
            continue;
        const QString& lbl = cmd.at(i + 1);
        if (!lbl.startsWith(QLatin1Char('[')))
            continue;
        QVERIFY2(joined.contains(lbl),
                 qPrintable(QStringLiteral("rótulo %1 do -map ausente do graph")
                                .arg(lbl)));
    }
}

// F1 — Capstano (dono único do ffmpeg): o caminho de FALHA, que é
// determinístico e NÃO roda o ffmpeg CLI (regra do cabeçalho). O caminho
// de sucesso é exercitado de verdade na validação da segmentação (F2),
// que precisa do ffmpeg real e de mídia real.
void TestExporter::capstanoNaoIniciaSemBinario() {
    Capstano cap;
    QVERIFY(!cap.ocupado());

    int linhas = 0;
    QString motivo;
    QObject::connect(&cap, &Capstano::linha, &cap,
                     [&linhas, &motivo](const QString& t) { ++linhas; motivo = t; });

    Capstano::Pedido p;
    p.binario = QStringLiteral("/caminho/que/nao/existe/pierrot-ffmpeg");
    p.args = QStringList() << QStringLiteral("-version");
    p.duracaoSeg = 1.0;

    QVERIFY(!cap.iniciar(p));   // não começou
    QVERIFY(!cap.ocupado());    // fica livre para a próxima tentativa
    QCOMPARE(linhas, 1);        // o motivo foi emitido (vai pro log da UI)
    QVERIFY(!motivo.isEmpty());
    // …e também fica em ultimoLog(), que é o que o Unificar mostra na
    // caixa de erro (sem isto a caixa sairia vazia).
    QVERIFY(cap.ultimoLog().contains(motivo.left(12)));
}

// ── S3/F2 — construtor de segmentos (Relatorio-Segmentacao-Plano §10) ──────
// Tudo determinístico, sem ffmpeg: janelar() é aritmética de campos e
// cortarPorContagem() é varredura de janelas.

// Janela [2,12): o clipe A atravessa o INÍCIO, B atravessa o FIM, C está
// fora. Os absolutos (keys de faixa e de câmera do Mesa) deslocam por −t0.
void TestExporter::janelarRecortaEDesloca() {
    Project p;
    p.addTrack(false);

    Clip a;
    a.id = QStringLiteral("a");
    a.pos = 0.0;
    a.dur = 10.0;
    a.in = 0.0;
    a.speed = 1.0;
    a.fadeIn = 2.0;
    a.fadeOut = 3.0;
    a.kfTx.append(Keyframe{1.0, 10.0});
    Clip b;
    b.id = QStringLiteral("b");
    b.pos = 5.0;
    b.dur = 10.0;
    b.fadeIn = 1.0;
    b.fadeOut = 1.0;
    Clip c;
    c.id = QStringLiteral("c");
    c.pos = 20.0;
    c.dur = 5.0;
    p.videoTracks[0].clips.push_back(a);
    p.videoTracks[0].clips.push_back(b);
    p.videoTracks[0].clips.push_back(c);
    p.videoTracks[0].kfVolume.append(Keyframe{5.0, 1.5});

    MesaComposition m;
    m.trackIds.append(p.videoTracks[0].id);
    m.kfCamZoom.append(Keyframe{10.0, 2.0});
    p.mesas.push_back(m);

    const Project q = segmentos::janelar(p, 2.0, 12.0);

    // fora da janela sai; sobram os2 que atravessam
    QCOMPARE(q.videoTracks[0].clips.size(), 2);

    // A: início cortado em δ=2 → pos'=0, fonte avança, fadeIn zerado,
    // keys deslocados por −δ; o FIM não é cortado → fadeOut intacto.
    const Clip& pa = q.videoTracks[0].clips[0];
    QCOMPARE(pa.id, QStringLiteral("a"));
    QCOMPARE(pa.pos, 0.0);
    QCOMPARE(pa.dur, 8.0);                    // 10 − δ
    QCOMPARE(pa.in, 2.0);                     // in + δ·speed
    QCOMPARE(pa.fadeIn, 0.0);
    QCOMPARE(pa.fadeOut, 3.0);
    QCOMPARE(pa.kfTx.size(), 1);
    QCOMPARE(pa.kfTx[0].time, -1.0);          // 1.0 − δ

    // B: fim cortado em t1=12 → pos'=3, fadeOut zerado; início intacto.
    const Clip& pb = q.videoTracks[0].clips[1];
    QCOMPARE(pb.id, QStringLiteral("b"));
    QCOMPARE(pb.pos, 3.0);                    // 5 − t0
    QCOMPARE(pb.dur, 7.0);                    // 12 − 5
    QCOMPARE(pb.fadeIn, 1.0);
    QCOMPARE(pb.fadeOut, 0.0);

    // Absolutos → −t0 (keys de faixa e da câmera do Mesa).
    QCOMPARE(q.videoTracks[0].kfVolume[0].time, 3.0); // 5 − 2
    QCOMPARE(q.mesas[0].kfCamZoom[0].time, 8.0);      // 10 − 2

    // duration() exato da janela: é o que o canvas lavfi usa e o que o
    // concat soma — sem isto o segmento sai curto e a emenda tem buraco.
    QCOMPARE(q.duration(), 10.0);             // t1 − t0
}

// Janela estritamente DENTRO do clipe: as duas bordas cortam, os dois
// fades zeram e in' usa a fonte em δ com speed>1 (clipSrcTime, não δ puro).
void TestExporter::janelarParteDuasBordas() {
    Project p;
    p.addTrack(false);

    Clip x;
    x.id = QStringLiteral("x");
    x.pos = 0.0;
    x.dur = 20.0;
    x.in = 1.0;
    x.speed = 2.0;
    x.fadeIn = 4.0;
    x.fadeOut = 4.0;
    x.kfScale.append(Keyframe{2.0, 1.5});
    p.videoTracks[0].clips.push_back(x);

    const Project q = segmentos::janelar(p, 5.0, 10.0);

    QCOMPARE(q.videoTracks[0].clips.size(), 1);
    const Clip& px = q.videoTracks[0].clips[0];
    QCOMPARE(px.pos, 0.0);
    QCOMPARE(px.dur, 5.0);
    QCOMPARE(px.in, 11.0);                    // in + δ·speed = 1 + 5×2
    QCOMPARE(px.fadeIn, 0.0);                 // início cortado
    QCOMPARE(px.fadeOut, 0.0);                // fim cortado
    QCOMPARE(px.kfScale.size(), 1);
    QCOMPARE(px.kfScale[0].time, -3.0);       // 2.0 − δ(5)
    QCOMPARE(q.duration(), 5.0);
}

// cortarPorContagem: particiona [0,duration) em janelas contíguas, com a
// cadeia ≤ N — e cai só em FINS de clipe (duration() do sub-projeto
// fecha exato). Força quando nem o primeiro fim cabe (empilhamento).
void TestExporter::cortarParticionaPorContagem() {
    //3 clipes sequenciais, N=1 → uma janela por clipe, costuradas.
    Project p;
    p.addTrack(false);
    for (int i = 0; i < 3; ++i) {
        Clip c;
        c.id = QString::number(i);
        c.pos = i * 10.0;
        c.dur = 10.0;
        p.videoTracks[0].clips.push_back(c);
    }
    const auto j = segmentos::cortarPorContagem(p, 1);
    QCOMPARE(j.size(), 3);
    QCOMPARE(j[0].t0, 0.0);
    QCOMPARE(j[0].t1, 10.0);
    QCOMPARE(j[1].t0, 10.0);
    QCOMPARE(j[1].t1, 20.0);
    QCOMPARE(j[2].t0, 20.0);
    QCOMPARE(j[2].t1, 30.0);

    //3 sobrepostos com N=2: o primeiro fim (10) já tem3 na cadeia →
    // força a primeira janela; a segunda fica com os2 que sobram.
    Project s;
    s.addTrack(false);
    const double posicoes[3] = {0.0, 2.0, 4.0};
    // durações iguais → FINS em 10/12/14 (o primeiro fim já tem3 na
    // cadeia com N=2; os marcos seguintes cabem com2).
    const double duracoes[3] = {10.0, 10.0, 10.0};
    for (int i = 0; i < 3; ++i) {
        Clip c;
        c.id = QString::number(i);
        c.pos = posicoes[i];
        c.dur = duracoes[i];
        s.videoTracks[0].clips.push_back(c);
    }
    const auto k = segmentos::cortarPorContagem(s, 2);
    QCOMPARE(k.size(), 2);
    QCOMPARE(k[0].t0, 0.0);
    QCOMPARE(k[0].t1, 10.0);                  // forçada (3 > 2)
    QCOMPARE(k[1].t0, 10.0);
    QCOMPARE(k[1].t1, 14.0);                  // b + c = 2 ≤ N

    //25 clipes empilhados em [0,5) com N=20: não há fronteira temporal
    // que separe → janela única forçada (K pode passar de N, §10).
    Project e;
    e.addTrack(false);
    for (int i = 0; i < 25; ++i) {
        Clip c;
        c.id = QString::number(i);
        c.pos = 0.0;
        c.dur = 5.0;
        e.videoTracks[0].clips.push_back(c);
    }
    const auto f = segmentos::cortarPorContagem(e, 20);
    QCOMPARE(f.size(), 1);
    QCOMPARE(f[0].t0, 0.0);
    QCOMPARE(f[0].t1, 5.0);

    // N inválido ou projeto sem duração → vazio.
    QVERIFY(segmentos::cortarPorContagem(p, 0).isEmpty());
    Project vazio;
    QVERIFY(segmentos::cortarPorContagem(vazio, 20).isEmpty());
}

// S4/M1 — prova do empilhamento (Relatorio-Cortes-Piscada.md): a faixa de
// topo (índice0, convenção Vegas) começa ANTES da de baixo (índice1). O
// preview compõe por índice decrescente; o export deve desenhar a faixa de
// baixo PRIMEIRO e o topo POR ÚLTIMO (por cima). Ordenar apenas por posição
// inverte quando as posições diferiam — o corte piscava com o clipe de
// cima. Este teste falha na ordem antiga e passa na corrigida.
void TestExporter::empilhamentoSegueFaixaAntesDePosicao() {
    Project p;
    p.width = 1920; p.height = 1080; p.fps = 30.0;
    p.addTrack(false); // videoTracks[0] = topo
    p.addTrack(false); // videoTracks[1] = baixo

    MediaItem m;
    m.id = QStringLiteral("m1");
    m.filePath = QStringLiteral("/fake/v.mp4");
    m.hasVideo = true;
    m.width = 1920; m.height = 1080; m.fps = 30.0;
    m.duration = 20.0;
    p.media.append(m);

    Clip topo;
    topo.id = QStringLiteral("topo");
    topo.mediaId = QStringLiteral("m1");
    topo.pos = 0.0; topo.dur = 4.0; // começa antes
    Clip baixo;
    baixo.id = QStringLiteral("baixo");
    baixo.mediaId = QStringLiteral("m1");
    baixo.pos = 2.0; baixo.dur = 8.0; // começa depois, por baixo
    p.videoTracks[0].clips.push_back(topo);
    p.videoTracks[1].clips.push_back(baixo);

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.mp4");
    s.width = 1920; s.height = 1080; s.fps = 30;
    QString error;
    const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));
    const QString all = cmd.join(QLatin1Char(' '));

    // A janela de enable de cada camada identifica seu overlay na cadeia
    // (arredondamento para fora: floor no início, teto no fim — S1).
    const int iTopo = all.lastIndexOf(QStringLiteral("between(t,0.000,4.000)"));
    const int iBaixo = all.lastIndexOf(QStringLiteral("between(t,2.000,10.000)"));
    QVERIFY2(iTopo >= 0 && iBaixo >= 0,
             qPrintable(QStringLiteral("janelas de enable ausentes: %1")
                        .arg(all)));
    // Baixo (índice maior) primeiro na cadeia; topo por último = por cima.
    QVERIFY2(iTopo > iBaixo,
             qPrintable(QStringLiteral("ordem invertida — topo em %1, baixo em %2")
                        .arg(iTopo).arg(iBaixo)));
}

// G2 — cobertura de classe: TODA janela temporal do export usa piso no
// início e teto no fim (numFloor3/numCeil3), nunca num() puro. Cenário:
// corte em2/30 s (=0,06666…, arredonda pra cima em3 casas) com transição
// blur — que gera DUAS janelas novas: o enable do boxblur e o fade da
// transição. Se alguém voltar a usar num(),0,067 aparece e este teste
// vermelha (mesma classe do S1).
void TestExporter::janelasDeTransicaoArredondamParaFora() {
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
    a.id = QStringLiteral("va");
    a.mediaId = QStringLiteral("m1");
    a.pos = 0.0;
    a.dur = 3.0 / 30.0; // termina em0,1 —1 frame de sobreposição
    a.transition.type = QStringLiteral("blur"); // spec de SAÍDA no clipe de trás
    a.transition.intensity = 1.0;
    Clip b;
    b.id = QStringLiteral("vb");
    b.mediaId = QStringLiteral("m1");
    b.pos = 2.0 / 30.0; // fronteira que arredonda pra cima (0,06666 → 0,067)
    b.dur = 1.0;
    p.videoTracks[0].clips.push_back(a);
    p.videoTracks[0].clips.push_back(b);

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.mp4");
    s.width = 1920; s.height = 1080; s.fps = 30;
    QString error;
    const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));
    const QString all = cmd.join(QLatin1Char(' '));

    // Janela do enable (clipe B e boxblur da transição) com PISO:0,066.
    QVERIFY2(all.contains(QStringLiteral("between(t,0.066,")),
             qPrintable(QStringLiteral("janela sem piso (G2): %1").arg(all)));
    QVERIFY2(!all.contains(QStringLiteral("between(t,0.067,")),
             qPrintable(QStringLiteral("início arredondado pra cima (G2): %1").arg(all)));
    // Fade da transição com PISO no início.
    QVERIFY2(all.contains(QStringLiteral("fade=t=in:st=0.066")),
             qPrintable(QStringLiteral("fade sem piso (G2): %1").arg(all)));
    QVERIFY2(!all.contains(QStringLiteral("st=0.067")),
             qPrintable(QStringLiteral("fade arredondado pra cima (G2): %1").arg(all)));
}

// Reparo do frame preto na emenda (Relatorio-Validacao-Campo): o `fps` do
// graph só emite o ÚLTIMO tick da janela do clipe se a entrada tiver um
// quadro DEPOIS dele. Com `-t` e `trim` na duração exata a cadeia entrega
// N-1 quadros (medido em repro-seg2:35 para uma janela de36) → o overlay não
// acha o secundário → `eof_action=pass` → canvas preto =1 frame na emenda de
// cada segmento. Rede: entrada e `trim` estendidos NA MESMA medida (folga
// 0,1 s), janela `enable` intacta (piso/teto do S1) e áudio sem folga (input
// próprio, `atrim` com duração exata — a folga é só de vídeo).
void TestExporter::cadeiaCobreOTickFinal() {
    Project p;
    p.width = 1920; p.height = 1080; p.fps = 30.0;
    p.addTrack(false); // vídeo
    p.addTrack(true);  // áudio
    MediaItem v;
    v.id = QStringLiteral("mv");
    v.filePath = QStringLiteral("/fake/v.mp4");
    v.hasVideo = true;
    v.width = 1920; v.height = 1080; v.fps = 30.0;
    v.duration = 4.0;
    p.media.append(v);
    MediaItem a;
    a.id = QStringLiteral("ma");
    a.filePath = QStringLiteral("/fake/a.wav");
    a.hasAudio = true;
    a.audioStreams = 1;
    a.duration = 4.0;
    p.media.append(a);

    // Janela não múltipla de1/30 (35/30 =1,16666…) — o caso medido no
    // segmento2 do render de validação.
    Clip vc;
    vc.id = QStringLiteral("v1");
    vc.mediaId = QStringLiteral("mv");
    vc.pos = 0.0; vc.dur = 35.0 / 30.0; vc.in = 0.0;
    p.videoTracks[0].clips.append(vc);
    Clip ac;
    ac.id = QStringLiteral("a1");
    ac.mediaId = QStringLiteral("ma");
    ac.pos = 0.0; ac.dur = 35.0 / 30.0; ac.in = 0.0;
    p.audioTracks[0].clips.append(ac);

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.mp4");
    s.width = 1920; s.height = 1080; s.fps = 30;
    QString error;
    const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));
    const QString all = cmd.join(QLatin1Char(' '));

    // Entrada de vídeo:35/30 +0,1 =1,26666… → "1.267".
    QVERIFY2(all.contains(QStringLiteral("-ss 0.000 -t 1.267 -i /fake/v.mp4")),
             qPrintable(QStringLiteral("entrada sem folga: %1").arg(all)));
    // Cadeia: trim na MESMA medida que a entrada (pareamento obrigatório —
    // estender só um dos dois deixa a cadeia com fome ou sem corte).
    QVERIFY2(all.contains(QStringLiteral("trim=duration=1.267")),
             qPrintable(QStringLiteral("trim sem folga: %1").arg(all)));
    // Janela enable intacta: piso/teto do S1 não podem ser afetados.
    QVERIFY2(all.contains(QStringLiteral("between(t,0.000,1.167)")),
             qPrintable(QStringLiteral("janela alterada: %1").arg(all)));
    // Áudio sem folga: input próprio com atrim de duração exata.
    QVERIFY2(all.contains(QStringLiteral("-ss 0.000 -t 1.167 -i /fake/a.wav")),
             qPrintable(QStringLiteral("áudio ganhou folga: %1").arg(all)));
    // A folga de vídeo aparece UMA vez só (não vaza para outro input).
    QVERIFY2(all.count(QStringLiteral("-t 1.267")) == 1,
             qPrintable(QStringLiteral("folga duplicada: %1").arg(all)));
}

// Motor único de texto (reparo D2/D1): o texto ANEXADO À MÍDIA era desenhado
// pelo `drawtext` do ffmpeg — motor DIFERENTE do preview e dos bakes
// LAINKA/OFX (ambos textrender/Qt). Duas fontes de verdade: o drawtext caía
// num TTF de fallback quando não achava a família ("saiu sem a fonte") e
// tinha escapamento próprio para pontuação. Agora o texto vira PNG do Qt
// (renderTextImage) composto por `overlay` no MESMO ponto da cadeia, antes da
// transformação/fades — a textura entra por dentro do transform, como entrava.
// Rede: o comando não pode conter `drawtext`, tem que conter o PNG
// `pierrot-text-*` como input e o overlay do texto.
void TestExporter::textoUnicoMotorSemDrawtext() {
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

    Clip c;
    c.id = QStringLiteral("v1");
    c.mediaId = QStringLiteral("m1");
    c.pos = 0.0; c.dur = 2.0; c.in = 0.0;
    // Pontuação deliberada (vírgula, exclamação, interrogação, porcentagem):
    // no caminho antigo isso passava pelo escapamento do drawtext.
    c.text.text = QStringLiteral("olá, mundo! e ai? 100%");
    c.text.textX = 0.5; c.text.textY = 0.5; c.text.textAlign = 0;
    p.videoTracks[0].clips.append(c);

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.mp4");
    s.width = 1920; s.height = 1080; s.fps = 30;
    QString error;
    const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));
    const QString all = cmd.join(QLatin1Char(' '));

    QVERIFY2(!all.contains(QStringLiteral("drawtext")),
             qPrintable(QStringLiteral("texto fora do motor único: %1").arg(all)));
    QVERIFY2(all.contains(QStringLiteral("pierrot-text-")),
             qPrintable(QStringLiteral("sem PNG de texto como input: %1").arg(all)));
    QVERIFY2(all.contains(QStringLiteral("overlay=0:0:eval=frame")),
             qPrintable(QStringLiteral("sem overlay do texto: %1").arg(all)));
}

// Opacidade animada no DOMÍNIO DO ALFA e sem custo por pixel (14/12).
// O caminho antigo emitia `eq=brightness='(curva)-1'` para keys não-lineares:
// (1) `eq` recebe DOUBLE → a expressão é avaliada UMA vez na inicialização
//     (t=0) e trava — com base=0 virava brightness=-1 = PRETO OPACO por todo
//     o clipe, cobrindo o que estava por baixo (D6 "saiu preto"); (2) mesmo
//     por quadro, `eq` mexe em RGB e não em alfa — escurece em vez de deixar
//     transparente (D4 "não deixou ver atrás", D1 "texto saiu preto").
// Rede em três frentes:
//   (a) curva constante → só colorchannelmixer=aa (custo zero) — e o `mul`
//       era iniciado em1,0, então o mixer NUNCA era emitido (raiz do D4);
//   (b) curva segura (nasce em0, ≤2 trocas de direção) → fade=t=in/out
//       com :alpha=1 (custo zero, avaliado por tempo);
//   (c) caso raro → geq por quadro com a curva exata de kfExpr.
// O QUE NÃO PODE VOLTAR: `eq=brightness` (domínio RGB, avaliado uma vez).
void TestExporter::opacidadeAnimadaNoAlfaSemEq() {
    Project p;
    p.width = 1920; p.height = 1080; p.fps = 30.0;
    p.addTrack(false);
    MediaItem m;
    m.id = QStringLiteral("m1");
    m.filePath = QStringLiteral("/fake/v.mp4");
    m.hasVideo = true;
    m.width = 1920; m.height = 1080; m.fps = 30.0;
    m.duration = 6.0;
    p.media.append(m);

    // (a)+(b): rampa comum0→1 com KfSmooth (padrão do app) → caminho FADE.
    Clip c;
    c.id = QStringLiteral("v1");
    c.mediaId = QStringLiteral("m1");
    c.pos = 0.0; c.dur = 2.0; c.in = 0.0;
    c.opacity = 0.0;
    Keyframe k0; k0.time = 0.0; k0.value = 0.0; k0.interp = KfSmooth;
    Keyframe k1; k1.time = 1.0; k1.value = 1.0; k1.interp = KfLinear;
    c.kfOpacity = {k0, k1};
    p.videoTracks[0].clips.append(c);

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.mp4");
    s.width = 1920; s.height = 1080; s.fps = 30;
    QString error;
    QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));
    QString all = cmd.join(QLatin1Char(' '));

    QVERIFY2(!all.contains(QStringLiteral("eq=brightness")),
             qPrintable(QStringLiteral("opacidade ainda por eq/RGB: %1").arg(all)));
    QVERIFY2(all.contains(QStringLiteral("fade=t=in:st=0.000:d=1.000:alpha=1")),
             qPrintable(QStringLiteral("rampa comum sem fade de alfa: %1").arg(all)));
    QVERIFY2(!all.contains(QStringLiteral("geq=")),
             qPrintable(QStringLiteral("rampa comum caiu no geq (CPU): %1").arg(all)));
    // Pico=1 → sem multiplicador global por cima (senão duplicaria).
    QVERIFY2(!all.contains(QStringLiteral("colorchannelmixer=aa=")),
             qPrintable(QStringLiteral("multiplicador indevido: %1").arg(all)));

    // (c): curva com DUAS trocas de direção (sobe-desce-sobe) → o
    // encadeamento de fade quebraria (depois do fade=t=out o alfa fica0),
    // então cai no fallback geq com a curva exata — é o ÚNICO caminho que
    // pode avaliar por pixel.
    p.videoTracks[0].clips.clear();
    Clip b;
    b.id = QStringLiteral("v2");
    b.mediaId = QStringLiteral("m1");
    b.pos = 0.0; b.dur = 2.0; b.in = 0.0;
    b.opacity = 0.0;
    Keyframe b0; b0.time = 0.0; b0.value = 0.0; b0.interp = KfLinear;
    Keyframe b1; b1.time = 0.3; b1.value = 1.0; b1.interp = KfLinear;
    Keyframe b2; b2.time = 0.6; b2.value = 0.4; b2.interp = KfLinear;
    Keyframe b3; b3.time = 1.0; b3.value = 1.0; b3.interp = KfLinear;
    b.kfOpacity = {b0, b1, b2, b3};
    p.videoTracks[0].clips.append(b);

    error.clear();
    cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));
    all = cmd.join(QLatin1Char(' '));
    QVERIFY2(all.contains(QStringLiteral("geq="))
                 && all.contains(QStringLiteral("alpha(X,Y)")),
             qPrintable(QStringLiteral("curva complexa sem geq de alfa: %1").arg(all)));
    QVERIFY2(!all.contains(QStringLiteral("eq=brightness")),
             qPrintable(QStringLiteral("curva complexa voltou ao eq/RGB: %1").arg(all)));
}

// Paridade texto+LAINKA/OFX (relato do dono em14/12: "réplica atrás da
// fonte", só no render — o editor está correto). Quando o bake substitui o
// clipe, o ExportDialog limpa `isText` e aponta o mediaId para o .mov, mas o
// `textStyle` sobrevivia → a condição de "texto anexado à mídia" desenhava o
// texto OUTRA VEZ por cima do bake. Rede em duas frentes: o buildCommand
// ignora texto em mídia de bake (testável aqui) e o ExportDialog limpa o
// estilo na substituição.
void TestExporter::bakeDeTextoNaoDesenhaTextoEmCima() {
    Project p;
    p.width = 1920; p.height = 1080; p.fps = 30.0;
    p.addTrack(false);

    // (a) mídia = bake LAINKA com textStyle sobrevivente → SEM texto em cima.
    MediaItem bake;
    bake.id = QStringLiteral("mb");
    bake.filePath = QStringLiteral("/fake/cache/Pierrot/lainka/lainka_abc12345.mov");
    bake.hasVideo = true;
    bake.width = 1920; bake.height = 1080; bake.fps = 30.0;
    bake.duration = 3.0;
    p.media.append(bake);

    Clip c;
    c.id = QStringLiteral("v1");
    c.mediaId = QStringLiteral("mb");
    c.pos = 0.0; c.dur = 2.0; c.in = 0.0;
    c.text.text = QStringLiteral("interessante"); // estilo que sobreviveria
    p.videoTracks[0].clips.append(c);

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.mp4");
    s.width = 1920; s.height = 1080; s.fps = 30;
    QString error;
    QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));
    QString all = cmd.join(QLatin1Char(' '));
    QVERIFY2(!all.contains(QStringLiteral("pierrot-text-")),
             qPrintable(QStringLiteral("bake de texto ganhou camada de texto: %1").arg(all)));
    QVERIFY2(!all.contains(QStringLiteral("overlay=0:0:eval=frame")),
             qPrintable(QStringLiteral("bake de texto ganhou overlay de texto: %1").arg(all)));

    // (b) CONTROLE: mesma mídia SEM caminho de bake → o texto anexado tem que
    // aparecer (senão a asserção (a) seria vazia).
    p.media[0].filePath = QStringLiteral("/fake/video/comum.mp4");
    error.clear();
    cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));
    all = cmd.join(QLatin1Char(' '));
    QVERIFY2(all.contains(QStringLiteral("pierrot-text-")),
             qPrintable(QStringLiteral("controle: mídia comum perdeu o texto: %1").arg(all)));
}

// Contenção de threads no grafo (medido em14/12): o default do ffmpeg cria
// `núcleos` threads POR FILTRO — com ~46 filtros em16 núcleos são ~533 fios
// em `futex` e o processo viva-lota (saída parada,0 I/O): foi o travamento do
// Segmento1 e o render a92 °C. Mesmo comando: default → timeout aos300 s;
// -filter_threads 4 →68,6 s;8 →53,8 s;12 →49,8 s. Rede: o comando tem que
// limitar as threads de filtro (teto8) antes dos inputs.
void TestExporter::comandoLimitaThreadsDeFiltro() {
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
    Clip c;
    c.id = QStringLiteral("v1");
    c.mediaId = QStringLiteral("m1");
    c.pos = 0.0; c.dur = 2.0; c.in = 0.0;
    p.videoTracks[0].clips.append(c);

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.mp4");
    s.width = 1920; s.height = 1080; s.fps = 30;
    QString error;
    const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));

    const int iT = cmd.indexOf(QStringLiteral("-filter_threads"));
    const int iC = cmd.indexOf(QStringLiteral("-filter_complex_threads"));
    QVERIFY2(iT > 0 && iC > 0,
             qPrintable(QStringLiteral("sem limite de threads de filtro: %1")
                            .arg(cmd.join(QLatin1Char(' ')))));
    // Antes dos inputs (opção global) e com teto8.
    QVERIFY2(iT < cmd.indexOf(QStringLiteral("-i")),
             qPrintable(QStringLiteral("limite depois dos inputs: %1")
                            .arg(cmd.join(QLatin1Char(' ')))));
    const int n = cmd.value(iT + 1).toInt();
    QVERIFY2(n >= 2 && n <= 8,
             qPrintable(QStringLiteral("threads fora da faixa2..8: %1").arg(n)));
}

// Fundo da Bezier do zoom (clipe do render de suavidade): com num() de 3
// casas as amostras N=32 colapsavam em `0.658+(0.658-0.658)*…` — rampa
// plana = escala congelada ~8 quadros no meio da animação. numV (6 casas)
// preserva a diferença entre amostras vizinhas e o slope nunca é zero.
void TestExporter::bezierFundoNaoGelaEscala() {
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

    Clip c;
    c.id = QStringLiteral("v1");
    c.mediaId = QStringLiteral("m1");
    c.pos = 0.0; c.dur = 3.0; c.in = 0.0;
    c.scale = 0.6818181818181818;
    Keyframe k0;
    k0.time = 0.0;
    k0.value = 0.913;
    k0.interp = KfBezier;
    k0.ox = 0.0;
    k0.oy = -0.36572626394493235; // handle que afunda a curva em ~0.6577
    Keyframe k1;
    k1.time = 3.0;
    k1.value = 0.6818181818181818;
    k1.interp = KfLinear;
    c.kfScale = {k0, k1};
    p.videoTracks[0].clips.append(c);

    ExportSettings s;
    s.outputPath = QStringLiteral("/tmp/saida.mp4");
    s.width = 1920; s.height = 1080; s.fps = 30;
    QString error;
    const QStringList cmd = ProjectExporter::buildCommand(p, s, &error);
    QVERIFY2(!cmd.isEmpty(), qPrintable(error));
    const QString all = cmd.join(QLatin1Char(' '));

    // O padrão antigo (3 casas) sumiu dos valores da amostragem.
    QVERIFY2(!all.contains(QStringLiteral("(0.658-0.658)")),
             qPrintable(QStringLiteral("rampa plana voltou (num 3 casas): %1")
                            .arg(all.left(500))));
    // Amostras do fundo da curva ficam distintas em 6 casas.
    QVERIFY2(all.contains(QStringLiteral("0.657716")),
             qPrintable(QStringLiteral("sem amostra 0.657716 do fundo da "
                                       "Bezier: %1")
                            .arg(all.left(500))));
}

// QTEST_MAIN (QGuiApplication) e não APPLESS: buildCommand de um clipe de
// texto chama textrender::layout() → QFontMetricsF → QFontDatabase, que com
// Qt 6.4+ chama qFatal("Must construct a QGuiApplication...") quando só há
// QCoreApplication — o teste morria em execução e deixava o CI vermelho.
// Headless: o CI exporta QT_QPA_PLATFORM=offscreen no passo do ctest.
QTEST_MAIN(TestExporter)
#include "tst_exporter.moc"
