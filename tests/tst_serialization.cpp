// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

// Testes da serialização .Blanc (Project::toJson/fromJson) — round-trip
// sem perda de dados, cobrindo mídia, geradores, clipes (efeitos, keyframes,
// OFX, transform, correção de cor), faixas, marcadores, pastas, recursos de
// texto e Mesas.

#include <QtTest>
#include <QTemporaryDir>
#include <QFile>

#include "colombina/models/ClipAttrs.h"
#include "colombina/models/Project.h"
#include "version.h"

static Project makeProject() {
    Project p;
    p.name = QStringLiteral("Projeto Teste");
    p.width = 1280;
    p.height = 720;
    p.fps = 24;
    p.audioRate = 44100.0;
    p.masterVolume = 0.8;

    MediaItem m;
    m.id = QStringLiteral("m1");
    m.filePath = QStringLiteral("/tmp/video.mp4");
    m.name = QStringLiteral("clipe");
    m.duration = 10.0;
    m.width = 1920;
    m.height = 1080;
    m.hasVideo = true;
    m.hasAudio = true;
    m.audioStreams = 2;
    m.audioChannels = {2, 2};
    p.media.append(m);

    MediaItem solid;
    solid.id = QStringLiteral("m2");
    solid.isSolid = true;
    solid.generator = QStringLiteral("gradient");
    solid.solidColor = QColor(255, 0, 0, 128);
    solid.solidColor2 = QColor(0, 0, 255);
    solid.genCells = 16;
    p.media.append(solid);

    MediaItem shape;
    shape.id = QStringLiteral("m4");
    shape.isSolid = true;
    shape.generator = QStringLiteral("shape");
    shape.shapeType = QStringLiteral("ellipse");
    shape.solidColor = QColor(10, 200, 90);
    shape.solidColor2 = QColor(255, 255, 255);
    shape.shapeW = 0.35;
    shape.shapeH = 0.6;
    shape.shapeRoundness = 0.25;
    shape.shapeStrokeWidth = 6.0;
    p.media.append(shape);

    Track vt;
    vt.id = QStringLiteral("t1");
    vt.name = QStringLiteral("V1");
    vt.audio = false;
    vt.blendMode = QStringLiteral("screen");
    vt.volume = 1.0;
    vt.pan = 0.25;
    vt.opacity = 0.9;
    vt.color = QColor(10, 20, 30);
    vt.muted = true;
    vt.solo = false;
    vt.locked = true;
    vt.height = 120;

    Clip c;
    c.id = QStringLiteral("c1");
    c.mediaId = QStringLiteral("m1");
    c.pos = 1.5;
    c.in = 0.0;
    c.dur = 8.0;
    c.name = QStringLiteral("take 1");
    c.transition = transition::defaultSpec(QStringLiteral("wipeleft"));
    c.transition.duration = 1.25;
    c.transition.easing = transition::EaseOut;
    c.transition.direction = transition::DirUp;
    c.transition.intensity = 0.75;
    c.volume = 1.5;
    c.opacity = 0.7;
    c.fadeIn = 0.5;
    c.fadeOut = 0.5;
    c.speed = 2.0;
    c.brightness = 0.1;
    c.contrast = 1.2;
    c.saturation = 0.8;
    c.blur = 0.3;
    c.grayscale = true;
    c.filmGrain = true;
    c.filmGrainAmount = 0.7;
    c.filmGrainSize = 3;
    c.chromaKey = true;
    c.chromaKeyColor = QColor(0, 255, 0);
    c.chromaKeySimilarity = 0.2;
    c.chromaKeySoftness = 0.35;
    c.chromaKeySpillSuppress = 0.8;
    c.liftR = 0.1;
    c.gammaG = 1.1;
    c.gainB = -0.1;
    c.cgExposure = 0.35;
    c.cgContrast = 12.0;
    c.cgHighlights = -20.0;
    c.cgShadows = 15.0;
    c.cgSaturation = 8.0;
    c.cgVibrance = 25.0;
    c.cgTemperature = -10.0;
    c.cgTint = 5.0;
    c.cgVignette = -30.0;
    c.cgBlend = 0.85;
    c.cgLutPath = QStringLiteral("/tmp/look.cube");
    c.cgMasterCurve = QVector<QPointF>{QPointF(0, 0), QPointF(0.5, 0.55), QPointF(1, 1)};
    c.lainkaEnabled = true;
    c.lainkaSkip = 4;
    c.motionEnabled = true;
    c.motionAmount = 50.0;
    c.tx = 10.0;
    c.ty = 20.0;
    c.scale = 1.5;
    c.scaleX = 1.2;
    c.scaleY = 0.9;
    c.rotation = 30.0;
    c.anchorX = 0.5;
    c.anchorY = -0.5;
    c.meshCols = 3;
    c.meshRows = 3;
    c.mesh = {
        QPointF(0.00, 0.00), QPointF(0.55, 0.00), QPointF(1.00, 0.00),
        QPointF(0.00, 0.50), QPointF(0.60, 0.60), QPointF(1.00, 0.50),
        QPointF(0.00, 1.00), QPointF(0.50, 1.00), QPointF(1.00, 1.00),
    };
    c.cropL = 0.1;
    c.cropT = 0.05;
    c.eqLow = 3.0;
    c.eqHigh = -2.0;
    c.denoise = true;
    c.normalize = true;
    c.invertPhase = true;
    c.reverb = true;
    c.reverbMix = 0.4;
    c.reverbSize = 0.6;
    c.isMulticam = true;
    c.multicamSources = QStringList{QStringLiteral("m1"), QStringLiteral("m2"),
                                    QStringLiteral("m3")};
    c.multicamIns = QVector<double>{0.0, 0.25, 0.5};
    c.defaultAngle = 1;
    upsertKeyframe(c.kfAngle, 0.0, 1.0, KfStep);
    upsertKeyframe(c.kfAngle, 3.0, 2.0, KfStep);
    Frei0rEffect f0r;
    f0r.pluginName = QStringLiteral("vignette");
    f0r.enabled = true;
    f0r.values = QVector<double>{0.5, 0.25};
    f0r.colors = QVector<QColor>{QColor(255, 0, 0, 200)};
    c.frei0rFx.append(f0r);

    upsertKeyframe(c.kfOpacity, 0.0, 0.0, KfLinear);
    upsertKeyframe(c.kfOpacity, 5.0, 1.0, KfBezier);
    c.kfOpacity[1].ox = 0.5;
    c.kfOpacity[1].oy = 0.1;
    upsertKeyframe(c.kfSpeed, 0.0, 1.0, KfLinear);
    upsertKeyframe(c.kfSpeed, 4.0, 3.0, KfLinear);

    OfxPluginInstance fx;
    fx.pluginId = QStringLiteral("org.openfx.invert");
    fx.enabled = true;
    OfxParam p1;
    p1.key = QStringLiteral("amount");
    p1.value = 0.5;
    OfxParam p2;
    p2.key = QStringLiteral("color");
    p2.value = QColor(255, 128, 0, 200);
    OfxParam p3;
    p3.key = QStringLiteral("flag");
    p3.value = true;
    fx.params = {p1, p2, p3};
    c.ofxFx.append(fx);
    vt.clips.append(c);

    Clip tc;
    tc.id = QStringLiteral("tc1");
    tc.isText = true;
    tc.pos = 0.0;
    tc.dur = 3.0;
    tc.text.text = QStringLiteral("Olá");
    tc.text.textColor = QColor(255, 255, 0, 180);
    vt.clips.append(tc);

    p.videoTracks.append(vt);

    Track at;
    at.id = QStringLiteral("a1");
    at.name = QStringLiteral("A1");
    at.audio = true;
    at.volume = 0.9;
    at.pan = -0.5;
    at.eqMid = 1.0;
    at.reverb = true;
    upsertKeyframe(at.kfVolume, 0.0, 0.0);
    upsertKeyframe(at.kfVolume, 2.0, 1.5);
    upsertKeyframe(at.kfPan, 0.0, -1.0);
    Clip ac;
    ac.id = QStringLiteral("ac1");
    ac.mediaId = QStringLiteral("m1");
    ac.audioStreamIndex = 1;
    ac.pos = 0.0;
    ac.in = 0.0;
    ac.dur = 10.0;
    at.clips.append(ac);
    p.audioTracks.append(at);

    Marker mk;
    mk.id = QStringLiteral("k1");
    mk.time = 3.0;
    mk.name = QStringLiteral("corte");
    mk.color = QColor(255, 200, 40);
    p.addMarker(mk);

    TrackGroup g;
    g.id = QStringLiteral("g1");
    g.name = QStringLiteral("Pasta");
    g.collapsed = true;
    p.trackGroups.append(g);

    TextResource tr;
    tr.id = QStringLiteral("tr1");
    tr.text.text = QStringLiteral("Compartilhado");
    tr.text.textSize = 0.1;
    p.textResources.append(tr);

    MesaComposition mesa;
    mesa.id = QStringLiteral("mesa1");
    mesa.name = QStringLiteral("Comp");
    mesa.canvasW = 640;
    mesa.canvasH = 360;
    mesa.trackIds = {QStringLiteral("t1")};
    mesa.camX = 320.0;
    mesa.camY = 180.0;
    mesa.camZoom = 1.5;
    mesa.camRotation = 10.0;
    upsertKeyframe(mesa.kfCamX, 0.0, 320.0, KfSmooth);
    mesa.motionBlur = true;
    mesa.motionBlurSamples = 12;
    p.mesas.append(mesa);

    return p;
}

class TestSerialization : public QObject {
    Q_OBJECT

private slots:
    void roundTripIsLossless();
    void roundTripPreservesKeyFields();
    void legacyProjectWithoutMesaPosAbsShiftsCamera();
    void schemaVersionIsStamped();
    void legacyProjectWithoutSchemaVersionLoads();
    void newerSchemaIsRefused();
    void oldSchemaIsAcceptedAndMigrated();
    void recordingTracksRoundTrip();
    void legacyProjectWithoutRecordingTracksLoads();
    void promoteRecordingTrackMovesItToAudio();
    void clipAttrsRoundTripKeepsChromaKeyBands();
    void clipAttrsLegacyKeepsChromaKeyDefaults();
    void clipAttrsRoundTripKeepsPeakyLook();
    void legacyTransitionKeysKeepDefaults();
    void maskKeyframesRoundTripAndInterpolate();
    void legacyDoubledMeshIsRecovered();
    void findMissingMediaDetectsGoneFiles();
    void relinkMediaRewritesPathsInBatch();
    void removeMissingMediaDropsMediaAndClips();
};

void TestSerialization::roundTripIsLossless() {
    const Project p = makeProject();
    Project q;
    q.fromJson(p.toJson());
    QCOMPARE(q.toJson(), p.toJson());
}

void TestSerialization::roundTripPreservesKeyFields() {
    const Project p = makeProject();
    Project q;
    q.fromJson(p.toJson());

    QCOMPARE(q.name, p.name);
    QCOMPARE(q.width, p.width);
    QCOMPARE(q.height, p.height);
    QCOMPARE(q.fps, p.fps);
    QCOMPARE(q.media.size(), p.media.size());
    QCOMPARE(q.videoTracks.size(), p.videoTracks.size());
    QCOMPARE(q.audioTracks.size(), p.audioTracks.size());
    QCOMPARE(q.markers.size(), p.markers.size());
    QCOMPARE(q.trackGroups.size(), p.trackGroups.size());
    QCOMPARE(q.textResources.size(), p.textResources.size());
    QCOMPARE(q.mesas.size(), p.mesas.size());

    const Clip& c = q.videoTracks[0].clips[0];
    QCOMPARE(c.mediaId, QStringLiteral("m1"));
    QCOMPARE(c.transition.type, QStringLiteral("wipeleft"));
    QVERIFY(qAbs(c.transition.duration - 1.25) < 1e-9);
    QCOMPARE(c.transition.easing, int(transition::EaseOut));
    QCOMPARE(c.transition.direction, int(transition::DirUp));
    QVERIFY(qAbs(c.transition.intensity - 0.75) < 1e-9);
    QVERIFY(c.grayscale);
    QVERIFY(c.filmGrain);
    QVERIFY(qAbs(c.filmGrainAmount - 0.7) < 1e-9);
    QCOMPARE(c.filmGrainSize, 3);
    QVERIFY(c.chromaKey);
    QVERIFY(qAbs(c.chromaKeySoftness - 0.35) < 1e-9);
    QVERIFY(qAbs(c.chromaKeySpillSuppress - 0.8) < 1e-9);
    QVERIFY(c.hasColorGrade());
    QVERIFY(qAbs(c.cgExposure - 0.35) < 1e-9);
    QVERIFY(qAbs(c.cgContrast - 12.0) < 1e-9);
    QVERIFY(qAbs(c.cgVignette - (-30.0)) < 1e-9);
    QVERIFY(qAbs(c.cgBlend - 0.85) < 1e-9);
    QCOMPARE(c.cgLutPath, QStringLiteral("/tmp/look.cube"));
    QCOMPARE(c.cgMasterCurve.size(), 3);
    QVERIFY(qAbs(c.cgMasterCurve[1].y() - 0.55) < 1e-9);
    QVERIFY(c.hasTransform());
    QCOMPARE(c.meshCols, 3);
    QCOMPARE(c.meshRows, 3);
    QCOMPARE(c.mesh.size(), 9);
    QVERIFY(c.hasMesh());
    QVERIFY(qAbs(c.mesh[4].x() - 0.60) < 1e-9);
    QVERIFY(qAbs(c.mesh[4].y() - 0.60) < 1e-9);
    QVERIFY(c.hasAudioFx());
    QCOMPARE(c.ofxFx.size(), 1);
    QCOMPARE(c.ofxFx[0].pluginId, QStringLiteral("org.openfx.invert"));
    QCOMPARE(c.ofxFx[0].params.size(), 3);
    QCOMPARE(c.kfOpacity.size(), 2);
    QCOMPARE(c.kfOpacity[1].interp, KfBezier);
    QCOMPARE(c.kfSpeed.size(), 2);
    QVERIFY(c.hasMulticam());
    QCOMPARE(c.multicamSources.size(), 3);
    QCOMPARE(c.multicamSources[0], QStringLiteral("m1"));
    QCOMPARE(c.multicamSources[2], QStringLiteral("m3"));
    QCOMPARE(c.multicamIns.size(), 3);
    QVERIFY(qAbs(c.multicamIns[1] - 0.25) < 1e-9);
    QCOMPARE(c.defaultAngle, 1);
    QCOMPARE(c.kfAngle.size(), 2);
    QCOMPARE(c.angleAt(0.0), 1);
    QCOMPARE(c.angleAt(2.9), 1);
    QCOMPARE(c.angleAt(3.5), 2);
    QCOMPARE(c.mediaIdAt(3.5), QStringLiteral("m3"));
    QVERIFY(qAbs(c.multicamInAt(3.5) - 0.5) < 1e-9);
    QCOMPARE(c.frei0rFx.size(), 1);
    QCOMPARE(c.frei0rFx[0].pluginName, QStringLiteral("vignette"));
    QVERIFY(c.frei0rFx[0].enabled);
    QCOMPARE(c.frei0rFx[0].values.size(), 2);
    QVERIFY(qAbs(c.frei0rFx[0].values[0] - 0.5) < 1e-9);
    QCOMPARE(c.frei0rFx[0].colors.size(), 1);
    QCOMPARE(c.frei0rFx[0].colors[0].alpha(), 200);

    const MediaItem& solid = q.media[1];
    QVERIFY(solid.isSolid);
    QCOMPARE(solid.generator, QStringLiteral("gradient"));
    QCOMPARE(solid.solidColor.alpha(), 128);

    const MediaItem& shape = q.media[2];
    QVERIFY(shape.isSolid);
    QCOMPARE(shape.generator, QStringLiteral("shape"));
    QCOMPARE(shape.shapeType, QStringLiteral("ellipse"));
    QCOMPARE(shape.solidColor, QColor(10, 200, 90));
    QCOMPARE(shape.solidColor2, QColor(255, 255, 255));
    QVERIFY(qAbs(shape.shapeW - 0.35) < 1e-9);
    QVERIFY(qAbs(shape.shapeH - 0.6) < 1e-9);
    QVERIFY(qAbs(shape.shapeRoundness - 0.25) < 1e-9);
    QVERIFY(qAbs(shape.shapeStrokeWidth - 6.0) < 1e-9);
    QCOMPARE(shape.solidColor.alpha(), 255);

    const Track& at = q.audioTracks[0];
    QCOMPARE(at.clips[0].audioStreamIndex, 1);
    QCOMPARE(at.kfVolume.size(), 2);
    QCOMPARE(at.kfPan.size(), 1);

    QCOMPARE(q.mesas[0].trackIds.size(), 1);
    QCOMPARE(q.mesas[0].trackIds[0], QStringLiteral("t1"));
    QVERIFY(q.mesas[0].motionBlur);
    QCOMPARE(q.mesas[0].motionBlurSamples, 12);
}

void TestSerialization::legacyProjectWithoutMesaPosAbsShiftsCamera() {
    // Projeto v1: mesaX/camX como OFFSET do centro (default 0). Sem o campo
    // "mesaPosAbs", o load deve deslocar para px absolutos (origem topo-esq).
    QJsonObject o;
    o["name"] = QStringLiteral("legado");
    o["width"] = 640;
    o["height"] = 360;
    o["fps"] = 30;
    QJsonObject mesa;
    mesa["id"] = QStringLiteral("m");
    mesa["canvasW"] = 640;
    mesa["canvasH"] = 360;
    mesa["camX"] = 0.0; // v1: centro
    mesa["camY"] = 0.0;
    QJsonArray mesas;
    mesas.append(mesa);
    o["mesas"] = mesas;

    Project p;
    p.fromJson(o);
    QCOMPARE(p.mesas.size(), 1);
    QVERIFY(qAbs(p.mesas[0].camX - 320.0) < 1e-9);
    QVERIFY(qAbs(p.mesas[0].camY - 180.0) < 1e-9);
}

void TestSerialization::schemaVersionIsStamped() {
    // Todo .Blanc novo sai carimbado: sem o campo não havia como saber a
    // idade do arquivo nem planejar migração (só havia marcador ad-hoc).
    const QJsonObject o = makeProject().toJson();
    QVERIFY(o.contains(QStringLiteral("schemaVersion")));
    QCOMPARE(o["schemaVersion"].toInt(), Project::kSchemaVersion);
    QVERIFY(Project::kSchemaVersion >= 1);
    // O grupo legível (0.8, 0.8.1…) acompanha o schema — é o que as
    // mensagens de conversão/recusa mostram ao usuário.
    QCOMPARE(o["formatGroup"].toString(), QLatin1String(PIERROT_VERSION_GROUP));
    QCOMPARE(Project::formatGroupOf(o), QLatin1String(PIERROT_VERSION_GROUP));
}

// Grupo mais novo: fromJson RECUSA sem modificar o modelo. Abrir formato
// desconhecido em binário velho é corrupção silenciosa — a partir do grupo
// 0.8 isso vira erro visível em vez de "parse defensivo".
void TestSerialization::newerSchemaIsRefused() {
    QJsonObject o = makeProject().toJson();
    o["schemaVersion"] = Project::kSchemaVersion + 1;

    Project p;
    p.name = QStringLiteral("atual");
    QVERIFY(!p.fromJson(o));
    QCOMPARE(p.name, QStringLiteral("atual")); // nada foi carregado
    QVERIFY(p.media.isEmpty());
}

// Arquivo do grupo 0.7 (schema 1, sem formatGroup): carrega com migração e,
// ao salvar de novo, sai no formato do grupo atual (schema 2 + formatGroup).
// É o caminho do diálogo de conversão one-way do MainWindow.
void TestSerialization::oldSchemaIsAcceptedAndMigrated() {
    QJsonObject o = makeProject().toJson();
    o["schemaVersion"] = 1; // era 0.7 (Laartman anterior)
    o.remove(QStringLiteral("formatGroup"));

    Project p;
    QVERIFY(p.fromJson(o));
    QCOMPARE(p.name, makeProject().name);

    const QJsonObject saved = p.toJson();
    QCOMPARE(saved["schemaVersion"].toInt(), Project::kSchemaVersion);
    QCOMPARE(saved["formatGroup"].toString(), QLatin1String(PIERROT_VERSION_GROUP));
}

void TestSerialization::legacyProjectWithoutSchemaVersionLoads() {
    // .Blanc gravado antes do carimbo (v0): abre sem erro e, ao salvar de
    // novo, recebe a versão atual — v0 entra, kSchemaVersion sai.
    QJsonObject o = makeProject().toJson();
    o.remove(QStringLiteral("schemaVersion"));
    QVERIFY(!o.contains(QStringLiteral("schemaVersion")));

    Project p;
    p.fromJson(o);
    QCOMPARE(p.name, makeProject().name);
    QCOMPARE(p.mesas.size(), makeProject().mesas.size());
    // Round-trip mantém o conteúdo e re-carimba a versão atual.
    const QJsonObject saved = p.toJson();
    QCOMPARE(saved["schemaVersion"].toInt(), Project::kSchemaVersion);
    QCOMPARE(saved["mesaPosAbs"].toBool(), true);
}

void TestSerialization::recordingTracksRoundTrip() {
    Project p;
    p.addTrack(true);
    p.addTrack(true);
    p.addRecordingTrack();
    p.addRecordingTrack();
    QCOMPARE(p.recordingTracks.size(), 2);

    // A faixa de gravação nasce vermelha e com `audio` ligado (o pipeline de
    // áudio — volume, EQ, export — a trata como faixa de áudio).
    QVERIFY(p.recordingTracks[0].audio);
    QCOMPARE(p.recordingTracks[0].color, recordingTrackColor());
    QCOMPARE(p.recordingTracks[0].name, QStringLiteral("Gravação 1"));
    QCOMPARE(p.recordingTracks[1].name, QStringLiteral("Gravação 2"));

    // Um clipe gravado, com envelope de volume: tem de sobreviver ao round-trip.
    Clip c;
    c.id = QStringLiteral("rec1");
    c.pos = 2.5;
    c.dur = 4.0;
    c.volume = 0.6;
    c.kfVolume.append(Keyframe{0.0, 0.3});
    c.kfVolume.append(Keyframe{4.0, 1.2});
    p.recordingTracks[0].clips.append(c);
    p.recordingTracks[0].kfVolume.append(Keyframe{0.0, 0.9});

    Project q;
    q.fromJson(p.toJson());
    QCOMPARE(q.recordingTracks.size(), 2);
    QCOMPARE(q.recordingTracks[0].id, p.recordingTracks[0].id);
    QCOMPARE(q.recordingTracks[0].name, QStringLiteral("Gravação 1"));
    QCOMPARE(q.recordingTracks[0].color, recordingTrackColor());
    QCOMPARE(q.recordingTracks[0].clips.size(), 1);
    QCOMPARE(q.recordingTracks[0].clips[0].id, QStringLiteral("rec1"));
    QVERIFY(std::fabs(q.recordingTracks[0].clips[0].volume - 0.6) < 1e-9);
    QCOMPARE(q.recordingTracks[0].clips[0].kfVolume.size(), 2);
    QCOMPARE(q.recordingTracks[0].kfVolume.size(), 1);
    QCOMPARE(q.recordingTracks[1].clips.size(), 0);

    // As faixas de áudio e de gravação são listas independentes: uma não vaza
    // pra outra no round-trip.
    QCOMPARE(q.audioTracks.size(), 2);
    QCOMPARE(q.videoTracks.size(), 0);
}

void TestSerialization::legacyProjectWithoutRecordingTracksLoads() {
    // .Blanc gravado antes da seção existir: sem a chave => lista vazia, sem erro.
    QJsonObject o;
    o["name"] = QStringLiteral("legado");
    o["width"] = 640;
    o["height"] = 360;
    o["fps"] = 30;
    Project p;
    p.fromJson(o);
    QCOMPARE(p.recordingTracks.size(), 0);
    QVERIFY(p.toJson()["recordingTracks"].isArray());
    QCOMPARE(p.toJson()["recordingTracks"].toArray().size(), 0);
}

void TestSerialization::promoteRecordingTrackMovesItToAudio() {
    Project p;
    p.addTrack(true);
    p.addTrack(true);
    p.addRecordingTrack();
    p.addRecordingTrack();

    Clip c;
    c.id = QStringLiteral("k9");
    c.pos = 1.0;
    c.dur = 3.0;
    p.recordingTracks[1].clips.append(c);
    const QString promotedId = p.recordingTracks[1].id;

    // Solta no meio das faixas de áudio (índice 1).
    p.promoteRecordingTrack(1, 1);

    QCOMPARE(p.recordingTracks.size(), 1);
    QCOMPARE(p.audioTracks.size(), 3);
    QCOMPARE(p.audioTracks[1].id, promotedId);
    // Clipes e identidade sobrevivem à promoção.
    QCOMPARE(p.audioTracks[1].clips.size(), 1);
    QCOMPARE(p.audioTracks[1].clips[0].id, QStringLiteral("k9"));
    // Índice fora de faixa não promove nada.
    p.promoteRecordingTrack(99, 0);
    QCOMPARE(p.recordingTracks.size(), 1);
    QCOMPARE(p.audioTracks.size(), 3);
}

// Presets gravam/leem softness e spill: sem isto, salvar e reaplicar um preset
// devolvia os campos ao default silenciosamente.
void TestSerialization::clipAttrsRoundTripKeepsChromaKeyBands() {
    Clip c;
    c.chromaKey = true;
    c.chromaKeyColor = QColor(0, 0, 255);
    c.chromaKeySimilarity = 0.42;
    c.chromaKeySoftness = 0.37;
    c.chromaKeySpillSuppress = 0.93;

    const QJsonObject o = clipattrs::toJson(c);
    QVERIFY(o.contains(QStringLiteral("chromaKeySoftness")));
    QVERIFY(o.contains(QStringLiteral("chromaKeySpillSuppress")));

    Clip d;
    clipattrs::applyJson(d, o);
    QVERIFY(d.chromaKey);
    QCOMPARE(d.chromaKeyColor, QColor(0, 0, 255));
    QVERIFY(qAbs(d.chromaKeySimilarity - 0.42) < 1e-9);
    QVERIFY(qAbs(d.chromaKeySoftness - 0.37) < 1e-9);
    QVERIFY(qAbs(d.chromaKeySpillSuppress - 0.93) < 1e-9);
}

// Preset antigo (sem as chaves novas) não pode zerar os campos — tem de manter
// o default do struct.
void TestSerialization::clipAttrsLegacyKeepsChromaKeyDefaults() {
    Clip c;
    QJsonObject o = clipattrs::toJson(c);
    o.remove(QStringLiteral("chromaKeySoftness"));
    o.remove(QStringLiteral("chromaKeySpillSuppress"));

    Clip d;
    d.chromaKeySoftness = 0.10;
    d.chromaKeySpillSuppress = 0.5;
    clipattrs::applyJson(d, o);
    QVERIFY(qAbs(d.chromaKeySoftness - 0.10) < 1e-9);
    QVERIFY(qAbs(d.chromaKeySpillSuppress - 0.5) < 1e-9);
}

// O look Peaky é sete campos + flag: tudo tem de sobreviver ao round-trip
// (senão o projeto reaberto perde o grading) e preset antigo (sem as chaves)
// tem de manter os defaults do struct em vez de zerar.
void TestSerialization::clipAttrsRoundTripKeepsPeakyLook() {
    Clip c;
    c.peakyEnabled = true;
    c.peakyExposure = -0.4;
    c.peakyContrast = 1.35;
    c.peakySaturation = 0.5;
    c.peakyTeal = 0.12;
    c.peakyWarm = 0.07;
    c.peakyVignette = 0.45;
    c.peakyGrain = 0.06;

    const QJsonObject o = clipattrs::toJson(c);
    QVERIFY(o.contains(QStringLiteral("peakyEnabled")));
    QVERIFY(o.contains(QStringLiteral("peakyGrain")));

    Clip d;
    clipattrs::applyJson(d, o);
    QVERIFY(d.peakyEnabled);
    QVERIFY(qAbs(d.peakyExposure - (-0.4)) < 1e-9);
    QVERIFY(qAbs(d.peakyContrast - 1.35) < 1e-9);
    QVERIFY(qAbs(d.peakySaturation - 0.5) < 1e-9);
    QVERIFY(qAbs(d.peakyTeal - 0.12) < 1e-9);
    QVERIFY(qAbs(d.peakyWarm - 0.07) < 1e-9);
    QVERIFY(qAbs(d.peakyVignette - 0.45) < 1e-9);
    QVERIFY(qAbs(d.peakyGrain - 0.06) < 1e-9);

    // Preset legado: sem as chaves → defaults do struct (não zeros).
    Clip legacy;
    QJsonObject ol = clipattrs::toJson(c);
    ol.remove(QStringLiteral("peakyExposure"));
    ol.remove(QStringLiteral("peakyContrast"));
    ol.remove(QStringLiteral("peakySaturation"));
    ol.remove(QStringLiteral("peakyTeal"));
    ol.remove(QStringLiteral("peakyWarm"));
    ol.remove(QStringLiteral("peakyVignette"));
    ol.remove(QStringLiteral("peakyGrain"));
    Clip e;
    clipattrs::applyJson(e, ol);
    QVERIFY(qAbs(e.peakyExposure - (-0.25)) < 1e-9);
    QVERIFY(qAbs(e.peakyContrast - 1.25) < 1e-9);
    QVERIFY(qAbs(e.peakySaturation - 0.60) < 1e-9);
    QVERIFY(qAbs(e.peakyTeal - 0.08) < 1e-9);
    QVERIFY(qAbs(e.peakyWarm - 0.05) < 1e-9);
    QVERIFY(qAbs(e.peakyVignette - 0.35) < 1e-9);
    QVERIFY(qAbs(e.peakyGrain - 0.03) < 1e-9);

    // Valor fora da faixa é aparado na carga (arquivo corrompido/manual).
    Clip raw;
    QJsonObject oraw = clipattrs::toJson(c);
    oraw[QStringLiteral("peakyContrast")] = 99.0;
    clipattrs::applyJson(raw, oraw);
    QVERIFY(qAbs(raw.peakyContrast - 2.0) < 1e-9);
}

// O motion da máscara depende dos keyframes (kfCx, kfCy, kfRx, kfRy,
// kfRotation, kfFeather) sobreviverem ao round-trip e interpolarem no tempo.
// Sem isto, animar a máscara no Pantalone não teria efeito nem no preview nem na
// exportação (ambos leem cxAt(rel)/kfExpr). Cobre o fundamento do motion.
void TestSerialization::maskKeyframesRoundTripAndInterpolate() {
    Project p;
    MediaItem m;
    m.id = QStringLiteral("m1");
    m.filePath = QStringLiteral("/tmp/a.mp4");
    m.duration = 10.0;
    m.width = 1920;
    m.height = 1080;
    m.hasVideo = true;
    p.media.append(m);

    Track vt;
    vt.id = QStringLiteral("t1");
    vt.audio = false;

    Clip c;
    c.id = QStringLiteral("c1");
    c.mediaId = QStringLiteral("m1");
    c.pos = 0.0;
    c.dur = 8.0;
    Mask mk;
    mk.type = QStringLiteral("ellipse");
    mk.enabled = true;
    mk.invert = false;
    mk.cx = 0.2; mk.cy = 0.3; mk.rx = 0.4; mk.ry = 0.35;
    mk.rotation = 15.0; mk.feather = 0.05;
    Keyframe k0; k0.time = 0.0; k0.value = 0.2; k0.interp = KfLinear;
    Keyframe k1; k1.time = 2.0; k1.value = 0.8; k1.interp = KfLinear;
    mk.kfCx = {k0, k1};
    c.masks.append(mk);
    vt.clips.append(c);
    p.videoTracks.append(vt);

    Project q;
    q.fromJson(p.toJson());
    // Round-trip sem perda (máscara + keyframes incluídos).
    QCOMPARE(q.toJson(), p.toJson());

    const Clip& qc = q.videoTracks[0].clips[0];
    QVERIFY(qc.masks.size() == 1);
    const Mask& qm = qc.masks[0];
    QCOMPARE(qm.type, QStringLiteral("ellipse"));
    QCOMPARE(qm.kfCx.size(), 2);
    // No tempo exato do keyframe, o valor é o do keyframe.
    QVERIFY(qAbs(qm.cxAt(0.0) - 0.2) < 1e-6);
    QVERIFY(qAbs(qm.cxAt(2.0) - 0.8) < 1e-6);
    // Entre eles, interpola (não fica preso na base nem num dos extremos).
    const double mid = qm.cxAt(1.0);
    QVERIFY(mid > 0.2 && mid < 0.8);
    // Propriedades sem keyframe caem no valor base.
    QVERIFY(qAbs(qm.cyAt(1.0) - 0.3) < 1e-6);
    QVERIFY(qAbs(qm.rotAt(1.0) - 15.0) < 1e-6);
}

// Arquivos salvos entre 751cb21 (24/10) e esta correção gravaram a malha
// duplicada: applyJson() preenchia c.mesh e clipFromJson() anexava os mesmos
// pontos outra vez. O load tem de recuperar a primeira metade em vez de deixar
// 18 pontos num grid 3×3 (o que desliga hasMesh() e perde o warp).
void TestSerialization::legacyDoubledMeshIsRecovered() {
    QJsonObject o = makeProject().toJson();
    QJsonArray tracks = o["videoTracks"].toArray();
    QJsonObject track = tracks[0].toObject();
    QJsonArray clips = track["clips"].toArray();
    QJsonObject clip = clips[0].toObject();

    const QJsonArray mesh = clip["mesh"].toArray();
    QCOMPARE(mesh.size(), 9);
    QJsonArray doubled = mesh;
    for (const QJsonValue& v : mesh)
        doubled.append(v);
    clip["mesh"] = doubled;
    clips[0] = clip;
    track["clips"] = clips;
    tracks[0] = track;
    o["videoTracks"] = tracks;

    Project p;
    QVERIFY(p.fromJson(o));
    const Clip& c = p.videoTracks[0].clips[0];
    QCOMPARE(c.mesh.size(), 9);
    QVERIFY(c.hasMesh());
    QVERIFY(qAbs(c.mesh[4].x() - 0.60) < 1e-9);
    QVERIFY(qAbs(c.mesh[4].y() - 0.60) < 1e-9);
}

// Arquivos .Blanc 0.8 só tinham `transitionType`. Ao abrir, os parâmetros
// novos precisam cair nos defaults (sobreposição inteira, linear, direção 0,
// intensidade 0.5) — sem perder o tipo antigo.
void TestSerialization::legacyTransitionKeysKeepDefaults() {
    QJsonObject o = makeProject().toJson();
    QJsonArray tracks = o["videoTracks"].toArray();
    QJsonObject track = tracks[0].toObject();
    QJsonArray clips = track["clips"].toArray();
    QJsonObject clip = clips[0].toObject();

    clip["transitionType"] = QStringLiteral("wipeleft");
    clip.remove(QStringLiteral("transitionDuration"));
    clip.remove(QStringLiteral("transitionEasing"));
    clip.remove(QStringLiteral("transitionDirection"));
    clip.remove(QStringLiteral("transitionIntensity"));
    clips[0] = clip;
    track["clips"] = clips;
    tracks[0] = track;
    o["videoTracks"] = tracks;

    Project p;
    QVERIFY(p.fromJson(o));
    const Clip& c = p.videoTracks[0].clips[0];
    QCOMPARE(c.transition.type, QStringLiteral("wipeleft"));
    QCOMPARE(c.transition.duration, 0.0);
    QCOMPARE(c.transition.easing, int(transition::EaseLinear));
    QCOMPARE(c.transition.direction, int(transition::DirLeft));
    QVERIFY(qAbs(c.transition.intensity - 0.5) < 1e-9);
    // A chave legada continua sendo gravada (compatibilidade 0.8).
    const QJsonObject out = p.toJson();
    QCOMPARE(out["videoTracks"].toArray()[0].toObject()["clips"].toArray()[0]
                 .toObject()["transitionType"].toString(),
             QStringLiteral("wipeleft"));
}

// ── Tela de "mídia faltando" (relink estilo Vegas) ──────────────────────
// findMissingMedia varre o JSON ANTES do fromJson e reporta só o que não
// existe em disco: mídia gerada (isSolid) e caminho vazio nunca contam.
void TestSerialization::findMissingMediaDetectsGoneFiles() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString viva = dir.filePath(QStringLiteral("viva.mp4"));
    QFile f(viva);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("x");
    f.close();
    const QString morta = dir.filePath(QStringLiteral("morta.mp4"));

    Project p = makeProject(); // m1 = /tmp/video.mp4 (provavelmente ausente)
    MediaItem gerada;
    gerada.id = QStringLiteral("m5");
    gerada.isSolid = true;
    gerada.filePath = QString(); // gerada nunca tem arquivo
    p.media.append(gerada);
    MediaItem comArquivo;
    comArquivo.id = QStringLiteral("m6");
    comArquivo.filePath = viva;
    p.media.append(comArquivo);
    MediaItem sumiu;
    sumiu.id = QStringLiteral("m7");
    sumiu.filePath = morta;
    sumiu.name = QStringLiteral("sumiu");
    p.media.append(sumiu);

    const auto missing = Project::findMissingMedia(p.toJson());

    // Só a m7 (arquivo sumido) e a m1 (/tmp/video.mp4, se não existir) —
    // nem m5 (isSolid), nem m6 (arquivo vivo).
    QStringList ids;
    for (const auto& mm : missing) ids << mm.id;
    QVERIFY(ids.contains(QStringLiteral("m7")));
    QVERIFY(!ids.contains(QStringLiteral("m6")));
    QVERIFY(!ids.contains(QStringLiteral("m5")));
    for (const auto& mm : missing)
        QVERIFY2(!QFile::exists(mm.path),
                 qPrintable(QStringLiteral("reportado como ausente: %1")
                                .arg(mm.path)));
    // A m7 carrega o que a tela precisa exibir.
    bool achou = false;
    for (const auto& mm : missing)
        if (mm.id == QStringLiteral("m7")) {
            achou = true;
            QCOMPARE(mm.path, morta);
            QCOMPARE(mm.name, QStringLiteral("sumiu"));
        }
    QVERIFY(achou);
}

// relinkMedia re-aponta em lote por caminho antigo: o mesmo arquivo
// importado N vezes (vários MediaItem com o filePath igual) muda de uma
// vez; itens com outro caminho ficam intocados.
void TestSerialization::relinkMediaRewritesPathsInBatch() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString novo = dir.filePath(QStringLiteral("novo.mp4"));

    Project p = makeProject();
    MediaItem duplicada;
    duplicada.id = QStringLiteral("m8");
    duplicada.filePath = p.media[0].filePath; // mesmo path da m1
    p.media.append(duplicada);

    QJsonObject o = p.toJson();
    const QString antigo = o["media"].toArray()[0].toObject()["filePath"].toString();
    QVERIFY(!antigo.isEmpty());

    QHash<QString, QString> relinks;
    relinks.insert(antigo, novo);
    relinks.insert(QStringLiteral("/caminho/inexistente/x.mp4"),
                   QStringLiteral("/ignorado/y.mp4"));
    const int changed = Project::relinkMedia(o, relinks);

    QCOMPARE(changed, 2); // m1 e m8 (mesmo path) — o resto intocado
    const QJsonArray ma = o["media"].toArray();
    QCOMPARE(ma[0].toObject()["filePath"].toString(), novo);
    int iguais = 0;
    for (const QJsonValue& v : ma)
        if (v.toObject()["filePath"].toString() == novo) ++iguais;
    QCOMPARE(iguais, 2);
    // Relink vazio não mexe em nada.
    QCOMPARE(Project::relinkMedia(o, QHash<QString, QString>()), 0);
}

// removeMissingMedia tira da pool as mídias escolhidas e TODOS os clipes
// que usam elas (vídeo e áudio), sem deixar clipe órfão apontando pra
// arquivo apagado. Clipe de texto (sem mediaId) e mídia intocada ficam;
// id desconhecido não mexe em nada.
void TestSerialization::removeMissingMediaDropsMediaAndClips() {
    Project p = makeProject(); // m1 usada por c1 (vídeo) e ac1 (áudio)

    // Clipe que SOBREVIVE com um ângulo multicam apontando pra m1: o
    // ângulo sumido sai da lista, o clipe (mediaId m2) fica.
    Clip mc;
    mc.id = QStringLiteral("mc1");
    mc.mediaId = QStringLiteral("m2");
    mc.isMulticam = true;
    mc.multicamSources = QStringList{QStringLiteral("m1"), QStringLiteral("m2")};
    p.videoTracks[0].clips.append(mc);

    QJsonObject o = p.toJson();
    const int antes = o["media"].toArray().size();

    const int removed =
        Project::removeMissingMedia(o, QStringList{QStringLiteral("m1")});
    QCOMPARE(removed, 1);
    QCOMPARE(o["media"].toArray().size(), antes - 1);
    for (const QJsonValue& v : o["media"].toArray())
        QVERIFY(v.toObject()["id"].toString() != QStringLiteral("m1"));

    // Vídeo: c1 (mediaId m1) caiu; sobram o clipe de texto tc1 e o mc1,
    // este sem o ângulo que apontava pra m1.
    const QJsonArray vt = o["videoTracks"].toArray();
    const QJsonArray vc = vt[0].toObject()["clips"].toArray();
    QCOMPARE(vc.size(), 2);
    QStringList ids;
    for (const QJsonValue& v : vc) ids << v.toObject()["id"].toString();
    QVERIFY(ids.contains(QStringLiteral("tc1")));
    QVERIFY(ids.contains(QStringLiteral("mc1")));
    for (const QJsonValue& v : vc)
        if (v.toObject()["id"].toString() == QStringLiteral("mc1")) {
            const QJsonArray ms = v.toObject()["multicamSources"].toArray();
            QCOMPARE(ms.size(), 1);
            QCOMPARE(ms[0].toString(), QStringLiteral("m2"));
        }
    // Áudio: ac1 (mediaId m1) caiu e a faixa ficou sem clipes.
    QVERIFY(o["audioTracks"].toArray()[0].toObject()["clips"]
                .toArray().isEmpty());

    // Id desconhecido e lista vazia: nada muda.
    const QJsonObject intocado = o;
    QCOMPARE(Project::removeMissingMedia(o, QStringList{QStringLiteral("nope")}),
             0);
    QVERIFY(o == intocado);
    QCOMPARE(Project::removeMissingMedia(o, QStringList()), 0);
    QVERIFY(o == intocado);
}

QTEST_APPLESS_MAIN(TestSerialization)
#include "tst_serialization.moc"
