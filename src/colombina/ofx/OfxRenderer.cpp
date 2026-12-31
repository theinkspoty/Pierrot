// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "OfxRenderer.h"
#include "OfxHost.h"
#include "OfxPluginManager.h"
#include "colombina/models/Project.h"

#include <QDebug>
#include <QMutex>
#include <QMutexLocker>

// Cache estático de instâncias OFX por pluginId. O mutex protege o hash e a
// instância em uso: o preview (FrameWorker, thread de vídeo) e a exportação
// podem aplicar o mesmo pluginId ao mesmo tempo.
QHash<QString, OfxEffectInstance*> OfxRenderer::s_instanceCache;
QMutex OfxRenderer::s_cacheMutex;

void OfxRenderer::clearCache()
{
    QMutexLocker lock(&s_cacheMutex);
    OfxHostImpl& host = OfxHostImpl::instance();
    for (auto it = s_instanceCache.begin(); it != s_instanceCache.end(); ++it) {
        OfxEffectInstance* inst = it.value();
        if (inst) {
            host.destroyInstance(*inst);
            delete inst;
        }
    }
    s_instanceCache.clear();
}

QImage OfxRenderer::applyOfxEffects(const QImage& input,
                                     const QVector<OfxPluginInstance>& effects,
                                     const OfxPluginManager* manager,
                                     double time)
{
    if (input.isNull() || effects.isEmpty() || !manager)
        return input;

    QImage current = input;
    for (const OfxPluginInstance& fx : effects) {
        if (!fx.enabled) continue;
        current = applySingleOfx(current, fx, manager, time);
        if (current.isNull()) return input; // fallback
    }
    return current;
}

QImage OfxRenderer::applySingleOfx(const QImage& input,
                                    const OfxPluginInstance& effect,
                                    const OfxPluginManager* manager,
                                    double time)
{
    if (input.isNull() || !manager) return input;

    const OfxPluginLib* lib = manager->pluginLib(effect.pluginId);
    if (!lib || !lib->entry) {
        qWarning() << "[OFX] Plugin não carregado:" << effect.pluginId;
        return input;
    }

    // Serializa acesso ao cache/instância (preview × export podem coincidir).
    QMutexLocker lock(&s_cacheMutex);
    OfxHostImpl& host = OfxHostImpl::instance();

    OfxEffectInstance* inst = nullptr;
    auto cacheIt = s_instanceCache.find(effect.pluginId);
    if (cacheIt != s_instanceCache.end()) {
        inst = cacheIt.value();
    } else {
        inst = new OfxEffectInstance;
        host.initPlugin(*inst, lib->handle, lib->entry, effect.pluginId);

        if (!host.describe(*inst)) {
            qWarning() << "[OFX] Describe falhou para" << effect.pluginId;
            delete inst;
            return input;
        }
        if (!host.createInstance(*inst)) {
            qWarning() << "[OFX] createInstance falhou para" << effect.pluginId;
            delete inst;
            return input;
        }

        s_instanceCache[effect.pluginId] = inst;
    }

    for (const OfxParam& p : effect.params) {
        for (auto& iparam : inst->params) {
            if (iparam.name == p.key) {
                if (p.value.canConvert<double>() &&
                    (iparam.type == kOfxParamTypeDouble || iparam.type == kOfxParamTypeInteger)) {
                    iparam.doubleVal = p.value.toDouble();
                    iparam.intVal = p.value.toInt();
                } else if (p.value.canConvert<bool>() && iparam.type == kOfxParamTypeBoolean) {
                    iparam.boolVal = p.value.toBool();
                } else if (p.value.canConvert<int>() && iparam.type == kOfxParamTypeChoice) {
                    iparam.choiceVal = p.value.toInt();
                } else if (p.value.metaType().id() == QMetaType::QColor &&
                           (iparam.type == kOfxParamTypeRGB || iparam.type == kOfxParamTypeRGBA)) {
                    QColor c = p.value.value<QColor>();
                    iparam.r = c.redF();
                    iparam.g = c.greenF();
                    iparam.b = c.blueF();
                    iparam.a = c.alphaF();
                } else if (p.value.metaType().id() == QMetaType::QString &&
                           iparam.type == kOfxParamTypeString) {
                    iparam.stringVal = p.value.toString();
                } else if ((iparam.type == kOfxParamTypeDouble2D
                            || iparam.type == kOfxParamTypeInteger2D)
                           && p.value.canConvert<QString>()) {
                    // A6: o Express grava 2D como "x,y" (string). Não havia
                    // ramo 2D e toDouble("1,2") = 0 — o parâmetro saía
                    // sempre zerado no render. Parseamos aqui pra manter
                    // retrocompatível com o arquivo já salvo.
                    const QStringList parts =
                        p.value.toString().split(QLatin1Char(','));
                    iparam.x2 = parts.value(0).toDouble();
                    iparam.y2 = parts.value(1).toDouble();
                }
                break;
            }
        }
    }

    QImage output;
    bool ok = host.render(*inst, input, output, time, input.width(), input.height());

    if (!ok || output.isNull()) {
        qWarning() << "[OFX] Render falhou para" << effect.pluginId;
        return input;
    }

    // "O OFX não cai pra camada de baixo" (relato do usuário; o Vegas faz
    // igual — aqui é MELHOR): plugins opacos (ex.: NtscRs declara
    // OfxImageOpaque/RGB) reescrevem A=255 ou deixam o alpha da SAÍDA zerado
    // (o host pré-preenche transparente e o plugin só escreve RGB), e as
    // regiões transparentes criadas a montante (máscara/chroma/crop) viram
    // PRETO ou some tudo. Restaura o alfa da ENTRADA → o RGB do efeito
    // compõe de verdade com as camadas inferiores (preview E export: o bake
    // usa esta mesma função).
    // Limitação documentada: um OFX que CRIA alfa (keying) teria o alfa
    // sobrescrito — os plugins instalados hoje (Lainka, NtscRs) não criam.
    if (input.hasAlphaChannel() && output.size() == input.size()) {
        QImage outA = output.convertToFormat(QImage::Format_ARGB32);
        const QImage inA = input.convertToFormat(QImage::Format_ARGB32);
        // Diagnóstico ANTES da cópia (PIERROT_OFX_DEBUG=1): média de alfa da
        // ENTRADA e da SAÍDA bruta do plugin — se avgA(in)=0 o bug é UPSTREAM
        // (a camada chegou sem alfa) e não aqui; se avgA(out)=0 com avgA(in)
        // alto, é o plugin/host zerando (exatamente o que a cópia corrige).
        if (qEnvironmentVariableIsSet("PIERROT_OFX_DEBUG")) {
            const auto avgA = [](const QImage& im) -> int {
                qint64 s = 0;
                int n = 0;
                for (int y = 0; y < im.height(); y += 16)
                    for (int x = 0; x < im.width(); x += 16) {
                        s += qAlpha(im.pixel(x, y));
                        ++n;
                    }
                return n > 0 ? int(s / n) : -1;
            };
            qInfo().noquote()
                << QStringLiteral("[OFX] dbg inFmt=%1 inHasA=%2 outFmt=%3 "
                                  "avgA(in)=%4 avgA(outPlugin)=%5")
                       .arg(input.format())
                       .arg(input.hasAlphaChannel())
                       .arg(output.format())
                       .arg(avgA(input))
                       .arg(avgA(output));
        }
        // Cópia EXPLÍCITA canal a canal (linha a linha, respeitando stride):
        // não depende das pré-condições silenciosas de setAlphaChannel.
        for (int y = 0; y < outA.height(); ++y) {
            QRgb* o = reinterpret_cast<QRgb*>(outA.scanLine(y));
            const QRgb* i = reinterpret_cast<const QRgb*>(inA.scanLine(y));
            for (int x = 0; x < outA.width(); ++x)
                o[x] = (o[x] & 0x00FFFFFFu) | (i[x] & 0xFF000000u);
        }
        return outA.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    // Entrada SEM canal de alfa (ex.: RGB32 de imagem opaca): a camada é
    // opaca POR DEFINIÇÃO — força alpha=255 em toda a saída. Sem isto, o
    // alpha parcial/lixo que o plugin escrever (ou o transparente do
    // pré-fill do host) vale na composição = "a opacidade desceu" no clipe
    // de imagem com OFX (relato do usuário).
    if (output.size() == input.size()) {
        QImage outA = output.convertToFormat(QImage::Format_ARGB32);
        if (qEnvironmentVariableIsSet("PIERROT_OFX_DEBUG"))
            qInfo().noquote()
                << "[OFX] dbg entrada SEM canal de alfa, fmt ="
                << input.format() << "-> alpha forcado a 255";
        for (int y = 0; y < outA.height(); ++y) {
            QRgb* o = reinterpret_cast<QRgb*>(outA.scanLine(y));
            for (int x = 0; x < outA.width(); ++x)
                o[x] |= 0xFF000000u;
        }
        return outA.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    if (output.format() == QImage::Format_ARGB32_Premultiplied)
        return output;
    return output.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}
