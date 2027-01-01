// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QPointF>
#include <QStringList>
#include <QVariant>

#include "colombina/models/Project.h"

// Serialização somente dos atributos "coláveis" de um clipe — base do sistema
// de presets (estilo Vegas: Salvar/Aplicar preset) e útil para futuras
// operações de "paste attributes". Não inclui identidade (id, mediaId, pos,
// dur, grupo, texto): esses pertencem ao clipe, não ao preset.
namespace clipattrs {

inline QJsonArray kfArr(const QVector<Keyframe>& v) {
    QJsonArray a;
    for (const Keyframe& k : v) {
        QJsonObject o;
        o["t"] = k.time;
        o["v"] = k.value;
        o["i"] = k.interp;
        o["ox"] = k.ox; o["oy"] = k.oy;
        o["ix"] = k.ix; o["iy"] = k.iy;
        a.append(o);
    }
    return a;
}

inline QVector<Keyframe> kfVec(const QJsonValue& val) {
    QVector<Keyframe> v;
    const QJsonArray a = val.toArray();
    v.reserve(a.size());
    for (const QJsonValue& jv : a) {
        const QJsonObject o = jv.toObject();
        Keyframe k;
        k.time = o["t"].toDouble();
        k.value = o["v"].toDouble();
        k.interp = o["i"].toInt();
        k.ox = o["ox"].toDouble(); k.oy = o["oy"].toDouble();
        k.ix = o["ix"].toDouble(); k.iy = o["iy"].toDouble();
        v.append(k);
    }
    return v;
}

// Curvas da color grade: ["x,y", ...] — mesmo formato do save do projeto.
inline QJsonArray curveArr(const QVector<QPointF>& v) {
    QJsonArray a;
    for (const QPointF& p : v)
        a.append(QStringLiteral("%1,%2").arg(p.x()).arg(p.y()));
    return a;
}

inline QVector<QPointF> curveVec(const QJsonValue& val) {
    QVector<QPointF> pts;
    for (const QJsonValue& sv : val.toArray()) {
        const QStringList xy = sv.toString().split(QLatin1Char(','));
        if (xy.size() >= 2)
            pts.append(QPointF(xy[0].toDouble(), xy[1].toDouble()));
    }
    return pts;
}

inline QJsonArray meshArr(const QVector<QPointF>& v) {
    QJsonArray a;
    for (const QPointF& p : v) {
        QJsonArray qa;
        qa.append(p.x());
        qa.append(p.y());
        a.append(qa);
    }
    return a;
}

inline QVector<QPointF> meshVec(const QJsonValue& val) {
    QVector<QPointF> pts;
    for (const QJsonValue& pv : val.toArray()) {
        const QJsonArray qa = pv.toArray();
        if (qa.size() >= 2)
            pts.append(QPointF(qa.at(0).toDouble(), qa.at(1).toDouble()));
    }
    return pts;
}

inline QJsonObject toJson(const Clip& c) {
    QJsonObject o;
    o["volume"] = c.volume;
    o["opacity"] = c.opacity;
    o["fadeIn"] = c.fadeIn;
    o["fadeOut"] = c.fadeOut;
    o["speed"] = c.speed;
    // Mantém `transitionType` (compatibilidade com .Blanc 0.8) e grava os
    // parâmetros novos como chaves planas — leitores antigos ignoram o resto.
    o["transitionType"] = c.transition.type;
    o["transitionDuration"] = c.transition.duration;
    o["transitionEasing"] = c.transition.easing;
    o["transitionDirection"] = c.transition.direction;
    o["transitionIntensity"] = c.transition.intensity;

    o["brightness"] = c.brightness;
    o["contrast"] = c.contrast;
    o["saturation"] = c.saturation;
    o["blur"] = c.blur;
    o["grayscale"] = c.grayscale;
    o["chromaKey"] = c.chromaKey;
    o["chromaKeyColor"] = c.chromaKeyColor.name(QColor::HexArgb);
    o["chromaKeySimilarity"] = c.chromaKeySimilarity;
    o["chromaKeySoftness"] = c.chromaKeySoftness;
    o["chromaKeySpillSuppress"] = c.chromaKeySpillSuppress;
    o["filmGrain"] = c.filmGrain;
    o["filmGrainAmount"] = c.filmGrainAmount;
    o["filmGrainSize"] = c.filmGrainSize;
    o["psxEnabled"] = c.psxEnabled;
    o["psxDither"] = c.psxDither;
    o["psxBits"] = c.psxBits;
    o["liftR"] = c.liftR; o["liftG"] = c.liftG; o["liftB"] = c.liftB;
    o["gammaR"] = c.gammaR; o["gammaG"] = c.gammaG; o["gammaB"] = c.gammaB;
    o["gainR"] = c.gainR; o["gainG"] = c.gainG; o["gainB"] = c.gainB;
    o["cgExposure"] = c.cgExposure;
    o["cgContrast"] = c.cgContrast;
    o["cgHighlights"] = c.cgHighlights;
    o["cgShadows"] = c.cgShadows;
    o["cgWhites"] = c.cgWhites;
    o["cgBlacks"] = c.cgBlacks;
    o["cgSaturation"] = c.cgSaturation;
    o["cgVibrance"] = c.cgVibrance;
    o["cgTemperature"] = c.cgTemperature;
    o["cgTint"] = c.cgTint;
    o["cgFadedFilm"] = c.cgFadedFilm;
    o["cgSharpen"] = c.cgSharpen;
    o["cgVignette"] = c.cgVignette;
    o["cgVignetteFeather"] = c.cgVignetteFeather;
    o["cgBlend"] = c.cgBlend;
    o["cgLutStrength"] = c.cgLutStrength;
    o["cgLutPath"] = c.cgLutPath;
    o["cgMasterCurve"] = curveArr(c.cgMasterCurve);
    o["cgRCurve"] = curveArr(c.cgRCurve);
    o["cgGCurve"] = curveArr(c.cgGCurve);
    o["cgBCurve"] = curveArr(c.cgBCurve);

    o["lainkaEnabled"] = c.lainkaEnabled;
    o["lainkaSkip"] = c.lainkaSkip;
    o["lainkaJitterPos"] = c.lainkaJitterPos;
    o["lainkaJitterRot"] = c.lainkaJitterRot;
    o["lainkaJitterScale"] = c.lainkaJitterScale;
    o["lainkaFlicker"] = c.lainkaFlicker;
    o["lainkaFlickerSpeed"] = c.lainkaFlickerSpeed;
    o["lainkaWarpAmount"] = c.lainkaWarpAmount;
    o["lainkaWarpSpeed"] = c.lainkaWarpSpeed;
    o["lainkaWarpGrid"] = c.lainkaWarpGrid;
    o["lainkaOnionSkin"] = c.lainkaOnionSkin;
    o["lainkaDustAmount"] = c.lainkaDustAmount;
    o["lainkaScratchAmount"] = c.lainkaScratchAmount;
    o["lainkaTargetFps"] = c.lainkaTargetFps;
    o["lainkaMotionBlur"] = c.lainkaMotionBlur;
    o["lainkaOpacity"] = c.lainkaOpacity;
    o["lainkaAntialias"] = c.lainkaAntialias;
    o["lainkaHold"] = c.lainkaHold;
    o["lainkaStutter"] = c.lainkaStutter;
    o["lainkaPosterize"] = c.lainkaPosterize;
    o["lainkaColorShift"] = c.lainkaColorShift;
    o["lainkaGate"] = c.lainkaGate;

    o["waveEnabled"] = c.waveEnabled;
    o["waveAmplitude"] = c.waveAmplitude;
    o["waveWavelength"] = c.waveWavelength;
    o["waveSpeed"] = c.waveSpeed;
    o["waveVertical"] = c.waveVertical;
    o["tvEnabled"] = c.tvEnabled;
    o["tvScanlines"] = c.tvScanlines;
    o["tvRoll"] = c.tvRoll;
    o["tvJitter"] = c.tvJitter;
    o["tvNoise"] = c.tvNoise;
    o["tvAberration"] = c.tvAberration;
    o["tvFlicker"] = c.tvFlicker;
    o["vhsEnabled"] = c.vhsEnabled;
    o["vhsTracking"] = c.vhsTracking;
    o["vhsDropout"] = c.vhsDropout;
    o["vhsBleed"] = c.vhsBleed;
    o["vhsWow"] = c.vhsWow;
    o["vhsHeadSwitch"] = c.vhsHeadSwitch;
    o["vhsOsd"] = c.vhsOsd;
    o["gbEnabled"] = c.gbEnabled;
    o["gbPalette"] = c.gbPalette;
    o["gbAmount"] = c.gbAmount;
    o["ghostEnabled"] = c.ghostEnabled;
    o["ghostStrength"] = c.ghostStrength;
    o["ghostThreshold"] = c.ghostThreshold;
    o["interlaceEnabled"] = c.interlaceEnabled;
    o["interlaceAmount"] = c.interlaceAmount;
    o["lowResEnabled"] = c.lowResEnabled;
    o["lowResWidth"] = c.lowResWidth;
    o["glowEnabled"] = c.glowEnabled;
    o["glowRadius"] = c.glowRadius;
    o["glowStrength"] = c.glowStrength;
    o["glowThreshold"] = c.glowThreshold;
    o["flickerEnabled"] = c.flickerEnabled;
    o["flickerAmount"] = c.flickerAmount;
    o["flickerSpeed"] = c.flickerSpeed;
    o["particlesEnabled"] = c.particlesEnabled;
    o["particlesType"] = c.particlesType;
    o["particlesAmount"] = c.particlesAmount;
    o["particlesSpeed"] = c.particlesSpeed;
    o["particlesSize"] = c.particlesSize;
    o["particlesDirection"] = c.particlesDirection;
    o["peakyEnabled"] = c.peakyEnabled;
    o["peakyExposure"] = c.peakyExposure;
    o["peakyContrast"] = c.peakyContrast;
    o["peakySaturation"] = c.peakySaturation;
    o["peakyTeal"] = c.peakyTeal;
    o["peakyWarm"] = c.peakyWarm;
    o["peakyVignette"] = c.peakyVignette;
    o["peakyGrain"] = c.peakyGrain;

    o["motionEnabled"] = c.motionEnabled;
    o["motionAmount"] = c.motionAmount;
    o["motionAngle"] = c.motionAngle;
    o["motionSamples"] = c.motionSamples;

    o["tx"] = c.tx;
    o["ty"] = c.ty;
    o["scale"] = c.scale;
    o["scaleX"] = c.scaleX;
    o["scaleY"] = c.scaleY;
    o["rotation"] = c.rotation;
    o["anchorX"] = c.anchorX;
    o["anchorY"] = c.anchorY;

    // Transform 3D (dock Pivot) e malha de deformação.
    o["clipZ"] = c.clipZ;
    o["clipRotX"] = c.clipRotX;
    o["clipRotY"] = c.clipRotY;
    o["meshCols"] = c.meshCols;
    o["meshRows"] = c.meshRows;
    o["mesh"] = meshArr(c.mesh);

    o["cropL"] = c.cropL;
    o["cropR"] = c.cropR;
    o["cropT"] = c.cropT;
    o["cropB"] = c.cropB;

    o["eqLow"] = c.eqLow;
    o["eqMid"] = c.eqMid;
    o["eqHigh"] = c.eqHigh;
    o["denoise"] = c.denoise;
    o["denoiseAmount"] = c.denoiseAmount;
    o["normalize"] = c.normalize;
    o["invertPhase"] = c.invertPhase;
    o["reverb"] = c.reverb;
    o["reverbMix"] = c.reverbMix;
    o["reverbSize"] = c.reverbSize;
    o["lsReverb"] = c.lsReverb;
    o["lsReverbMix"] = c.lsReverbMix;
    o["lsReverbSize"] = c.lsReverbSize;
    o["pitch"] = c.pitch;
    o["pitchCents"] = c.pitchCents;

    QJsonArray ofxArr;
    for (const OfxPluginInstance& fx : c.ofxFx) {
        QJsonObject fxo;
        fxo["pluginId"] = fx.pluginId;
        fxo["enabled"] = fx.enabled;
        QJsonArray pArr;
        for (const OfxParam& p : fx.params) {
            QJsonObject po;
            po["key"] = p.key;
            if (p.value.metaType().id() == QMetaType::QColor)
                po["value"] = p.value.value<QColor>().name(QColor::HexArgb);
            else
                po["value"] = QJsonValue::fromVariant(p.value);
            pArr.append(po);
        }
        fxo["params"] = pArr;
        ofxArr.append(fxo);
    }
    o["ofxFx"] = ofxArr;

    QJsonArray f0rArr;
    for (const Frei0rEffect& fx : c.frei0rFx) {
        QJsonObject fxo;
        fxo["pluginName"] = fx.pluginName;
        fxo["enabled"] = fx.enabled;
        QJsonArray vArr;
        for (double v : fx.values) vArr.append(v);
        fxo["values"] = vArr;
        QJsonArray cArr;
        for (const QColor& col : fx.colors) cArr.append(col.name(QColor::HexArgb));
        fxo["colors"] = cArr;
        f0rArr.append(fxo);
    }
    o["frei0rFx"] = f0rArr;

    o["kfOpacity"] = kfArr(c.kfOpacity);
    o["kfVolume"] = kfArr(c.kfVolume);
    o["kfTx"] = kfArr(c.kfTx);
    o["kfTy"] = kfArr(c.kfTy);
    o["kfScale"] = kfArr(c.kfScale);
    o["kfRotation"] = kfArr(c.kfRotation);
    o["kfScaleX"] = kfArr(c.kfScaleX);
    o["kfScaleY"] = kfArr(c.kfScaleY);
    o["kfAnchorX"] = kfArr(c.kfAnchorX);
    o["kfAnchorY"] = kfArr(c.kfAnchorY);
    o["kfCropL"] = kfArr(c.kfCropL);
    o["kfCropR"] = kfArr(c.kfCropR);
    o["kfCropT"] = kfArr(c.kfCropT);
    o["kfCropB"] = kfArr(c.kfCropB);
    // Animador de texto (TextAnimator) — ver Project.h.
    o["textAnimOn"] = c.textAnim.on;
    o["textAnimProp"] = c.textAnim.property;
    o["textAnimBase"] = c.textAnim.basedOn;
    o["textAnimAmount"] = c.textAnim.amount;
    o["textAnimRangeIn"] = c.textAnim.rangeIn;
    o["textAnimRangeOut"] = c.textAnim.rangeOut;
    o["textAnimRandom"] = c.textAnim.randomize;
    o["kfTextOffset"] = kfArr(c.kfTextOffset);
    o["kfSpeed"] = kfArr(c.kfSpeed);
    o["kfClipZ"] = kfArr(c.kfClipZ);
    o["kfClipRotX"] = kfArr(c.kfClipRotX);
    o["kfClipRotY"] = kfArr(c.kfClipRotY);
    return o;
}

// Aplica somente as chaves presentes em `o` — presets salvos por versões
// diferentes do app não quebram clipes antigos.
inline void applyJson(Clip& c, const QJsonObject& o) {
    auto key = [&o](const char* k) { return o.contains(QLatin1String(k)); };
    auto d = [&o](const char* k, double fallback) { return o[QLatin1String(k)].toDouble(fallback); };
    auto b = [&o](const char* k, bool fallback) { return o[QLatin1String(k)].toBool(fallback); };

    if (key("volume")) c.volume = d("volume", c.volume);
    if (key("opacity")) c.opacity = d("opacity", c.opacity);
    if (key("fadeIn")) c.fadeIn = d("fadeIn", c.fadeIn);
    if (key("fadeOut")) c.fadeOut = d("fadeOut", c.fadeOut);
    if (key("speed")) c.speed = d("speed", c.speed);
    if (key("transitionType")) c.transition.type = o["transitionType"].toString();
    if (key("transitionDuration"))
        c.transition.duration = std::max(0.0, d("transitionDuration", 0.0));
    if (key("transitionEasing"))
        c.transition.easing = std::clamp(o["transitionEasing"].toInt(0), 0, 3);
    if (key("transitionDirection"))
        c.transition.direction = std::clamp(o["transitionDirection"].toInt(0), 0, 3);
    if (key("transitionIntensity"))
        c.transition.intensity = std::clamp(d("transitionIntensity", 0.5), 0.0, 1.0);

    if (key("brightness")) c.brightness = d("brightness", c.brightness);
    if (key("contrast")) c.contrast = d("contrast", c.contrast);
    if (key("saturation")) c.saturation = d("saturation", c.saturation);
    if (key("blur")) c.blur = d("blur", c.blur);
    if (key("grayscale")) c.grayscale = b("grayscale", c.grayscale);
    if (key("chromaKey")) c.chromaKey = b("chromaKey", c.chromaKey);
    if (key("chromaKeyColor")) {
        const QString sc = o["chromaKeyColor"].toString();
        if (QColor::isValidColorName(sc)) c.chromaKeyColor = QColor(sc);
    }
    if (key("chromaKeySimilarity")) c.chromaKeySimilarity = d("chromaKeySimilarity", c.chromaKeySimilarity);
    if (key("chromaKeySoftness")) c.chromaKeySoftness = d("chromaKeySoftness", c.chromaKeySoftness);
    if (key("chromaKeySpillSuppress")) c.chromaKeySpillSuppress = d("chromaKeySpillSuppress", c.chromaKeySpillSuppress);
    if (key("filmGrain")) c.filmGrain = b("filmGrain", c.filmGrain);
    if (key("filmGrainAmount")) c.filmGrainAmount = d("filmGrainAmount", c.filmGrainAmount);
    if (key("filmGrainSize")) c.filmGrainSize = qBound(1, o["filmGrainSize"].toInt(c.filmGrainSize), 4);
    if (key("psxEnabled")) c.psxEnabled = b("psxEnabled", c.psxEnabled);
    if (key("psxDither")) c.psxDither = d("psxDither", c.psxDither);
    if (key("psxBits")) c.psxBits = qBound(3, o["psxBits"].toInt(c.psxBits), 8);
    if (key("liftR")) c.liftR = d("liftR", c.liftR);
    if (key("liftG")) c.liftG = d("liftG", c.liftG);
    if (key("liftB")) c.liftB = d("liftB", c.liftB);
    if (key("gammaR")) c.gammaR = d("gammaR", c.gammaR);
    if (key("gammaG")) c.gammaG = d("gammaG", c.gammaG);
    if (key("gammaB")) c.gammaB = d("gammaB", c.gammaB);
    if (key("gainR")) c.gainR = d("gainR", c.gainR);
    if (key("gainG")) c.gainG = d("gainG", c.gainG);
    if (key("gainB")) c.gainB = d("gainB", c.gainB);
    if (key("cgExposure")) c.cgExposure = d("cgExposure", c.cgExposure);
    if (key("cgContrast")) c.cgContrast = d("cgContrast", c.cgContrast);
    if (key("cgHighlights")) c.cgHighlights = d("cgHighlights", c.cgHighlights);
    if (key("cgShadows")) c.cgShadows = d("cgShadows", c.cgShadows);
    if (key("cgWhites")) c.cgWhites = d("cgWhites", c.cgWhites);
    if (key("cgBlacks")) c.cgBlacks = d("cgBlacks", c.cgBlacks);
    if (key("cgSaturation")) c.cgSaturation = d("cgSaturation", c.cgSaturation);
    if (key("cgVibrance")) c.cgVibrance = d("cgVibrance", c.cgVibrance);
    if (key("cgTemperature")) c.cgTemperature = d("cgTemperature", c.cgTemperature);
    if (key("cgTint")) c.cgTint = d("cgTint", c.cgTint);
    if (key("cgFadedFilm")) c.cgFadedFilm = d("cgFadedFilm", c.cgFadedFilm);
    if (key("cgSharpen")) c.cgSharpen = d("cgSharpen", c.cgSharpen);
    if (key("cgVignette")) c.cgVignette = d("cgVignette", c.cgVignette);
    if (key("cgVignetteFeather")) c.cgVignetteFeather = d("cgVignetteFeather", c.cgVignetteFeather);
    if (key("cgBlend")) c.cgBlend = d("cgBlend", c.cgBlend);
    if (key("cgLutStrength")) c.cgLutStrength = d("cgLutStrength", c.cgLutStrength);
    if (key("cgLutPath")) c.cgLutPath = o["cgLutPath"].toString(c.cgLutPath);
    if (key("cgMasterCurve")) c.cgMasterCurve = curveVec(o["cgMasterCurve"]);
    if (key("cgRCurve")) c.cgRCurve = curveVec(o["cgRCurve"]);
    if (key("cgGCurve")) c.cgGCurve = curveVec(o["cgGCurve"]);
    if (key("cgBCurve")) c.cgBCurve = curveVec(o["cgBCurve"]);

    if (key("lainkaEnabled")) c.lainkaEnabled = b("lainkaEnabled", c.lainkaEnabled);
    if (key("lainkaSkip")) c.lainkaSkip = qMax(1, o["lainkaSkip"].toInt(c.lainkaSkip));
    if (key("lainkaJitterPos")) c.lainkaJitterPos = d("lainkaJitterPos", c.lainkaJitterPos);
    if (key("lainkaJitterRot")) c.lainkaJitterRot = d("lainkaJitterRot", c.lainkaJitterRot);
    if (key("lainkaJitterScale")) c.lainkaJitterScale = d("lainkaJitterScale", c.lainkaJitterScale);
    if (key("lainkaFlicker")) c.lainkaFlicker = d("lainkaFlicker", c.lainkaFlicker);
    if (key("lainkaFlickerSpeed")) c.lainkaFlickerSpeed = d("lainkaFlickerSpeed", c.lainkaFlickerSpeed);
    if (key("lainkaWarpAmount")) c.lainkaWarpAmount = d("lainkaWarpAmount", c.lainkaWarpAmount);
    if (key("lainkaWarpSpeed")) c.lainkaWarpSpeed = d("lainkaWarpSpeed", c.lainkaWarpSpeed);
    if (key("lainkaWarpGrid")) c.lainkaWarpGrid = qBound(4, o["lainkaWarpGrid"].toInt(c.lainkaWarpGrid), 64);
    if (key("lainkaOnionSkin")) c.lainkaOnionSkin = d("lainkaOnionSkin", c.lainkaOnionSkin);
    if (key("lainkaDustAmount")) c.lainkaDustAmount = d("lainkaDustAmount", c.lainkaDustAmount);
    if (key("lainkaScratchAmount")) c.lainkaScratchAmount = d("lainkaScratchAmount", c.lainkaScratchAmount);
    if (key("lainkaTargetFps")) c.lainkaTargetFps = qMax(1, o["lainkaTargetFps"].toInt(c.lainkaTargetFps));
    if (key("lainkaMotionBlur")) c.lainkaMotionBlur = d("lainkaMotionBlur", c.lainkaMotionBlur);
    if (key("lainkaOpacity")) c.lainkaOpacity = d("lainkaOpacity", c.lainkaOpacity);
    if (key("lainkaAntialias")) c.lainkaAntialias = o["lainkaAntialias"].toInt(c.lainkaAntialias);
    if (key("lainkaHold")) c.lainkaHold = qMax(0, qMin(6, o["lainkaHold"].toInt(c.lainkaHold)));
    if (key("lainkaStutter")) c.lainkaStutter = d("lainkaStutter", c.lainkaStutter);
    if (key("lainkaPosterize")) c.lainkaPosterize = qMax(0, qMin(8, o["lainkaPosterize"].toInt(c.lainkaPosterize)));
    if (key("lainkaColorShift")) c.lainkaColorShift = d("lainkaColorShift", c.lainkaColorShift);
    if (key("lainkaGate")) c.lainkaGate = d("lainkaGate", c.lainkaGate);

    if (key("waveEnabled")) c.waveEnabled = b("waveEnabled", c.waveEnabled);
    if (key("waveAmplitude")) c.waveAmplitude = d("waveAmplitude", c.waveAmplitude);
    if (key("waveWavelength")) c.waveWavelength = d("waveWavelength", c.waveWavelength);
    if (key("waveSpeed")) c.waveSpeed = d("waveSpeed", c.waveSpeed);
    if (key("waveVertical")) c.waveVertical = d("waveVertical", c.waveVertical);
    if (key("tvEnabled")) c.tvEnabled = b("tvEnabled", c.tvEnabled);
    if (key("tvScanlines")) c.tvScanlines = d("tvScanlines", c.tvScanlines);
    if (key("tvRoll")) c.tvRoll = d("tvRoll", c.tvRoll);
    if (key("tvJitter")) c.tvJitter = d("tvJitter", c.tvJitter);
    if (key("tvNoise")) c.tvNoise = d("tvNoise", c.tvNoise);
    if (key("tvAberration")) c.tvAberration = d("tvAberration", c.tvAberration);
    if (key("tvFlicker")) c.tvFlicker = d("tvFlicker", c.tvFlicker);
    if (key("vhsEnabled")) c.vhsEnabled = b("vhsEnabled", c.vhsEnabled);
    if (key("vhsTracking")) c.vhsTracking = d("vhsTracking", c.vhsTracking);
    if (key("vhsDropout")) c.vhsDropout = d("vhsDropout", c.vhsDropout);
    if (key("vhsBleed")) c.vhsBleed = d("vhsBleed", c.vhsBleed);
    if (key("vhsWow")) c.vhsWow = d("vhsWow", c.vhsWow);
    if (key("vhsHeadSwitch")) c.vhsHeadSwitch = b("vhsHeadSwitch", c.vhsHeadSwitch);
    if (key("vhsOsd")) c.vhsOsd = b("vhsOsd", c.vhsOsd);
    if (key("gbEnabled")) c.gbEnabled = b("gbEnabled", c.gbEnabled);
    if (key("gbPalette")) c.gbPalette = qBound(0, o["gbPalette"].toInt(c.gbPalette), 4);
    if (key("gbAmount")) c.gbAmount = d("gbAmount", c.gbAmount);
    if (key("ghostEnabled")) c.ghostEnabled = b("ghostEnabled", c.ghostEnabled);
    if (key("ghostStrength")) c.ghostStrength = d("ghostStrength", c.ghostStrength);
    if (key("ghostThreshold")) c.ghostThreshold = d("ghostThreshold", c.ghostThreshold);
    if (key("interlaceEnabled")) c.interlaceEnabled = b("interlaceEnabled", c.interlaceEnabled);
    if (key("interlaceAmount")) c.interlaceAmount = d("interlaceAmount", c.interlaceAmount);
    if (key("lowResEnabled")) c.lowResEnabled = b("lowResEnabled", c.lowResEnabled);
    if (key("lowResWidth")) c.lowResWidth = qBound(64, o["lowResWidth"].toInt(c.lowResWidth), 1280);
    if (key("glowEnabled")) c.glowEnabled = b("glowEnabled", c.glowEnabled);
    if (key("glowRadius")) c.glowRadius = d("glowRadius", c.glowRadius);
    if (key("glowStrength")) c.glowStrength = d("glowStrength", c.glowStrength);
    if (key("glowThreshold")) c.glowThreshold = d("glowThreshold", c.glowThreshold);
    if (key("flickerEnabled")) c.flickerEnabled = b("flickerEnabled", c.flickerEnabled);
    if (key("flickerAmount")) c.flickerAmount = d("flickerAmount", c.flickerAmount);
    if (key("flickerSpeed")) c.flickerSpeed = d("flickerSpeed", c.flickerSpeed);
    if (key("particlesEnabled")) c.particlesEnabled = b("particlesEnabled", c.particlesEnabled);
    if (key("particlesType")) c.particlesType = qBound(0, o["particlesType"].toInt(c.particlesType), 5);
    if (key("particlesAmount")) c.particlesAmount = d("particlesAmount", c.particlesAmount);
    if (key("particlesSpeed")) c.particlesSpeed = d("particlesSpeed", c.particlesSpeed);
    if (key("particlesSize")) c.particlesSize = d("particlesSize", c.particlesSize);
    if (key("particlesDirection")) c.particlesDirection = d("particlesDirection", c.particlesDirection);
    if (key("peakyEnabled")) c.peakyEnabled = b("peakyEnabled", c.peakyEnabled);
    if (key("peakyExposure")) c.peakyExposure = qBound(-1.0, d("peakyExposure", c.peakyExposure), 1.0);
    if (key("peakyContrast")) c.peakyContrast = qBound(0.5, d("peakyContrast", c.peakyContrast), 2.0);
    if (key("peakySaturation")) c.peakySaturation = qBound(0.0, d("peakySaturation", c.peakySaturation), 1.0);
    if (key("peakyTeal")) c.peakyTeal = qBound(0.0, d("peakyTeal", c.peakyTeal), 0.5);
    if (key("peakyWarm")) c.peakyWarm = qBound(0.0, d("peakyWarm", c.peakyWarm), 0.4);
    if (key("peakyVignette")) c.peakyVignette = qBound(0.0, d("peakyVignette", c.peakyVignette), 1.0);
    if (key("peakyGrain")) c.peakyGrain = qBound(0.0, d("peakyGrain", c.peakyGrain), 0.2);

    if (key("motionEnabled")) c.motionEnabled = b("motionEnabled", c.motionEnabled);
    if (key("motionAmount")) c.motionAmount = d("motionAmount", c.motionAmount);
    if (key("motionAngle")) c.motionAngle = d("motionAngle", c.motionAngle);
    if (key("motionSamples")) c.motionSamples = qBound(1, o["motionSamples"].toInt(c.motionSamples), 32);

    if (key("tx")) c.tx = d("tx", c.tx);
    if (key("ty")) c.ty = d("ty", c.ty);
    if (key("scale")) c.scale = d("scale", c.scale);
    if (key("scaleX")) c.scaleX = d("scaleX", c.scaleX);
    if (key("scaleY")) c.scaleY = d("scaleY", c.scaleY);
    if (key("rotation")) c.rotation = d("rotation", c.rotation);
    if (key("anchorX")) c.anchorX = d("anchorX", c.anchorX);
    if (key("anchorY")) c.anchorY = d("anchorY", c.anchorY);

    if (key("clipZ")) c.clipZ = d("clipZ", c.clipZ);
    if (key("clipRotX")) c.clipRotX = d("clipRotX", c.clipRotX);
    if (key("clipRotY")) c.clipRotY = d("clipRotY", c.clipRotY);
    if (key("meshCols")) c.meshCols = qMax(2, o["meshCols"].toInt(c.meshCols));
    if (key("meshRows")) c.meshRows = qMax(2, o["meshRows"].toInt(c.meshRows));
    if (key("mesh")) c.mesh = meshVec(o["mesh"]);

    if (key("cropL")) c.cropL = d("cropL", c.cropL);
    if (key("cropR")) c.cropR = d("cropR", c.cropR);
    if (key("cropT")) c.cropT = d("cropT", c.cropT);
    if (key("cropB")) c.cropB = d("cropB", c.cropB);

    if (key("eqLow")) c.eqLow = d("eqLow", c.eqLow);
    if (key("eqMid")) c.eqMid = d("eqMid", c.eqMid);
    if (key("eqHigh")) c.eqHigh = d("eqHigh", c.eqHigh);
    if (key("denoise")) c.denoise = b("denoise", c.denoise);
    if (key("denoiseAmount")) c.denoiseAmount = d("denoiseAmount", c.denoiseAmount);
    if (key("normalize")) c.normalize = b("normalize", c.normalize);
    if (key("invertPhase")) c.invertPhase = b("invertPhase", c.invertPhase);
    if (key("reverb")) c.reverb = b("reverb", c.reverb);
    if (key("reverbMix")) c.reverbMix = d("reverbMix", c.reverbMix);
    if (key("reverbSize")) c.reverbSize = d("reverbSize", c.reverbSize);
    if (key("lsReverb")) c.lsReverb = b("lsReverb", c.lsReverb);
    if (key("lsReverbMix")) c.lsReverbMix = d("lsReverbMix", c.lsReverbMix);
    if (key("lsReverbSize")) c.lsReverbSize = d("lsReverbSize", c.lsReverbSize);
    if (key("pitch")) c.pitch = b("pitch", c.pitch);
    if (key("pitchCents")) c.pitchCents = d("pitchCents", c.pitchCents);

    if (key("ofxFx")) {
        c.ofxFx.clear();
        const QJsonArray ofxArr = o["ofxFx"].toArray();
        for (const QJsonValue& jv : ofxArr) {
            const QJsonObject fxo = jv.toObject();
            OfxPluginInstance fx;
            fx.pluginId = fxo["pluginId"].toString();
            fx.enabled = fxo["enabled"].toBool();
            for (const QJsonValue& pv : fxo["params"].toArray()) {
                const QJsonObject po = pv.toObject();
                OfxParam p;
                p.key = po["key"].toString();
                const QJsonValue val = po["value"];
                if (val.isString()) {
                    const QString s = val.toString();
                    if (QColor::isValidColorName(s) && s.startsWith('#') && s.length() == 9)
                        p.value = QColor(s);  // HexArgb
                    else
                        p.value = s;
                } else if (val.isDouble()) {
                    p.value = val.toDouble();
                } else if (val.isBool()) {
                    p.value = val.toBool();
                }
                fx.params.append(p);
            }
            c.ofxFx.append(fx);
        }
    }

    if (key("frei0rFx")) {
        c.frei0rFx.clear();
        const QJsonArray f0rArr = o["frei0rFx"].toArray();
        for (const QJsonValue& jv : f0rArr) {
            const QJsonObject fxo = jv.toObject();
            Frei0rEffect fx;
            fx.pluginName = fxo["pluginName"].toString();
            fx.enabled = fxo["enabled"].toBool(true);
            for (const QJsonValue& vv : fxo["values"].toArray())
                fx.values.append(vv.toDouble(0.0));
            for (const QJsonValue& cv : fxo["colors"].toArray()) {
                const QString s = cv.toString();
                fx.colors.append(QColor::isValidColorName(s) ? QColor(s) : QColor());
            }
            c.frei0rFx.append(fx);
        }
    }

    if (key("kfOpacity")) c.kfOpacity = kfVec(o["kfOpacity"]);
    if (key("kfVolume")) c.kfVolume = kfVec(o["kfVolume"]);
    if (key("kfTx")) c.kfTx = kfVec(o["kfTx"]);
    if (key("kfTy")) c.kfTy = kfVec(o["kfTy"]);
    if (key("kfScale")) c.kfScale = kfVec(o["kfScale"]);
    if (key("kfRotation")) c.kfRotation = kfVec(o["kfRotation"]);
    if (key("kfScaleX")) c.kfScaleX = kfVec(o["kfScaleX"]);
    if (key("kfScaleY")) c.kfScaleY = kfVec(o["kfScaleY"]);
    if (key("kfAnchorX")) c.kfAnchorX = kfVec(o["kfAnchorX"]);
    if (key("kfAnchorY")) c.kfAnchorY = kfVec(o["kfAnchorY"]);
    if (key("kfCropL")) c.kfCropL = kfVec(o["kfCropL"]);
    if (key("kfCropR")) c.kfCropR = kfVec(o["kfCropR"]);
    if (key("kfCropT")) c.kfCropT = kfVec(o["kfCropT"]);
    if (key("kfCropB")) c.kfCropB = kfVec(o["kfCropB"]);
    if (key("textAnimOn")) c.textAnim.on = o["textAnimOn"].toBool(false);
    if (key("textAnimProp"))
        c.textAnim.property = o["textAnimProp"].toInt(TextAnimOpacity);
    if (key("textAnimBase"))
        c.textAnim.basedOn = o["textAnimBase"].toInt(TextAnimChars);
    if (key("textAnimAmount")) c.textAnim.amount = o["textAnimAmount"].toDouble(1.0);
    if (key("textAnimRangeIn")) c.textAnim.rangeIn = o["textAnimRangeIn"].toDouble(0.0);
    if (key("textAnimRangeOut")) c.textAnim.rangeOut = o["textAnimRangeOut"].toDouble(1.0);
    if (key("textAnimRandom")) c.textAnim.randomize = o["textAnimRandom"].toBool(false);
    if (key("kfTextOffset")) c.kfTextOffset = kfVec(o["kfTextOffset"]);
    if (key("kfSpeed")) c.kfSpeed = kfVec(o["kfSpeed"]);
    if (key("kfClipZ")) c.kfClipZ = kfVec(o["kfClipZ"]);
    if (key("kfClipRotX")) c.kfClipRotX = kfVec(o["kfClipRotX"]);
    if (key("kfClipRotY")) c.kfClipRotY = kfVec(o["kfClipRotY"]);
}

} // namespace clipattrs