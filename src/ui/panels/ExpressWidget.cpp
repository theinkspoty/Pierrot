// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/panels/ExpressWidget.h"
#include "ui/panels/EffectsWidget.h"
#include "colombina/models/Project.h"
#include "colombina/frei0r/Frei0rPluginManager.h"
#include "ui/core/Theme.h"

#include <ofxParam.h>

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTabWidget>
#include <QScrollArea>
#include <QLabel>
#include <QSlider>
#include <QCheckBox>
#include <QPushButton>
#include <QFormLayout>
#include <QFrame>
#include <QComboBox>
#include <QColorDialog>
#include <QFont>
#include <QDragEnterEvent>
#include <QMimeData>
#include <cmath>
#include <functional>
#include <algorithm>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QGroupBox>

// ── Construtor ───────────────────────────────────────────────────────────

ExpressWidget::ExpressWidget(QWidget* parent) : QWidget(parent)
{
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    m_tabs = new QTabWidget(this);
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->setStyleSheet(QStringLiteral(
        "QTabWidget::pane { background:%1; border:none; }"
        "QTabBar { background:%2; }"
        "QTabBar::tab { background:%3; color:%4; "
        "  padding:4px9px; margin-right:3px; font-size:11px; border:none;"
        "  border-bottom:2px solid transparent; }"
        "QTabBar::tab:selected { color:%5; border-bottom:2px solid %6; }"
        "QTabBar::tab:hover { color:%7; background:%8; }"
        "QTabBar::close-button { image: none; subcontrol-position: right; "
        "  subcontrol-origin: padding; }")
        .arg(themeColors().expressBg.name())
        .arg(themeColors().tabBg.name())
        .arg(themeColors().expressBg.name())
        .arg(themeColors().expressDescText.name())
        .arg(themeColors().text.name())
        .arg(themeColors().accent.name())
        .arg(themeColors().text.name())
        .arg(themeColors().btnHover.name()));
    lay->addWidget(m_tabs);

    m_emptyLabel = new QLabel(tr("Arraste efeitos da lista para cá\nou selecione um clipe na timeline"), this);
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setStyleSheet(QStringLiteral("color:%1; font-size:11px; background:%2;")
        .arg(themeColors().expressDescText.name())
        .arg(themeColors().expressBg.name()));
    lay->addWidget(m_emptyLabel);
    m_emptyLabel->show();
    m_tabs->hide();

    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &ExpressWidget::onTabCloseRequested);

    setAcceptDrops(true);
    setStyleSheet(QStringLiteral("background:%1;").arg(themeColors().expressBg.name()));
}

// ── Plugins OFX ──────────────────────────────────────────────────────────

void ExpressWidget::setOfxPlugins(const QVector<OfxPluginInfo>& plugins)
{
    m_ofxPlugins = plugins;
}

void ExpressWidget::setFrei0rPlugins(const QVector<Frei0rPluginInfo>& plugins)
{
    m_frei0rPlugins = plugins;
}

void ExpressWidget::setOfxParamDefs(const QString& pluginId,
                                     const QVector<OfxParamDefInfo>& params)
{
    m_ofxParamDefs[pluginId] = params;
}

// ── Seleção de clipe ─────────────────────────────────────────────────────

void ExpressWidget::setSelectedClip(Clip* clip)
{
    m_currentClip = clip;
    rebuildTabs();
}


// ── Reconstroi abas ao mudar de clipe ────────────────────────────────────

void ExpressWidget::rebuildTabs()
{
    // C5: QTabWidget::clear() REMOVE as abas mas NÃO deleta os widgets
    // (provado no Qt6: clear() → destroyed = 0). Sem isto, cada troca de
    // seleção deixava as páginas órfãs (escondidas, filhas do stack
    // interno) acumulando até o app fechar.
    while (m_tabs->count() > 0) {
        QWidget* page = m_tabs->widget(0);
        m_tabs->removeTab(0);
        page->deleteLater();
    }
    m_tabMap.clear();
    m_tabPages.clear();
    m_appliedBuiltIn.clear();

    if (!m_currentClip) {
        m_tabs->hide();
        m_emptyLabel->show();
        return;
    }

    // Abas de efeitos nativos já aplicados.
    if (m_currentClip->lainkaEnabled)     createBuiltInTab("pierrot_lainka");
    if (m_currentClip->particlesEnabled)  createBuiltInTab("pierrot_particles");
    if (m_currentClip->motionEnabled)     createBuiltInTab("pierrot_motion");
    if (m_currentClip->grayscale)         createBuiltInTab("pierrot_grayscale");
    if (m_currentClip->chromaKey)         createBuiltInTab("pierrot_chromakey");
    if (m_currentClip->psxEnabled)        createBuiltInTab("pierrot_psx");
    if (m_currentClip->filmGrain)         createBuiltInTab("pierrot_filmgrain");
    if (m_currentClip->peakyEnabled)      createBuiltInTab("pierrot_peaky");
    if (m_currentClip->brightness != 0.0) createBuiltInTab("pierrot_brightness");
    if (m_currentClip->contrast != 1.0)   createBuiltInTab("pierrot_contrast");
    if (m_currentClip->saturation != 1.0) createBuiltInTab("pierrot_saturation");
    if (m_currentClip->blur != 0.0)       createBuiltInTab("pierrot_blur");

    // Efeitos de áudio (abas próprias no Express).
    if (m_currentClip->eqLow != 0.0 || m_currentClip->eqMid != 0.0
        || m_currentClip->eqHigh != 0.0)
        createBuiltInTab("pierrot_audio_eq");
    if (m_currentClip->reverb)         createBuiltInTab("pierrot_audio_reverb");
    if (m_currentClip->lsReverb)       createBuiltInTab("pierrot_audio_ls");
    if (m_currentClip->pitch)          createBuiltInTab("pierrot_audio_pitch");

    // Abas de plugins OFX.
    for (const OfxPluginInstance& fx : m_currentClip->ofxFx)
        createOfxTab(fx.pluginId);

    // Abas de plugins frei0r.
    for (const Frei0rEffect& fx : m_currentClip->frei0rFx)
        createFrei0rTab(fx.pluginName);

    if (m_tabs->count() > 0) {
        m_emptyLabel->hide();
        m_tabs->show();
    } else {
        m_tabs->hide();
        m_emptyLabel->show();
    }
}

// ── Adiciona efeito (chamado pelo drag-and-drop) ─────────────────────────

// Aplica um efeito ao clipe NO MODELO, sem abrir aba nem mexer na seleção.
// É a mesma lógica de adição da addEffect(), fatorada para poder aplicar a
// N clipes de uma vez (ex.: clipes que entram na faixa de efeitos). Emite
// `modified()` somente se o clipe realmente mudou. Retorna true se mudou.
bool ExpressWidget::applyEffectToClip(Clip* clip, const QString& effectId)
{
    if (!clip) return false;
    bool changed = false;

    if (effectId == "pierrot_lainka" && !clip->lainkaEnabled) {
        clip->lainkaEnabled = true;
        clip->lainkaTargetFps = 6;
        clip->lainkaJitterPos = 10.0;
        clip->lainkaFlicker = 8.0;
        clip->lainkaWarpAmount = 8.0;
        clip->lainkaDustAmount = 0.0;
        clip->lainkaScratchAmount = 0.0;
        clip->lainkaOpacity = 100.0;
        changed = true;
    } else if (effectId == "pierrot_particles" && !clip->particlesEnabled) {
        clip->particlesEnabled = true;
        clip->particlesType = 0;      // poeira
        clip->particlesAmount = 50.0;
        clip->particlesSpeed = 50.0;
        clip->particlesSize = 30.0;
        clip->particlesDirection = 0.0;
        changed = true;
    } else if (effectId == "pierrot_motion" && !clip->motionEnabled) {
        clip->motionEnabled = true;
        changed = true;
    } else if (effectId == "pierrot_grayscale" && !clip->grayscale) {
        clip->grayscale = true;
        changed = true;
    } else if (effectId == "pierrot_chromakey" && !clip->chromaKey) {
        clip->chromaKey = true;
        changed = true;
    } else if (effectId == "pierrot_brightness" && clip->brightness == 0.0) {
        clip->brightness = 0.2;
        changed = true;
    } else if (effectId == "pierrot_contrast" && clip->contrast == 1.0) {
        clip->contrast = 1.2;
        changed = true;
    } else if (effectId == "pierrot_saturation" && clip->saturation == 1.0) {
        clip->saturation = 1.2;
        changed = true;
    } else if (effectId == "pierrot_blur" && clip->blur == 0.0) {
        clip->blur = 5.0;
        changed = true;
    } else if (effectId == "pierrot_psx" && !clip->psxEnabled) {
        clip->psxEnabled = true;
        clip->psxDither = 1.0;
        clip->psxBits = 5;
        changed = true;
    } else if (effectId == "pierrot_filmgrain" && !clip->filmGrain) {
        clip->filmGrain = true;
        clip->filmGrainAmount = 0.5;
        clip->filmGrainSize = 1;
        changed = true;
    } else if (effectId == "pierrot_peaky" && !clip->peakyEnabled) {
        clip->peakyEnabled = true;
        clip->peakyExposure = -0.25;
        clip->peakyContrast = 1.25;
        clip->peakySaturation = 0.60;
        clip->peakyTeal = 0.08;
        clip->peakyWarm = 0.05;
        clip->peakyVignette = 0.35;
        clip->peakyGrain = 0.03;
        changed = true;
    } else if (effectId == "pierrot_audio_eq") {
        if (std::fabs(clip->eqLow) <= 0.01
            && std::fabs(clip->eqMid) <= 0.01
            && std::fabs(clip->eqHigh) <= 0.01) {
            // EQ Express: preset inicial sutil (presença nos médios/agudos).
            clip->eqLow = 0.0;
            clip->eqMid = 1.5;
            clip->eqHigh = 1.0;
            changed = true;
        }
    } else if (effectId == "pierrot_audio_reverb" && !clip->reverb) {
        clip->reverb = true;
        clip->reverbMix = 0.35;
        clip->reverbSize = 0.5;
        changed = true;
    } else if (effectId == "pierrot_audio_ls" && !clip->lsReverb) {
        clip->lsReverb = true;
        clip->lsReverbMix = 0.30;
        clip->lsReverbSize = 0.5;
        changed = true;
    } else if (effectId == "pierrot_audio_pitch" && !clip->pitch) {
        clip->pitch = true;
        clip->pitchCents = 0.0;
        changed = true;
    } else if (effectId.startsWith(QStringLiteral("trans:"))
               || effectId.startsWith(QStringLiteral("text:"))
               || effectId == QStringLiteral("pierrot_lumetri")) {
        // IDs do painel Effects tratados no MainWindow — não são OFX.
        return false;
    } else if (!effectId.startsWith("pierrot_")) {
        // frei0r: id "frei0r:<pluginName>".
        if (effectId.startsWith(QStringLiteral("frei0r:"))) {
            const QString name = effectId.mid(QStringLiteral("frei0r:").size());
            bool found = false;
            for (const Frei0rEffect& fx : clip->frei0rFx)
                if (fx.pluginName == name) { found = true; break; }
            if (!found) {
                Frei0rEffect fx;
                fx.pluginName = name;
                fx.enabled = true;
                if (m_frei0rManager) {
                    if (const Frei0rPluginInfo* info = m_frei0rManager->findPlugin(name)) {
                        const auto L = [info]() {
                            QVector<int> slot; int cur = 0;
                            for (int t : info->paramTypes) {
                                slot.append(cur);
                                cur += (t == 3) ? 2 : 1; // 3 = POSITION
                            }
                            return qMakePair(slot, cur);
                        }();
                        fx.values = QVector<double>(L.second, 0.0);
                        for (int p = 0; p < info->paramDefaults.size(); ++p)
                            if (p < info->paramTypes.size()
                                && info->paramTypes[p] != 3 && p < fx.values.size())
                                fx.values[p] = info->paramDefaults[p];
                        // POSITION defaults (0.5 centro) — slot correto:
                        int vi = 0;
                        for (int p = 0; p < info->paramTypes.size(); ++p) {
                            if (info->paramTypes[p] == 3) {
                                if (vi + 1 < fx.values.size()) {
                                    fx.values[vi] = 0.5;
                                    fx.values[vi + 1] = 0.5;
                                }
                                vi += 2;
                            } else {
                                ++vi;
                            }
                        }
                        fx.colors = info->paramDefaultColors;
                    }
                }
                clip->frei0rFx.append(fx);
                qInfo() << "[frei0r] Efeito" << name << "aplicado ao clipe" << clip->id;
                changed = true;
            }
        } else {
            // OFX: adiciona ao clipe se não existe.
            bool found = false;
            for (const OfxPluginInstance& fx : clip->ofxFx)
                if (fx.pluginId == effectId) { found = true; break; }
            if (!found) {
                OfxPluginInstance fx;
                fx.pluginId = effectId;
                fx.enabled = true;
                clip->ofxFx.append(fx);
                qInfo() << "[OFX] Efeito" << effectId << "aplicado ao clipe" << clip->id
                        << "- total de efeitos OFX:" << clip->ofxFx.size();
                changed = true;
            }
        }
    }

    if (changed) emit modified();
    return changed;
}

void ExpressWidget::addEffect(const QString& effectId)
{
    if (!m_currentClip) {
        qWarning() << "[OFX] Tentativa de adicionar efeito" << effectId << "sem clipe selecionado";
        return;
    }
    qInfo() << "[OFX] addEffect:" << effectId << "ao clipe" << m_currentClip->id;

    // Se já está aberto como aba, só ativa.
    if (m_tabMap.contains(effectId)) {
        m_tabs->setCurrentIndex(m_tabMap[effectId]);
        return;
    }

    applyEffectToClip(m_currentClip, effectId);

    // IDs do painel Effects tratados no MainWindow — não são OFX.
    if (effectId.startsWith(QStringLiteral("trans:"))
        || effectId.startsWith(QStringLiteral("text:"))
        || effectId == QStringLiteral("pierrot_lumetri"))
        return;

    // Cria a aba.
    if (effectId.startsWith(QStringLiteral("frei0r:"))) {
        createFrei0rTab(effectId.mid(QStringLiteral("frei0r:").size()));
        return;
    }
    if (effectId.startsWith("pierrot_"))
        createBuiltInTab(effectId);
    else
        createOfxTab(effectId);

    m_emptyLabel->hide();
    m_tabs->show();
}

// ── Remove efeito do clipe ───────────────────────────────────────────────

// Remove um efeito do MODELO do clipe (sem mexer na seleção/abas). Retorna true
// se o clipe realmente mudou (emite modified() nesse caso).
bool ExpressWidget::removeEffectFromClip(Clip* clip, const QString& effectId)
{
    if (!clip) return false;
    bool changed = false;

    if (effectId == "pierrot_lainka") {
        if (clip->lainkaEnabled) { clip->lainkaEnabled = false; changed = true; }
    } else if (effectId == "pierrot_particles") {
        if (clip->particlesEnabled) { clip->particlesEnabled = false; changed = true; }
    } else if (effectId == "pierrot_motion") {
        if (clip->motionEnabled) { clip->motionEnabled = false; changed = true; }
    } else if (effectId == "pierrot_grayscale") {
        if (clip->grayscale) { clip->grayscale = false; changed = true; }
    } else if (effectId == "pierrot_chromakey") {
        if (clip->chromaKey) { clip->chromaKey = false; changed = true; }
    } else if (effectId == "pierrot_brightness") {
        if (clip->brightness != 0.0) { clip->brightness = 0.0; changed = true; }
    } else if (effectId == "pierrot_contrast") {
        if (clip->contrast != 1.0) { clip->contrast = 1.0; changed = true; }
    } else if (effectId == "pierrot_saturation") {
        if (clip->saturation != 1.0) { clip->saturation = 1.0; changed = true; }
    } else if (effectId == "pierrot_blur") {
        if (clip->blur != 0.0) { clip->blur = 0.0; changed = true; }
    } else if (effectId == "pierrot_psx") {
        if (clip->psxEnabled) { clip->psxEnabled = false; changed = true; }
    } else if (effectId == "pierrot_filmgrain") {
        if (clip->filmGrain) { clip->filmGrain = false; changed = true; }
    } else if (effectId == "pierrot_peaky") {
        if (clip->peakyEnabled) { clip->peakyEnabled = false; changed = true; }
    } else if (effectId == "pierrot_audio_eq") {
        if (std::fabs(clip->eqLow) > 0.01 || std::fabs(clip->eqMid) > 0.01
            || std::fabs(clip->eqHigh) > 0.01) {
            clip->eqLow = clip->eqMid = clip->eqHigh = 0.0;
            changed = true;
        }
    } else if (effectId == "pierrot_audio_reverb") {
        if (clip->reverb) { clip->reverb = false; changed = true; }
    } else if (effectId == "pierrot_audio_ls") {
        if (clip->lsReverb) { clip->lsReverb = false; changed = true; }
    } else if (effectId == "pierrot_audio_pitch") {
        if (clip->pitch) { clip->pitch = false; changed = true; }
    } else if (effectId.startsWith(QStringLiteral("frei0r:"))) {
        const QString name = effectId.mid(QStringLiteral("frei0r:").size());
        for (int i = 0; i < clip->frei0rFx.size(); ++i) {
            if (clip->frei0rFx[i].pluginName == name) {
                clip->frei0rFx.removeAt(i);
                changed = true;
                break;
            }
        }
    } else if (effectId.startsWith(QStringLiteral("trans:"))
               || effectId.startsWith(QStringLiteral("text:"))
               || effectId == QStringLiteral("pierrot_lumetri")) {
        // Tratados no MainWindow — não são efeitos de clipe removíveis aqui.
    } else {
        // OFX: remove do clipe.
        for (int i = 0; i < clip->ofxFx.size(); ++i) {
            if (clip->ofxFx[i].pluginId == effectId) {
                clip->ofxFx.removeAt(i);
                changed = true;
                break;
            }
        }
    }

    if (changed) emit modified();
    return changed;
}

void ExpressWidget::removeEffectFromClip(const QString& effectId)
{
    removeEffectFromClip(m_currentClip, effectId);
}

// ── Fechar aba ───────────────────────────────────────────────────────────

void ExpressWidget::onTabCloseRequested(int index)
{
    if (index < 0 || index >= m_tabs->count()) return;

    // Encontra o effectId pelo índice no m_tabMap reverso.
    QString effectId;
    for (auto it = m_tabMap.constBegin(); it != m_tabMap.constEnd(); ++it)
        if (it.value() == index) { effectId = it.key(); break; }
    if (effectId.isEmpty()) return;

    removeEffectFromClip(effectId);
    m_tabMap.remove(effectId);
    m_tabPages.remove(effectId);
    m_appliedBuiltIn.remove(effectId);
    m_tabs->removeTab(index);

    // Reconstrói o mapa de índices.
    m_tabMap.clear();
    for (int i = 0; i < m_tabs->count(); ++i) {
        // Usa o widget da aba para encontrar o effectId.
        for (auto it = m_tabPages.constBegin(); it != m_tabPages.constEnd(); ++it) {
            if (m_tabs->widget(i) == it.value()) {
                m_tabMap.insert(it.key(), i);
                break;
            }
        }
    }

    if (m_tabs->count() == 0) {
        m_tabs->hide();
        m_emptyLabel->show();
    }
}

// ── Helpers ──────────────────────────────────────────────────────────────

static const QHash<QString, QString>& effectDisplayNames()
{
    static const QHash<QString, QString> names = {
        { QStringLiteral("pierrot_brightness"), QStringLiteral("Brilho") },
        { QStringLiteral("pierrot_contrast"),   QStringLiteral("Contraste") },
        { QStringLiteral("pierrot_saturation"), QStringLiteral("Saturação") },
        { QStringLiteral("pierrot_blur"),       QStringLiteral("Desfoque") },
        { QStringLiteral("pierrot_grayscale"),  QStringLiteral("Preto e Branco") },
        { QStringLiteral("pierrot_chromakey"),  QStringLiteral("Chroma Key") },
        { QStringLiteral("pierrot_lainka"),     QStringLiteral("LAINKA") },
        { QStringLiteral("pierrot_particles"),  QStringLiteral("Partículas") },
        { QStringLiteral("pierrot_motion"),     QStringLiteral("MotiOn") },
        { QStringLiteral("pierrot_psx"),        QStringLiteral("PSX") },
        { QStringLiteral("pierrot_filmgrain"),  QStringLiteral("Grão de Filme") },
        { QStringLiteral("pierrot_peaky"),      QStringLiteral("Peaky") },
        { QStringLiteral("pierrot_audio_eq"),   QStringLiteral("EQ Express") },
        { QStringLiteral("pierrot_audio_reverb"), QStringLiteral("Reverb EX") },
        { QStringLiteral("pierrot_audio_ls"),    QStringLiteral("Reverb LS") },
        { QStringLiteral("pierrot_audio_pitch"), QStringLiteral("Pitch Shift") },
    };
    return names;
}

// ── Aba de efeito nativo ─────────────────────────────────────────────────

void ExpressWidget::createBuiltInTab(const QString& effectId)
{
    if (m_tabMap.contains(effectId)) {
        m_tabs->setCurrentIndex(m_tabMap[effectId]);
        return;
    }
    m_appliedBuiltIn.insert(effectId);

    Clip* c = m_currentClip;

    auto* inner = new QWidget;
    auto* form = new QFormLayout(inner);
    form->setContentsMargins(16, 12, 16, 12);
    form->setSpacing(8);

    if (effectId == "pierrot_brightness") {
        auto* sl = new QSlider(Qt::Horizontal);
        sl->setRange(-100, 100);
        sl->setValue(c ? (int)llround(c->brightness * 100.0) : 0);
        auto* lbl = new QLabel(QString::number(sl->value()));
        connect(sl, &QSlider::valueChanged, lbl, [lbl](int v) { lbl->setText(QString::number(v)); });
        connect(sl, &QSlider::valueChanged, this, [this](int v) { applyBuiltInValue("brightness", v / 100.0); });
        auto* row = new QHBoxLayout;
        row->addWidget(sl, 1);
        row->addWidget(lbl);
        form->addRow(tr("Brilho:"), row);
    }
    else if (effectId == "pierrot_contrast") {
        auto* sl = new QSlider(Qt::Horizontal);
        sl->setRange(0, 200);
        sl->setValue(c ? (int)llround(c->contrast * 100.0) : 100);
        auto* lbl = new QLabel(QString("%1%").arg(sl->value()));
        connect(sl, &QSlider::valueChanged, lbl, [lbl](int v) { lbl->setText(QString("%1%").arg(v)); });
        connect(sl, &QSlider::valueChanged, this, [this](int v) { applyBuiltInValue("contrast", v / 100.0); });
        auto* row = new QHBoxLayout;
        row->addWidget(sl, 1);
        row->addWidget(lbl);
        form->addRow(tr("Contraste:"), row);
    }
    else if (effectId == "pierrot_saturation") {
        auto* sl = new QSlider(Qt::Horizontal);
        sl->setRange(0, 200);
        sl->setValue(c ? (int)llround(c->saturation * 100.0) : 100);
        auto* lbl = new QLabel(QString("%1%").arg(sl->value()));
        connect(sl, &QSlider::valueChanged, lbl, [lbl](int v) { lbl->setText(QString("%1%").arg(v)); });
        connect(sl, &QSlider::valueChanged, this, [this](int v) { applyBuiltInValue("saturation", v / 100.0); });
        auto* row = new QHBoxLayout;
        row->addWidget(sl, 1);
        row->addWidget(lbl);
        form->addRow(tr("Saturação:"), row);
    }
    else if (effectId == "pierrot_blur") {
        auto* sl = new QSlider(Qt::Horizontal);
        sl->setRange(0, 40);
        sl->setValue(c ? (int)llround(c->blur) : 0);
        auto* lbl = new QLabel(QString::number(sl->value()));
        connect(sl, &QSlider::valueChanged, lbl, [lbl](int v) { lbl->setText(QString::number(v)); });
        connect(sl, &QSlider::valueChanged, this, [this](int v) { applyBuiltInValue("blur", v); });
        auto* row = new QHBoxLayout;
        row->addWidget(sl, 1);
        row->addWidget(lbl);
        form->addRow(tr("Desfoque:"), row);
    }
    else if (effectId == "pierrot_grayscale") {
        auto* chk = new QCheckBox(tr("Preto e branco"));
        chk->setChecked(c && c->grayscale);
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("grayscale", v); });
        form->addRow(chk);
    }
    else if (effectId == "pierrot_psx") {
        auto* chk = new QCheckBox(tr("Ativar PSX"));
        chk->setChecked(c && c->psxEnabled);
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("psxEnabled", v); });
        form->addRow(chk);

        auto* dithSl = new QSlider(Qt::Horizontal);
        dithSl->setRange(0, 100);
        dithSl->setValue(c ? (int)llround(c->psxDither * 100.0) : 100);
        auto* dithLbl = new QLabel(QStringLiteral("%1%").arg(dithSl->value()));
        connect(dithSl, &QSlider::valueChanged, dithLbl, [dithLbl](int v) { dithLbl->setText(QStringLiteral("%1%").arg(v)); });
        connect(dithSl, &QSlider::valueChanged, this, [this](int v) { applyBuiltInValue("psxDither", v / 100.0); });
        auto* dithRow = new QHBoxLayout;
        dithRow->addWidget(dithSl, 1);
        dithRow->addWidget(dithLbl);
        form->addRow(tr("Granulado:"), dithRow);

        auto* bitsSl = new QSlider(Qt::Horizontal);
        bitsSl->setRange(3, 8);
        bitsSl->setValue(c ? std::clamp(c->psxBits, 3, 8) : 5);
        auto* bitsLbl = new QLabel(QStringLiteral("%1 bits").arg(bitsSl->value()));
        connect(bitsSl, &QSlider::valueChanged, bitsLbl, [bitsLbl](int v) { bitsLbl->setText(QStringLiteral("%1 bits").arg(v)); });
        connect(bitsSl, &QSlider::valueChanged, this, [this](int v) { applyBuiltInValue("psxBits", v); });
        auto* bitsRow = new QHBoxLayout;
        bitsRow->addWidget(bitsSl, 1);
        bitsRow->addWidget(bitsLbl);
        form->addRow(tr("Profundidade:"), bitsRow);
    }
    else if (effectId == "pierrot_filmgrain") {
        auto* chk = new QCheckBox(tr("Ativar Grão de Filme"));
        chk->setChecked(c && c->filmGrain);
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("filmGrain", v); });
        form->addRow(chk);

        auto* amtSl = new QSlider(Qt::Horizontal);
        amtSl->setRange(0, 100);
        amtSl->setValue(c ? (int)llround(c->filmGrainAmount * 100.0) : 50);
        auto* amtLbl = new QLabel(QStringLiteral("%1%").arg(amtSl->value()));
        connect(amtSl, &QSlider::valueChanged, amtLbl, [amtLbl](int v) { amtLbl->setText(QStringLiteral("%1%").arg(v)); });
        connect(amtSl, &QSlider::valueChanged, this, [this](int v) { applyBuiltInValue("filmGrainAmount", v / 100.0); });
        auto* amtRow = new QHBoxLayout;
        amtRow->addWidget(amtSl, 1);
        amtRow->addWidget(amtLbl);
        form->addRow(tr("Intensidade:"), amtRow);

        auto* sizeSl = new QSlider(Qt::Horizontal);
        sizeSl->setRange(1, 4);
        sizeSl->setValue(c ? std::clamp(c->filmGrainSize, 1, 4) : 1);
        auto* sizeLbl = new QLabel(QStringLiteral("%1 px").arg(sizeSl->value()));
        connect(sizeSl, &QSlider::valueChanged, sizeLbl, [sizeLbl](int v) { sizeLbl->setText(QStringLiteral("%1 px").arg(v)); });
        connect(sizeSl, &QSlider::valueChanged, this, [this](int v) { applyBuiltInValue("filmGrainSize", v); });
        auto* sizeRow = new QHBoxLayout;
        sizeRow->addWidget(sizeSl, 1);
        sizeRow->addWidget(sizeLbl);
        form->addRow(tr("Tamanho do grão:"), sizeRow);
    }
    else if (effectId == "pierrot_peaky") {
        auto* chk = new QCheckBox(tr("Ativar Peaky"));
        chk->setChecked(c && c->peakyEnabled);
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("peakyEnabled", v); });
        form->addRow(chk);

        // Slider com rótulo formatado (escala /100 → valor do modelo).
        auto makeSlider = [&](const QString& label, int min, int max, int val,
                              std::function<QString(int)> fmt,
                              std::function<void(int)> slot) {
            auto* sl = new QSlider(Qt::Horizontal);
            sl->setRange(min, max);
            sl->setValue(val);
            auto* lbl = new QLabel(fmt(val));
            connect(sl, &QSlider::valueChanged, lbl, [lbl, fmt](int v) { lbl->setText(fmt(v)); });
            connect(sl, &QSlider::valueChanged, this, [slot](int v) { slot(v); });
            auto* row = new QHBoxLayout;
            row->addWidget(sl, 1);
            row->addWidget(lbl);
            form->addRow(label, row);
        };
        const auto f2 = [](int v) { return QString::number(v / 100.0, 'f', 2); };
        const auto fPct = [](int v) { return QString("%1%").arg(v); };
        const auto fStops = [](int v) { return QString("%1 stops").arg(v / 100.0, 0, 'f', 2); };

        makeSlider(tr("Exposição:"), -50, 50,
                   c ? (int)llround(c->peakyExposure * 100.0) : -25,
                   fStops, [this](int v) { applyBuiltInValue("peakyExposure", v / 100.0); });
        makeSlider(tr("Contraste:"), 80, 160,
                   c ? (int)llround(c->peakyContrast * 100.0) : 125,
                   f2, [this](int v) { applyBuiltInValue("peakyContrast", v / 100.0); });
        makeSlider(tr("Saturação:"), 0, 100,
                   c ? (int)llround(c->peakySaturation * 100.0) : 60,
                   fPct, [this](int v) { applyBuiltInValue("peakySaturation", v / 100.0); });
        makeSlider(tr("Teal (sombras):"), 0, 30,
                   c ? (int)llround(c->peakyTeal * 100.0) : 8,
                   f2, [this](int v) { applyBuiltInValue("peakyTeal", v / 100.0); });
        makeSlider(tr("Âmbar (altas-luzes):"), 0, 20,
                   c ? (int)llround(c->peakyWarm * 100.0) : 5,
                   f2, [this](int v) { applyBuiltInValue("peakyWarm", v / 100.0); });
        makeSlider(tr("Vinheta:"), 0, 60,
                   c ? (int)llround(c->peakyVignette * 100.0) : 35,
                   fPct, [this](int v) { applyBuiltInValue("peakyVignette", v / 100.0); });
        makeSlider(tr("Grão de filme:"), 0, 10,
                   c ? (int)llround(c->peakyGrain * 100.0) : 3,
                   f2, [this](int v) { applyBuiltInValue("peakyGrain", v / 100.0); });
    }
    else if (effectId == "pierrot_chromakey") {
        auto* chk = new QCheckBox(tr("Ativar Chroma Key"));
        chk->setChecked(c && c->chromaKey);
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("chromaKey", v); });
        form->addRow(chk);

        auto* colorBtn = new QPushButton(tr("Cor…"));
        QColor ckColor = c ? c->chromaKeyColor : Qt::green;
        connect(colorBtn, &QPushButton::clicked, this, [this, colorBtn, ckColor]() mutable {
            QColor col = QColorDialog::getColor(ckColor, this, tr("Cor do chroma key"));
            if (col.isValid() && m_currentClip) {
                m_currentClip->chromaKeyColor = col;
                emit modified();
            }
        });
        form->addRow(tr("Cor:"), colorBtn);

        auto* simSl = new QSlider(Qt::Horizontal);
        simSl->setRange(0, 100);
        simSl->setValue(c ? (int)llround(c->chromaKeySimilarity * 100.0) : 15);
        auto* simLbl = new QLabel(QString::number(simSl->value()));
        connect(simSl, &QSlider::valueChanged, simLbl, [simLbl](int v) { simLbl->setText(QString::number(v)); });
        connect(simSl, &QSlider::valueChanged, this, [this](int v) { applyBuiltInValue("chromaKeySimilarity", v / 100.0); });
        auto* simRow = new QHBoxLayout;
        simRow->addWidget(simSl, 1);
        simRow->addWidget(simLbl);
        form->addRow(tr("Similaridade:"), simRow);

        auto* softSl = new QSlider(Qt::Horizontal);
        softSl->setRange(0, 100);
        softSl->setValue(c ? (int)llround(c->chromaKeySoftness * 100.0) : 10);
        auto* softLbl = new QLabel(QString::number(softSl->value()));
        connect(softSl, &QSlider::valueChanged, softLbl, [softLbl](int v) { softLbl->setText(QString::number(v)); });
        connect(softSl, &QSlider::valueChanged, this, [this](int v) { applyBuiltInValue("chromaKeySoftness", v / 100.0); });
        auto* softRow = new QHBoxLayout;
        softRow->addWidget(softSl, 1);
        softRow->addWidget(softLbl);
        form->addRow(tr("Suavidade borda:"), softRow);

        auto* spillSl = new QSlider(Qt::Horizontal);
        spillSl->setRange(0, 100);
        spillSl->setValue(c ? (int)llround(c->chromaKeySpillSuppress * 100.0) : 50);
        auto* spillLbl = new QLabel(QString::number(spillSl->value()));
        connect(spillSl, &QSlider::valueChanged, spillLbl, [spillLbl](int v) { spillLbl->setText(QString::number(v)); });
        connect(spillSl, &QSlider::valueChanged, this, [this](int v) { applyBuiltInValue("chromaKeySpillSuppress", v / 100.0); });
        auto* spillRow = new QHBoxLayout;
        spillRow->addWidget(spillSl, 1);
        spillRow->addWidget(spillLbl);
        form->addRow(tr("Supressão spill:"), spillRow);
    }
    else if (effectId == "pierrot_lainka") {
        auto* chk = new QCheckBox(tr("Ativar LAINKA"));
        chk->setChecked(c && c->lainkaEnabled);
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("lainkaEnabled", v); });
        form->addRow(chk);

        auto makeSlider = [&](const QString& label, int min, int max, int val,
                              std::function<void(int)> slot, double scale = 1.0, const QString& suffix = QString()) {
            auto* sl = new QSlider(Qt::Horizontal);
            sl->setRange(min, max);
            sl->setValue(val);
            auto* lbl = new QLabel(suffix.isEmpty() ? QString::number(sl->value()) : QString("%1%").arg(sl->value()));
            connect(sl, &QSlider::valueChanged, lbl, [lbl, suffix](int v) {
                lbl->setText(suffix.isEmpty() ? QString::number(v) : QString("%1%").arg(v));
            });
            connect(sl, &QSlider::valueChanged, this, [slot](int v) { slot(v); });
            auto* row = new QHBoxLayout;
            row->addWidget(sl, 1);
            row->addWidget(lbl);
            form->addRow(label, row);
        };

        makeSlider(tr("Target FPS:"), 1, 30, c ? c->lainkaTargetFps : 8,
            [this](int v) { applyBuiltInValue("lainkaTargetFps", v); });
        makeSlider(tr("Tremida:"), 0, 100, c ? (int)llround(c->lainkaJitterPos) : 15,
            [this](int v) { applyBuiltInValue("lainkaJitterPos", v); });
        makeSlider(tr("Flicker:"), 0, 100, c ? (int)llround(c->lainkaFlicker) : 10,
            [this](int v) { applyBuiltInValue("lainkaFlicker", v); }, 1.0, "%");
        makeSlider(tr("Papel (warp):"), 0, 100, c ? (int)llround(c->lainkaWarpAmount) : 8,
            [this](int v) { applyBuiltInValue("lainkaWarpAmount", v); });
        makeSlider(tr("Opacidade:"), 0, 100, c ? (int)llround(c->lainkaOpacity) : 100,
            [this](int v) { applyBuiltInValue("lainkaOpacity", v); }, 1.0, "%");
    }
    else if (effectId == "pierrot_particles") {
        auto* chk = new QCheckBox(tr("Ativar Partículas"));
        chk->setChecked(c && c->particlesEnabled);
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("particlesEnabled", v); });
        form->addRow(chk);

        auto makeSlider = [&](const QString& label, int min, int max, int val,
                              std::function<void(int)> slot) {
            auto* sl = new QSlider(Qt::Horizontal);
            sl->setRange(min, max);
            sl->setValue(val);
            auto* lbl = new QLabel(QString::number(sl->value()));
            connect(sl, &QSlider::valueChanged, lbl, [lbl](int v) { lbl->setText(QString::number(v)); });
            connect(sl, &QSlider::valueChanged, this, [slot](int v) { slot(v); });
            auto* row = new QHBoxLayout;
            row->addWidget(sl, 1);
            row->addWidget(lbl);
            form->addRow(label, row);
        };
        makeSlider(tr("Tipo (0=pó,1=faísca,2=chuva,3=neve,4=mosca,5=fragmentar):"),
            0, 5, c ? c->particlesType : 0,
            [this](int v) { applyBuiltInValue("particlesType", v); });
        makeSlider(tr("Quantidade:"), 0, 100, c ? (int)llround(c->particlesAmount) : 50,
            [this](int v) { applyBuiltInValue("particlesAmount", v); });
        makeSlider(tr("Velocidade:"), 0, 100, c ? (int)llround(c->particlesSpeed) : 50,
            [this](int v) { applyBuiltInValue("particlesSpeed", v); });
        makeSlider(tr("Tamanho:"), 0, 100, c ? (int)llround(c->particlesSize) : 30,
            [this](int v) { applyBuiltInValue("particlesSize", v); });
        makeSlider(tr("Direção (°):"), 0, 360, c ? (int)llround(c->particlesDirection) : 0,
            [this](int v) { applyBuiltInValue("particlesDirection", v); });
    }
    else if (effectId == "pierrot_vhs") {
        auto* chk = new QCheckBox(tr("Ativar VHS"));
        chk->setChecked(c && c->vhsEnabled);
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("vhsEnabled", v); });
        form->addRow(chk);

        auto makeSlider = [&](const QString& label, int min, int max, int val,
                              std::function<void(int)> slot) {
            auto* sl = new QSlider(Qt::Horizontal);
            sl->setRange(min, max);
            sl->setValue(val);
            auto* lbl = new QLabel(QString::number(sl->value()));
            connect(sl, &QSlider::valueChanged, lbl, [lbl](int v) { lbl->setText(QString::number(v)); });
            connect(sl, &QSlider::valueChanged, this, [slot](int v) { slot(v); });
            auto* row = new QHBoxLayout;
            row->addWidget(sl, 1);
            row->addWidget(lbl);
            form->addRow(label, row);
        };
        makeSlider(tr("Tracking (banda):"), 0, 100, c ? (int)llround(c->vhsTracking) : 50,
            [this](int v) { applyBuiltInValue("vhsTracking", v); });
        makeSlider(tr("Dropouts (falhas):"), 0, 100, c ? (int)llround(c->vhsDropout) : 30,
            [this](int v) { applyBuiltInValue("vhsDropout", v); });
        makeSlider(tr("Vazamento cromático:"), 0, 100, c ? (int)llround(c->vhsBleed) : 50,
            [this](int v) { applyBuiltInValue("vhsBleed", v); });
        makeSlider(tr("Wow & Flutter:"), 0, 100, c ? (int)llround(c->vhsWow) : 30,
            [this](int v) { applyBuiltInValue("vhsWow", v); });

        auto* hs = new QCheckBox(tr("Head-switch (faixa no rodapé)"));
        hs->setChecked(c && c->vhsHeadSwitch);
        connect(hs, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("vhsHeadSwitch", v); });
        form->addRow(hs);
        auto* osd = new QCheckBox(tr("OSD: PLAY ▶ + contador"));
        osd->setChecked(c && c->vhsOsd);
        connect(osd, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("vhsOsd", v); });
        form->addRow(osd);
    }
    else if (effectId == "pierrot_gb") {
        auto* chk = new QCheckBox(tr("Ativar Game Boy"));
        chk->setChecked(c && c->gbEnabled);
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("gbEnabled", v); });
        form->addRow(chk);

        // Paleta: DMG + variantes GBC.
        auto* combo = new QComboBox;
        combo->addItems({tr("DMG (verde)"), tr("Cinza"), tr("Azul"),
                         tr("Laranja"), tr("Rosa")});
        combo->setCurrentIndex(qBound(0, c ? c->gbPalette : 0, 4));
        connect(combo, &QComboBox::currentIndexChanged, this,
                [this](int v) { applyBuiltInValue("gbPalette", v); });
        form->addRow(tr("Paleta:"), combo);

        auto* sl = new QSlider(Qt::Horizontal);
        sl->setRange(0, 100);
        sl->setValue(c ? (int)llround(c->gbAmount) : 100);
        auto* lbl = new QLabel(QString::number(sl->value()));
        connect(sl, &QSlider::valueChanged, lbl,
                [lbl](int v) { lbl->setText(QString::number(v)); });
        connect(sl, &QSlider::valueChanged, this,
                [this](int v) { applyBuiltInValue("gbAmount", v); });
        auto* gbRow = new QHBoxLayout;
        gbRow->addWidget(sl, 1);
        gbRow->addWidget(lbl);
        form->addRow(tr("Mistura:"), gbRow);
    }
    else if (effectId == "pierrot_ghost") {
        auto* chk = new QCheckBox(tr("Ativar Fantasma de Fósforo"));
        chk->setChecked(c && c->ghostEnabled);
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("ghostEnabled", v); });
        form->addRow(chk);

        auto makeSlider = [&](const QString& label, int min, int max, int val,
                              std::function<void(int)> slot) {
            auto* sl = new QSlider(Qt::Horizontal);
            sl->setRange(min, max);
            sl->setValue(val);
            auto* lbl = new QLabel(QString::number(sl->value()));
            connect(sl, &QSlider::valueChanged, lbl, [lbl](int v) { lbl->setText(QString::number(v)); });
            connect(sl, &QSlider::valueChanged, this, [slot](int v) { slot(v); });
            auto* row = new QHBoxLayout;
            row->addWidget(sl, 1);
            row->addWidget(lbl);
            form->addRow(label, row);
        };
        makeSlider(tr("Força (vazamento):"), 0, 100, c ? (int)llround(c->ghostStrength) : 55,
            [this](int v) { applyBuiltInValue("ghostStrength", v); });
        makeSlider(tr("Limiar (só claros):"), 0, 100, c ? (int)llround(c->ghostThreshold) : 40,
            [this](int v) { applyBuiltInValue("ghostThreshold", v); });
    }
    else if (effectId == "pierrot_interlace") {
        auto* chk = new QCheckBox(tr("Ativar Interlacing480i"));
        chk->setChecked(c && c->interlaceEnabled);
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("interlaceEnabled", v); });
        form->addRow(chk);

        auto* sl = new QSlider(Qt::Horizontal);
        sl->setRange(0, 100);
        sl->setValue(c ? (int)llround(c->interlaceAmount) : 100);
        auto* lbl = new QLabel(QString::number(sl->value()));
        connect(sl, &QSlider::valueChanged, lbl, [lbl](int v) { lbl->setText(QString::number(v)); });
        connect(sl, &QSlider::valueChanged, this, [this](int v) { applyBuiltInValue("interlaceAmount", v); });
        auto* row = new QHBoxLayout;
        row->addWidget(sl, 1);
        row->addWidget(lbl);
        form->addRow(tr("Força do campo:"), row);
    }
    else if (effectId == "pierrot_lowres") {
        auto* chk = new QCheckBox(tr("Ativar Resolução PS1"));
        chk->setChecked(c && c->lowResEnabled);
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("lowResEnabled", v); });
        form->addRow(chk);

        auto* sl = new QSlider(Qt::Horizontal);
        sl->setRange(160, 640);
        sl->setSingleStep(16);
        sl->setValue(c ? c->lowResWidth : 320);
        auto* lbl = new QLabel(QString("%1 px").arg(sl->value()));
        connect(sl, &QSlider::valueChanged, lbl, [lbl](int v) { lbl->setText(QString("%1 px").arg(v)); });
        connect(sl, &QSlider::valueChanged, this, [this](int v) { applyBuiltInValue("lowResWidth", v); });
        auto* row = new QHBoxLayout;
        row->addWidget(sl, 1);
        row->addWidget(lbl);
        form->addRow(tr("Largura alvo:"), row);
    }
    else if (effectId == "pierrot_motion") {
        auto* chk = new QCheckBox(tr("Ativar MotiOn"));
        chk->setChecked(c && c->motionEnabled);
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("motionEnabled", v); });
        form->addRow(chk);

        auto makeSlider = [&](const QString& label, int min, int max, int val,
                              std::function<void(int)> slot) {
            auto* sl = new QSlider(Qt::Horizontal);
            sl->setRange(min, max);
            sl->setValue(val);
            auto* lbl = new QLabel(QString::number(sl->value()));
            connect(sl, &QSlider::valueChanged, lbl, [lbl](int v) { lbl->setText(QString::number(v)); });
            connect(sl, &QSlider::valueChanged, this, [slot](int v) { slot(v); });
            auto* row = new QHBoxLayout;
            row->addWidget(sl, 1);
            row->addWidget(lbl);
            form->addRow(label, row);
        };

        makeSlider(tr("Intensidade:"), 0, 100, c ? (int)llround(c->motionAmount) : 0,
            [this](int v) { applyBuiltInValue("motionAmount", v); });
        makeSlider(tr("Ângulo:"), 0, 360, c ? (int)llround(c->motionAngle) : 0,
            [this](int v) { applyBuiltInValue("motionAngle", v); });
        makeSlider(tr("Amostras:"), 1, 32, c ? c->motionSamples : 8,
            [this](int v) { applyBuiltInValue("motionSamples", v); });
    }
    else if (effectId == "pierrot_audio_eq") {
        auto* chk = new QCheckBox(tr("Ativar EQ Express"));
        chk->setChecked(c && (std::fabs(c->eqLow) > 0.01 || std::fabs(c->eqMid) > 0.01
                              || std::fabs(c->eqHigh) > 0.01));
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("eqExpress", v); });
        form->addRow(chk);

        auto* hint = new QLabel(tr("Iguala o som do clipe em 3 bandas. "
                                   "0 dB = sem alteração."), inner);
        hint->setWordWrap(true);
        hint->setStyleSheet(QStringLiteral("color:%1; font-size:11px;")
            .arg(themeColors().expressDescText.name()));
        form->addRow(hint);

        auto makeDb = [&](const QString& label, double value, std::function<void(int)> slot) {
            auto* sl = new QSlider(Qt::Horizontal);
            sl->setRange(-120, 120); // décimos de dB
            sl->setValue((int)llround(value * 10.0));
            auto* lbl = new QLabel(QString::number(sl->value() / 10.0, 'f', 1) + " dB");
            connect(sl, &QSlider::valueChanged, lbl, [lbl](int v) {
                lbl->setText(QString::number(v / 10.0, 'f', 1) + " dB");
            });
            connect(sl, &QSlider::valueChanged, this, [slot](int v) { slot(v); });
            auto* row = new QHBoxLayout;
            row->addWidget(sl, 1);
            row->addWidget(lbl);
            form->addRow(label, row);
        };
        makeDb(tr("Graves:"), c ? c->eqLow : 0.0, [this](int v) { applyBuiltInValue("eqLow", v / 10.0); });
        makeDb(tr("Médios:"), c ? c->eqMid : 0.0, [this](int v) { applyBuiltInValue("eqMid", v / 10.0); });
        makeDb(tr("Agudos:"), c ? c->eqHigh : 0.0, [this](int v) { applyBuiltInValue("eqHigh", v / 10.0); });
    }
    else if (effectId == "pierrot_audio_reverb") {
        auto* chk = new QCheckBox(tr("Ativar Reverb EX"));
        chk->setChecked(c && c->reverb);
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("reverb", v); });
        form->addRow(chk);

        auto makeSlider = [&](const QString& label, int min, int max, int val,
                              std::function<void(int)> slot) {
            auto* sl = new QSlider(Qt::Horizontal);
            sl->setRange(min, max);
            sl->setValue(val);
            auto* lbl = new QLabel(QString("%1%").arg(sl->value()));
            connect(sl, &QSlider::valueChanged, lbl, [lbl](int v) { lbl->setText(QString("%1%").arg(v)); });
            connect(sl, &QSlider::valueChanged, this, [slot](int v) { slot(v); });
            auto* row = new QHBoxLayout;
            row->addWidget(sl, 1);
            row->addWidget(lbl);
            form->addRow(label, row);
        };
        makeSlider(tr("Mix (úmido):"), 0, 100, c ? (int)llround(c->reverbMix * 100.0) : 35,
            [this](int v) { applyBuiltInValue("reverbMix", v / 100.0); });
        makeSlider(tr("Tamanho da sala:"), 0, 100, c ? (int)llround(c->reverbSize * 100.0) : 50,
            [this](int v) { applyBuiltInValue("reverbSize", v / 100.0); });
    }
    else if (effectId == "pierrot_audio_ls") {
        auto* chk = new QCheckBox(tr("Ativar Reverb LS"));
        chk->setChecked(c && c->lsReverb);
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("lsReverb", v); });
        form->addRow(chk);

        auto makeSlider = [&](const QString& label, int min, int max, int val,
                              std::function<void(int)> slot) {
            auto* sl = new QSlider(Qt::Horizontal);
            sl->setRange(min, max);
            sl->setValue(val);
            auto* lbl = new QLabel(QString("%1%").arg(sl->value()));
            connect(sl, &QSlider::valueChanged, lbl, [lbl](int v) { lbl->setText(QString("%1%").arg(v)); });
            connect(sl, &QSlider::valueChanged, this, [slot](int v) { slot(v); });
            auto* row = new QHBoxLayout;
            row->addWidget(sl, 1);
            row->addWidget(lbl);
            form->addRow(label, row);
        };
        makeSlider(tr("Mix (úmido):"), 0, 100, c ? (int)llround(c->lsReverbMix * 100.0) : 30,
            [this](int v) { applyBuiltInValue("lsReverbMix", v / 100.0); });
        makeSlider(tr("Tamanho da sala:"), 0, 100, c ? (int)llround(c->lsReverbSize * 100.0) : 50,
            [this](int v) { applyBuiltInValue("lsReverbSize", v / 100.0); });
    }
    else if (effectId == "pierrot_audio_pitch") {
        auto* chk = new QCheckBox(tr("Ativar Pitch Shift"));
        chk->setChecked(c && c->pitch);
        connect(chk, &QCheckBox::toggled, this, [this](bool v) { applyBuiltInBool("pitch", v); });
        form->addRow(chk);

        auto* sl = new QSlider(Qt::Horizontal);
        sl->setRange(-12, 12); // semitons (o motor guarda em cents)
        sl->setValue(c ? (int)llround(c->pitchCents / 100.0) : 0);
        auto* lbl = new QLabel(QString("%1 st").arg(sl->value()));
        connect(sl, &QSlider::valueChanged, lbl, [lbl](int v) { lbl->setText(QString("%1 st").arg(v)); });
        connect(sl, &QSlider::valueChanged, this, [this](int v) { applyBuiltInValue("pitchCents", v * 100.0); });
        auto* row = new QHBoxLayout;
        row->addWidget(sl, 1);
        row->addWidget(lbl);
        form->addRow(tr("Tom:"), row);
    }

    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(inner);
    scroll->setStyleSheet(QStringLiteral("background:%1;").arg(themeColors().expressBg.name()));

    const auto& names = effectDisplayNames();
    const QString displayName = names.value(effectId, effectId);

    m_tabPages[effectId] = scroll;
    const int idx = m_tabs->addTab(scroll, displayName);
    m_tabMap[effectId] = idx;
    m_tabs->setCurrentIndex(idx);
}

// ── Aba de plugin OFX ────────────────────────────────────────────────────

void ExpressWidget::createOfxTab(const QString& pluginId)
{
    qInfo() << "[OFX] createOfxTab:" << pluginId
            << "- paramDefs disponíveis:" << m_ofxParamDefs.contains(pluginId)
            << "- qtd:" << m_ofxParamDefs.value(pluginId).size();

    if (m_tabMap.contains(pluginId)) {
        m_tabs->setCurrentIndex(m_tabMap[pluginId]);
        return;
    }

    const OfxPluginInfo* info = nullptr;
    for (const OfxPluginInfo& p : m_ofxPlugins)
        if (p.id == pluginId) { info = &p; break; }

    const QString titleText = info ? (info->name.isEmpty() ? info->id : info->name) : pluginId;

    auto* page = new QWidget;
    auto* pageLay = new QVBoxLayout(page);
    pageLay->setContentsMargins(0, 0, 0, 0);
    pageLay->setSpacing(0);

    // Cabeçalho com título, olho (toggle) e X (excluir).
    auto* header = new QWidget;
    header->setStyleSheet(QStringLiteral("background:%1;").arg(themeColors().expressBg.name()));
    auto* headerLay = new QHBoxLayout(header);
    headerLay->setContentsMargins(8, 8, 8, 4);
    headerLay->setSpacing(4);

    // Botão olho (toggle enabled/disabled).
    auto* eyeBtn = new QPushButton;
    eyeBtn->setFixedSize(24, 24);
    eyeBtn->setCursor(Qt::PointingHandCursor);
    eyeBtn->setToolTip(tr("Ativar/Desativar efeito"));
    eyeBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background:transparent; border:none; font-size:18px; }"
        "QPushButton:hover { background:rgba(255,255,255,0.1); }"));
    // Verifica estado atual do efeito no clipe.
    bool effectEnabled = true;
    if (m_currentClip) {
        for (const auto& fx : m_currentClip->ofxFx) {
            if (fx.pluginId == pluginId) {
                effectEnabled = fx.enabled;
                break;
            }
        }
    }
    eyeBtn->setText(effectEnabled ? QStringLiteral("\xE2\x97\x89") : QStringLiteral("\xE2\x97\x8B"));
    connect(eyeBtn, &QPushButton::clicked, this, [this, pluginId, eyeBtn]() {
        if (!m_currentClip) return;
        for (auto& fx : m_currentClip->ofxFx) {
            if (fx.pluginId == pluginId) {
                fx.enabled = !fx.enabled;
                eyeBtn->setText(fx.enabled
                    ? QStringLiteral("\xE2\x97\x89")
                    : QStringLiteral("\xE2\x97\x8B"));
                emit modified();
                break;
            }
        }
    });

    // Título.
    auto* title = new QLabel;
    title->setText(QStringLiteral("<b style='color:%2;'>%1</b>")
                       .arg(titleText, themeColors().text.name()));
    title->setStyleSheet(QStringLiteral("background:transparent;"));

    // Botão X (excluir efeito).
    auto* closeBtn = new QPushButton(QStringLiteral("\xC3\x97"));
    closeBtn->setFixedSize(24, 24);
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setToolTip(tr("Remover efeito"));
    closeBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background:transparent; border:none; color:%1; font-size:18px; }"
        "QPushButton:hover { background:rgba(255,0,0,0.3); }")
        .arg(themeColors().text.name()));
    connect(closeBtn, &QPushButton::clicked, this, [this, pluginId]() {
        if (!m_currentClip) return;
        // Remove efeito do clipe.
        for (int i = 0; i < m_currentClip->ofxFx.size(); ++i) {
            if (m_currentClip->ofxFx[i].pluginId == pluginId) {
                m_currentClip->ofxFx.removeAt(i);
                break;
            }
        }
        // Remove a aba.
        if (m_tabMap.contains(pluginId)) {
            int idx = m_tabMap[pluginId];
            m_tabMap.remove(pluginId);
            m_tabPages.remove(pluginId);
            m_tabs->removeTab(idx);
            // Reconstrói mapa de índices.
            m_tabMap.clear();
            for (int i = 0; i < m_tabs->count(); ++i) {
                for (auto it = m_tabPages.constBegin(); it != m_tabPages.constEnd(); ++it) {
                    if (m_tabs->widget(i) == it.value()) {
                        m_tabMap.insert(it.key(), i);
                        break;
                    }
                }
            }
            if (m_tabs->count() == 0) {
                m_tabs->hide();
                m_emptyLabel->show();
            }
        }
        emit modified();
    });

    headerLay->addWidget(eyeBtn);
    headerLay->addWidget(title, 1);
    headerLay->addWidget(closeBtn);
    pageLay->addWidget(header);

    if (info && !info->description.isEmpty()) {
        auto* desc = new QLabel(info->description);
        desc->setWordWrap(true);
        desc->setStyleSheet(QStringLiteral("color:%1; padding:4px 12px; font-size:11px; background:%2;")
            .arg(themeColors().expressDescText.name())
            .arg(themeColors().expressBg.name()));
        pageLay->addWidget(desc);
    }

    // Gera controles para os parâmetros descobertos.
    auto* paramsWidget = new QWidget;
    auto* paramsLayout = new QFormLayout(paramsWidget);
    paramsLayout->setContentsMargins(16, 8, 16, 8);
    paramsLayout->setSpacing(6);

    const auto& paramDefs = m_ofxParamDefs.value(pluginId);
    bool hasParams = false;

    qInfo() << "[OFX] createOfxTab: processando" << paramDefs.size() << "parâmetros para" << pluginId;

    // Coleta grupos para criar seções.
    QHash<QString, QGroupBox*> groupBoxes;
    auto getOrCreateGroup = [&](const QString& parentName) -> QGroupBox* {
        if (parentName.isEmpty()) return nullptr;
        if (groupBoxes.contains(parentName)) return groupBoxes[parentName];
        auto* gb = new QGroupBox(parentName);
        auto* gbl = new QFormLayout(gb);
        gbl->setContentsMargins(8, 8, 8, 8);
        gbl->setSpacing(4);
        groupBoxes[parentName] = gb;
        paramsLayout->addRow(gb);
        return gb;
    };

    for (const auto& pd : paramDefs) {
        const QString& paramName = pd.name;
        const QString& paramType = pd.type;
        const QString& paramLabel = pd.label.isEmpty() ? pd.name : pd.label;

        // Pula parâmetros secretos (mas não desabilitados — muitos plugins
        // definem params como disabled durante describe pois dependem de
        // outros params para serem habilitados dinamicamente).
        if (pd.secret) {
            qInfo() << "[OFX]   SKIP (secret):" << paramName << "type:" << paramType;
            continue;
        }

        qInfo() << "[OFX]   param:" << paramName << "type:" << paramType << "label:" << paramLabel;

        bool typeRecognized = (paramType == kOfxParamTypeDouble || paramType == kOfxParamTypeInteger
            || paramType == kOfxParamTypeBoolean || paramType == kOfxParamTypeChoice
            || paramType == kOfxParamTypeRGB || paramType == kOfxParamTypeRGBA
            || paramType == kOfxParamTypeString
            || paramType == kOfxParamTypeDouble2D || paramType == kOfxParamTypeInteger2D
            || paramType == kOfxParamTypeDouble3D || paramType == kOfxParamTypeInteger3D);
        if (!typeRecognized) {
            qWarning() << "[OFX]   TIPO NÃO RECONHECIDO:" << paramType << "para" << paramName;
        }

        // Encontra o índice do parâmetro no clipe (OfxPluginInstance).
        int paramIndex = -1;
        if (m_currentClip) {
            for (int i = 0; i < m_currentClip->ofxFx.size(); ++i) {
                if (m_currentClip->ofxFx[i].pluginId == pluginId) {
                    // Procura ou cria o parâmetro no instance
                    OfxPluginInstance& fx = m_currentClip->ofxFx[i];
                    // C4: o índice `j` é o que interessa. O código antigo
                    // descartava e fixava paramIndex no ÚLTIMO parâmetro —
                    // na primeira criação dava certo (params em ordem), mas
                    // em qualquer reconstrução da aba (trocar de clipe
                    // A→B→A, reabrir) todos os controles eram semeados com
                    // o valor do último, e o errado era gravado por cima.
                    int foundIdx = -1;
                    for (int j = 0; j < fx.params.size(); ++j) {
                        if (fx.params[j].key == paramName) {
                            foundIdx = j;
                            break;
                        }
                    }
                    const bool found = foundIdx >= 0;
                    if (!found) {
                        OfxParam p;
                        p.key = paramName;
                        // Usa valor padrão do metadata se disponível
                        if (pd.defaultValue.isValid())
                            p.value = pd.defaultValue;
                        else if (paramType == kOfxParamTypeBoolean)
                            p.value = false;
                        else if (paramType == kOfxParamTypeChoice)
                            p.value = 0;
                        else if (paramType == kOfxParamTypeString)
                            p.value = QString();
                        else
                            p.value = 0.0;
                        fx.params.append(p);
                    }
                    paramIndex = found ? foundIdx : int(fx.params.size()) - 1;
                    break;
                }
            }
        }

        // Determina o layout pai (group ou raiz).
        QFormLayout* targetLayout = paramsLayout;
        if (!pd.parent.isEmpty()) {
            QGroupBox* gb = getOrCreateGroup(pd.parent);
            if (gb) targetLayout = qobject_cast<QFormLayout*>(gb->layout());
            if (!targetLayout) targetLayout = paramsLayout;
        }

        if (paramType == kOfxParamTypeDouble || paramType == kOfxParamTypeInteger) {
            auto* spin = new QDoubleSpinBox;
            spin->setRange(pd.minVal, pd.maxVal);
            spin->setDecimals(paramType == kOfxParamTypeInteger ? 0 : (pd.digits > 0 ? pd.digits : 3));
            if (pd.increment > 0) spin->setSingleStep(pd.increment);
            spin->setValue(pd.defaultValue.isValid() ? pd.defaultValue.toDouble() : 0.0);
            spin->setStyleSheet(QStringLiteral(
                "QDoubleSpinBox { background:%1; }")
                .arg(themeColors().expressCardBg.name()));
            if (paramIndex >= 0 && m_currentClip) {
                // Encontra o plugin correto no clipe (não assume índice 0)
                for (const auto& fx : m_currentClip->ofxFx) {
                    if (fx.pluginId == pluginId && paramIndex < fx.params.size()) {
                        spin->setValue(fx.params[paramIndex].value.toDouble());
                        break;
                    }
                }
            }
            connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                [this, pluginId, paramName](double val) {
                    if (!m_currentClip) return;
                    for (auto& fx : m_currentClip->ofxFx) {
                        if (fx.pluginId == pluginId) {
                            for (auto& p : fx.params) {
                                if (p.key == paramName) { p.value = val; break; }
                            }
                            break;
                        }
                    }
                    emit modified();
                });
            targetLayout->addRow(paramLabel, spin);
            hasParams = true;
        }
        else if (paramType == kOfxParamTypeBoolean) {
            auto* check = new QCheckBox;
            check->setChecked(pd.defaultValue.isValid() ? pd.defaultValue.toBool() : false);
            check->setStyleSheet(QStringLiteral(
                "QCheckBox { color:%1; } QCheckBox::indicator { width:16px; height:16px; }")
                .arg(themeColors().text.name()));
            if (paramIndex >= 0 && m_currentClip) {
                // Encontra o plugin correto no clipe (não assume índice 0)
                for (const auto& fx : m_currentClip->ofxFx) {
                    if (fx.pluginId == pluginId && paramIndex < fx.params.size()) {
                        check->setChecked(fx.params[paramIndex].value.toBool());
                        break;
                    }
                }
            }
            connect(check, &QCheckBox::toggled, this,
                [this, pluginId, paramName](bool val) {
                    if (!m_currentClip) return;
                    for (auto& fx : m_currentClip->ofxFx) {
                        if (fx.pluginId == pluginId) {
                            for (auto& p : fx.params) {
                                if (p.key == paramName) { p.value = val; break; }
                            }
                            break;
                        }
                    }
                    emit modified();
                });
            targetLayout->addRow(paramLabel, check);
            hasParams = true;
        }
        else if (paramType == kOfxParamTypeChoice) {
            auto* combo = new QComboBox;
            combo->setStyleSheet(QStringLiteral(
                "QComboBox { background:%1; }")
                .arg(themeColors().expressCardBg.name()));
            // Adiciona opções do metadata (ou fallback numérico)
            if (!pd.choiceOptions.isEmpty()) {
                for (const QString& opt : pd.choiceOptions)
                    combo->addItem(opt);
            } else {
                // Fallback: tenta extrair do plugin, senão usa índices
                int defaultVal = pd.defaultValue.isValid() ? pd.defaultValue.toInt() : 0;
                combo->addItem(QString::number(defaultVal));
            }
            // Define valor inicial
            if (paramIndex >= 0 && m_currentClip) {
                for (const auto& fx : m_currentClip->ofxFx) {
                    if (fx.pluginId == pluginId && paramIndex < fx.params.size()) {
                        int idx = fx.params[paramIndex].value.toInt();
                        if (idx >= 0 && idx < combo->count())
                            combo->setCurrentIndex(idx);
                        break;
                    }
                }
            }
            connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                [this, pluginId, paramName](int val) {
                    if (!m_currentClip) return;
                    for (auto& fx : m_currentClip->ofxFx) {
                        if (fx.pluginId == pluginId) {
                            for (auto& p : fx.params) {
                                if (p.key == paramName) { p.value = val; break; }
                            }
                            break;
                        }
                    }
                    emit modified();
                });
            targetLayout->addRow(paramLabel, combo);
            hasParams = true;
        }
        else if (paramType == kOfxParamTypeRGB || paramType == kOfxParamTypeRGBA) {
            auto* colorBtn = new QPushButton;
            colorBtn->setFixedSize(60, 24);
            // A5: semeia do VALOR GRAVADO no clipe primeiro — o botão antigo
            // lia só pd.defaultValue (que no scan nem tem ramo de RGB, vira
            // 0.0 double) e caía sempre no verde: ao reabrir a aba a cor
            // mostrada era a default, e a default gravada era 0.0, que o
            // renderer nem encaixa no ramo de cor.
            QColor defaultColor;
            if (m_currentClip) {
                for (const auto& fx : m_currentClip->ofxFx) {
                    if (fx.pluginId != pluginId) continue;
                    for (const auto& p : fx.params) {
                        if (p.key == paramName
                            && p.value.metaType().id() == QMetaType::QColor) {
                            defaultColor = p.value.value<QColor>();
                            break;
                        }
                    }
                    break;
                }
            }
            if (!defaultColor.isValid() && pd.defaultValue.isValid())
                defaultColor = pd.defaultValue.value<QColor>();
            if (!defaultColor.isValid()) defaultColor = Qt::green;
            colorBtn->setStyleSheet(QStringLiteral(
                "QPushButton { background:%1; border:1px solid %2; border-radius:2px; }")
                .arg(defaultColor.name())
                .arg(themeColors().inputBorder.name()));
                connect(colorBtn, &QPushButton::clicked, this,
                    [this, colorBtn, pluginId, paramName, paramLabel, defaultColor]() {
                    QColor c = QColorDialog::getColor(defaultColor, this, paramLabel);
                    if (c.isValid()) {
                        colorBtn->setStyleSheet(QStringLiteral(
                            "QPushButton { background:%1; border:1px solid %2; border-radius:2px; }")
                            .arg(c.name(), themeColors().inputBorder.name()));
                        if (!m_currentClip) return;
                        for (auto& fx : m_currentClip->ofxFx) {
                            if (fx.pluginId == pluginId) {
                                for (auto& p : fx.params) {
                                    if (p.key == paramName) { p.value = c; break; }
                                }
                                break;
                            }
                        }
                        emit modified();
                    }
                });
            targetLayout->addRow(paramLabel, colorBtn);
            hasParams = true;
        }
        else if (paramType == kOfxParamTypeString) {
            auto* edit = new QLineEdit;
                    edit->setStyleSheet(QStringLiteral(
                        "QLineEdit { background:%1; }")
                        .arg(themeColors().expressCardBg.name()));
            if (paramIndex >= 0 && m_currentClip) {
                for (const auto& fx : m_currentClip->ofxFx) {
                    if (fx.pluginId == pluginId && paramIndex < fx.params.size()) {
                        edit->setText(fx.params[paramIndex].value.toString());
                        break;
                    }
                }
            }
            connect(edit, &QLineEdit::textChanged, this,
                [this, pluginId, paramName](const QString& val) {
                    if (!m_currentClip) return;
                    for (auto& fx : m_currentClip->ofxFx) {
                        if (fx.pluginId == pluginId) {
                            for (auto& p : fx.params) {
                                if (p.key == paramName) { p.value = val; break; }
                            }
                            break;
                        }
                    }
                    emit modified();
                });
            targetLayout->addRow(paramLabel, edit);
            hasParams = true;
        }
        else if (paramType == kOfxParamTypeDouble2D || paramType == kOfxParamTypeInteger2D) {
            auto* container = new QWidget;
            auto* hbox = new QHBoxLayout(container);
            hbox->setContentsMargins(0, 0, 0, 0);
            hbox->setSpacing(4);
            bool isInt = (paramType == kOfxParamTypeInteger2D);
            double defX = 0.0, defY = 0.0;
            if (pd.defaultValue.isValid()) {
                // DefaultValue pode ser um double (usamos como X, Y=0)
                defX = pd.defaultValue.toDouble();
            }
            for (int dim = 0; dim < 2; ++dim) {
                auto* spin = new QDoubleSpinBox;
                spin->setRange(pd.minVal, pd.maxVal);
                spin->setDecimals(isInt ? 0 : (pd.digits > 0 ? pd.digits : 3));
                if (pd.increment > 0) spin->setSingleStep(pd.increment);
                spin->setValue(dim == 0 ? defX : defY);
                spin->setPrefix(dim == 0 ? "X: " : "Y: ");
                spin->setStyleSheet(QStringLiteral(
                    "QDoubleSpinBox { background:%1; }")
                    .arg(themeColors().expressCardBg.name()));
                // Lê valor atual do clipe
                if (paramIndex >= 0 && m_currentClip) {
                    for (const auto& fx : m_currentClip->ofxFx) {
                        if (fx.pluginId == pluginId && paramIndex < fx.params.size()) {
                            // Para 2D, armazenamos como string "x,y" ou apenas o double
                            QString str = fx.params[paramIndex].value.toString();
                            if (str.contains(',')) {
                                QStringList parts = str.split(',');
                                if (dim < parts.size())
                                    spin->setValue(parts[dim].toDouble());
                            } else if (dim == 0) {
                                spin->setValue(fx.params[paramIndex].value.toDouble());
                            }
                            break;
                        }
                    }
                }
                connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                    [this, pluginId, paramName, dim](double val) {
                        if (!m_currentClip) return;
                        for (auto& fx : m_currentClip->ofxFx) {
                            if (fx.pluginId == pluginId) {
                                for (auto& p : fx.params) {
                                    if (p.key == paramName) {
                                        // Armazena como "x,y"
                                        QString str = p.value.toString();
                                        QStringList parts = str.contains(',') ? str.split(',') : QStringList{"0", "0"};
                                        while (parts.size() < 2) parts.append("0");
                                        parts[dim] = QString::number(val);
                                        p.value = parts.join(',');
                                        break;
                                    }
                                }
                                break;
                            }
                        }
                        emit modified();
                    });
                hbox->addWidget(spin);
            }
            targetLayout->addRow(paramLabel, container);
            hasParams = true;
        }
    }

    if (!hasParams) {
        auto* note = new QLabel(tr("Nenhum parâmetro descoberto.\nO plugin pode não expor parâmetros editáveis."));
        note->setAlignment(Qt::AlignCenter);
        note->setStyleSheet(QStringLiteral("color:%1; font-size:11px; padding:12px; background:%2;")
            .arg(themeColors().expressDescText.name())
            .arg(themeColors().expressBg.name()));
        pageLay->addWidget(note);
    } else {
        auto* scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setWidget(paramsWidget);
        scroll->setStyleSheet(QStringLiteral("QScrollArea { background:%1; border:none; }")
            .arg(themeColors().expressBg.name()));
        pageLay->addWidget(scroll);
    }
    pageLay->addStretch(1);

    m_tabPages[pluginId] = page;
    const int idx = m_tabs->addTab(page, titleText);
    m_tabMap[pluginId] = idx;
    m_tabs->setCurrentIndex(idx);

    qInfo() << "[OFX] createOfxTab: aba criada para" << pluginId
            << "- hasParams:" << hasParams
            << "- tabs visível:" << m_tabs->isVisible()
            << "- emptyLabel visível:" << m_emptyLabel->isVisible();
}

// ── Aplicação de valores ─────────────────────────────────────────────────

void ExpressWidget::applyBuiltInValue(const QString& key, double value)
{
    if (!m_currentClip) return;
    if (key == "brightness") m_currentClip->brightness = value;
    else if (key == "contrast") m_currentClip->contrast = value;
    else if (key == "saturation") m_currentClip->saturation = value;
    else if (key == "blur") m_currentClip->blur = value;
    else if (key == "chromaKeySimilarity") m_currentClip->chromaKeySimilarity = value;
    else if (key == "chromaKeySoftness") m_currentClip->chromaKeySoftness = value;
    else if (key == "chromaKeySpillSuppress") m_currentClip->chromaKeySpillSuppress = value;
    else if (key == "psxDither") m_currentClip->psxDither = std::clamp(value, 0.0, 1.0);
    else if (key == "psxBits") m_currentClip->psxBits = qBound(3, (int)value, 8);
    else if (key == "filmGrainAmount") m_currentClip->filmGrainAmount = std::clamp(value, 0.0, 1.0);
    else if (key == "filmGrainSize") m_currentClip->filmGrainSize = qBound(1, (int)value, 4);
    else if (key == "lainkaSkip") m_currentClip->lainkaSkip = qMax(1, (int)value);
    else if (key == "lainkaJitterPos") m_currentClip->lainkaJitterPos = value;
    else if (key == "lainkaJitterRot") m_currentClip->lainkaJitterRot = value;
    else if (key == "lainkaJitterScale") m_currentClip->lainkaJitterScale = value;
    else if (key == "lainkaFlicker") m_currentClip->lainkaFlicker = value;
    else if (key == "lainkaFlickerSpeed") m_currentClip->lainkaFlickerSpeed = value;
    else if (key == "lainkaWarpAmount") m_currentClip->lainkaWarpAmount = value;
    else if (key == "lainkaWarpSpeed") m_currentClip->lainkaWarpSpeed = value;
    else if (key == "lainkaWarpGrid") m_currentClip->lainkaWarpGrid = qMax(4, (int)value);
    else if (key == "lainkaOnionSkin") m_currentClip->lainkaOnionSkin = value;
    else if (key == "lainkaDustAmount") m_currentClip->lainkaDustAmount = value;
    else if (key == "lainkaScratchAmount") m_currentClip->lainkaScratchAmount = value;
    else if (key == "lainkaTargetFps") m_currentClip->lainkaTargetFps = qMax(1, (int)value);
    else if (key == "lainkaMotionBlur") m_currentClip->lainkaMotionBlur = value;
    else if (key == "lainkaOpacity") m_currentClip->lainkaOpacity = value;
    else if (key == "particlesType") m_currentClip->particlesType = qBound(0, (int)value, 2);
    else if (key == "particlesAmount") m_currentClip->particlesAmount = value;
    else if (key == "particlesSpeed") m_currentClip->particlesSpeed = value;
    else if (key == "particlesSize") m_currentClip->particlesSize = value;
    else if (key == "particlesDirection") m_currentClip->particlesDirection = value;
    else if (key == "vhsTracking") m_currentClip->vhsTracking = value;
    else if (key == "vhsDropout") m_currentClip->vhsDropout = value;
    else if (key == "vhsBleed") m_currentClip->vhsBleed = value;
    else if (key == "vhsWow") m_currentClip->vhsWow = value;
    else if (key == "gbPalette") m_currentClip->gbPalette = qBound(0, (int)value, 4);
    else if (key == "gbAmount") m_currentClip->gbAmount = value;
    else if (key == "peakyExposure") m_currentClip->peakyExposure = std::clamp(value, -1.0, 1.0);
    else if (key == "peakyContrast") m_currentClip->peakyContrast = std::clamp(value, 0.5, 2.0);
    else if (key == "peakySaturation") m_currentClip->peakySaturation = std::clamp(value, 0.0, 1.0);
    else if (key == "peakyTeal") m_currentClip->peakyTeal = std::clamp(value, 0.0, 0.5);
    else if (key == "peakyWarm") m_currentClip->peakyWarm = std::clamp(value, 0.0, 0.4);
    else if (key == "peakyVignette") m_currentClip->peakyVignette = std::clamp(value, 0.0, 1.0);
    else if (key == "peakyGrain") m_currentClip->peakyGrain = std::clamp(value, 0.0, 0.2);
    else if (key == "ghostStrength") m_currentClip->ghostStrength = value;
    else if (key == "ghostThreshold") m_currentClip->ghostThreshold = value;
    else if (key == "interlaceAmount") m_currentClip->interlaceAmount = value;
    else if (key == "lowResWidth") m_currentClip->lowResWidth = qBound(160, (int)value, 640);
    else if (key == "lainkaAntialias") m_currentClip->lainkaAntialias = qBound(0, (int)value, 2);
    else if (key == "motionAmount") m_currentClip->motionAmount = value;
    else if (key == "motionAngle") m_currentClip->motionAngle = value;
    else if (key == "motionSamples") m_currentClip->motionSamples = qMax(1, (int)value);
    else if (key == "eqLow")     m_currentClip->eqLow = std::clamp(value, -12.0, 12.0);
    else if (key == "eqMid")     m_currentClip->eqMid = std::clamp(value, -12.0, 12.0);
    else if (key == "eqHigh")    m_currentClip->eqHigh = std::clamp(value, -12.0, 12.0);
    else if (key == "reverbMix") m_currentClip->reverbMix = std::clamp(value, 0.0, 1.0);
    else if (key == "reverbSize") m_currentClip->reverbSize = std::clamp(value, 0.0, 1.0);
    else if (key == "lsReverbMix") m_currentClip->lsReverbMix = std::clamp(value, 0.0, 1.0);
    else if (key == "lsReverbSize") m_currentClip->lsReverbSize = std::clamp(value, 0.0, 1.0);
    else if (key == "pitchCents") m_currentClip->pitchCents = std::clamp(value, -1200.0, 1200.0);
    emit modified();
}

void ExpressWidget::applyBuiltInBool(const QString& key, bool value)
{
    if (!m_currentClip) return;
    if (key == "grayscale") m_currentClip->grayscale = value;
    else if (key == "chromaKey") m_currentClip->chromaKey = value;
    else if (key == "psxEnabled") m_currentClip->psxEnabled = value;
    else if (key == "filmGrain") m_currentClip->filmGrain = value;
    else if (key == "peakyEnabled") m_currentClip->peakyEnabled = value;
    else if (key == "particlesEnabled") m_currentClip->particlesEnabled = value;
    else if (key == "vhsEnabled") m_currentClip->vhsEnabled = value;
    else if (key == "vhsHeadSwitch") m_currentClip->vhsHeadSwitch = value;
    else if (key == "vhsOsd") m_currentClip->vhsOsd = value;
    else if (key == "gbEnabled") m_currentClip->gbEnabled = value;
    else if (key == "ghostEnabled") m_currentClip->ghostEnabled = value;
    else if (key == "interlaceEnabled") m_currentClip->interlaceEnabled = value;
    else if (key == "lowResEnabled") m_currentClip->lowResEnabled = value;
    else if (key == "lainkaEnabled") m_currentClip->lainkaEnabled = value;
    else if (key == "motionEnabled") m_currentClip->motionEnabled = value;
    else if (key == "reverb") {
        m_currentClip->reverb = value;
        if (value && m_currentClip->reverbMix <= 0.0) m_currentClip->reverbMix = 0.35;
        if (value && m_currentClip->reverbSize <= 0.0) m_currentClip->reverbSize = 0.5;
    }
    else if (key == "lsReverb") {
        m_currentClip->lsReverb = value;
        if (value && m_currentClip->lsReverbMix <= 0.0) m_currentClip->lsReverbMix = 0.30;
        if (value && m_currentClip->lsReverbSize <= 0.0) m_currentClip->lsReverbSize = 0.5;
    }
    else if (key == "pitch") {
        m_currentClip->pitch = value;
    }
    else if (key == "eqExpress") {
        if (value) {
            if (std::fabs(m_currentClip->eqLow) <= 0.01
                && std::fabs(m_currentClip->eqMid) <= 0.01
                && std::fabs(m_currentClip->eqHigh) <= 0.01) {
                m_currentClip->eqLow = 0.0;
                m_currentClip->eqMid = 1.5;
                m_currentClip->eqHigh = 1.0;
            }
        } else {
            m_currentClip->eqLow = m_currentClip->eqMid = m_currentClip->eqHigh = 0.0;
        }
    }
    emit modified();
}

// ── Drag & Drop ──────────────────────────────────────────────────────────

void ExpressWidget::dragEnterEvent(QDragEnterEvent* e)
{
    if (e->mimeData()->hasFormat(QLatin1String(kMimeEffect)))
        e->acceptProposedAction();
}

void ExpressWidget::dropEvent(QDropEvent* e)
{
    const QMimeData* md = e->mimeData();
    if (!md->hasFormat(QLatin1String(kMimeEffect))) { e->ignore(); return; }

    const QString effectId = QString::fromUtf8(md->data(QLatin1String(kMimeEffect)));
    if (effectId.isEmpty()) { e->ignore(); return; }

    addEffect(effectId);
    e->acceptProposedAction();
    e->accept();
}

// ── Aba de plugin frei0r ─────────────────────────────────────────────────
// Formulário simples: um slider/spin por parâmetro DOUBLE/BOOL; POSITION e
// COLOR ficam com os defaults editáveis quando fáceis (cor via QColorDialog).

void ExpressWidget::createFrei0rTab(const QString& pluginName)
{
    const QString effectId = QStringLiteral("frei0r:") + pluginName;
    if (m_tabMap.contains(effectId)) {
        m_tabs->setCurrentIndex(m_tabMap[effectId]);
        return;
    }

    Frei0rPluginInfo info;
    info.name = pluginName;
    info.label = pluginName;
    for (const Frei0rPluginInfo& p : m_frei0rPlugins)
        if (p.name == pluginName) { info = p; break; }
    if (m_frei0rManager) {
        if (const Frei0rPluginInfo* p = m_frei0rManager->findPlugin(pluginName))
            info = *p;
    }

    Frei0rEffect* fxPtr = nullptr;
    if (m_currentClip) {
        for (Frei0rEffect& fx : m_currentClip->frei0rFx)
            if (fx.pluginName == pluginName) { fxPtr = &fx; break; }
    }

    auto* page = new QWidget;
    auto* pageLay = new QVBoxLayout(page);
    pageLay->setContentsMargins(8, 8, 8, 8);

    auto* header = new QWidget;
    auto* headerLay = new QHBoxLayout(header);
    headerLay->setContentsMargins(0, 0, 0, 4);
    auto* eyeBtn = new QPushButton;
    eyeBtn->setFixedSize(24, 24);
    eyeBtn->setToolTip(tr("Ativar/Desativar"));
    const bool en = fxPtr ? fxPtr->enabled : true;
    eyeBtn->setText(en ? QStringLiteral("\xE2\x97\x89") : QStringLiteral("\xE2\x97\x8B"));
    connect(eyeBtn, &QPushButton::clicked, this, [this, pluginName, eyeBtn]() {
        if (!m_currentClip) return;
        for (auto& fx : m_currentClip->frei0rFx) {
            if (fx.pluginName == pluginName) {
                fx.enabled = !fx.enabled;
                eyeBtn->setText(fx.enabled ? QStringLiteral("\xE2\x97\x89")
                                           : QStringLiteral("\xE2\x97\x8B"));
                emit modified();
                break;
            }
        }
    });
    auto* title = new QLabel(QStringLiteral("<b>%1</b>").arg(info.label));
    auto* closeBtn = new QPushButton(QStringLiteral("\xC3\x97"));
    closeBtn->setFixedSize(24, 24);
    closeBtn->setToolTip(tr("Remover efeito"));
    connect(closeBtn, &QPushButton::clicked, this, [this, effectId]() {
        removeEffectFromClip(effectId);
        if (m_tabMap.contains(effectId)) {
            const int idx = m_tabMap[effectId];
            m_tabMap.remove(effectId);
            m_tabPages.remove(effectId);
            m_tabs->removeTab(idx);
        }
    });
    headerLay->addWidget(eyeBtn);
    headerLay->addWidget(title, 1);
    headerLay->addWidget(closeBtn);
    pageLay->addWidget(header);

    auto* form = new QFormLayout;
    form->setContentsMargins(0, 0, 0, 0);
    int vi = 0;
    int ci = 0;
    for (int p = 0; p < info.paramTypes.size(); ++p) {
        const int type = info.paramTypes.value(p, F0R_PARAM_DOUBLE);
        const QString pname = info.paramNames.value(p, QString::number(p));
        const QString hint = info.paramHints.value(p);
        if (type == 3 /* POSITION */) {
            auto* row = new QWidget;
            auto* rowLay = new QHBoxLayout(row);
            rowLay->setContentsMargins(0, 0, 0, 0);
            auto* sx = new QDoubleSpinBox;
            auto* sy = new QDoubleSpinBox;
            for (auto* s : {sx, sy}) {
                s->setRange(0.0, 1.0);
                s->setSingleStep(0.01);
                s->setDecimals(3);
                rowLay->addWidget(s);
            }
            if (fxPtr && vi + 1 < fxPtr->values.size()) {
                sx->setValue(fxPtr->values[vi]);
                sy->setValue(fxPtr->values[vi + 1]);
            } else {
                sx->setValue(0.5); sy->setValue(0.5);
            }
            const int slot = vi;
            connect(sx, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                    [this, pluginName, slot](double v) {
                if (!m_currentClip) return;
                for (auto& fx : m_currentClip->frei0rFx)
                    if (fx.pluginName == pluginName && slot < fx.values.size()) {
                        fx.values[slot] = v; emit modified(); break;
                    }
            });
            connect(sy, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                    [this, pluginName, slot](double v) {
                if (!m_currentClip) return;
                for (auto& fx : m_currentClip->frei0rFx)
                    if (fx.pluginName == pluginName && slot + 1 < fx.values.size()) {
                        fx.values[slot + 1] = v; emit modified(); break;
                    }
            });
            form->addRow(pname, row);
            vi += 2;
        } else if (type == 2 /* COLOR */) {
            auto* btn = new QPushButton;
            QColor col = fxPtr ? fxPtr->colors.value(ci, info.paramDefaultColors.value(p))
                               : info.paramDefaultColors.value(p, QColor(255, 255, 255));
            if (!col.isValid()) col = QColor(255, 255, 255);
            btn->setStyleSheet(
                QStringLiteral("background:%1; min-height:22px; border:1px solid %2;")
                    .arg(col.name(), themeColors().inputBorder.name()));
            const int cslot = ci;
            connect(btn, &QPushButton::clicked, this, [this, pluginName, cslot, btn]() {
                if (!m_currentClip) return;
                QColor cur(255, 255, 255);
                for (const auto& fx : m_currentClip->frei0rFx)
                    if (fx.pluginName == pluginName) { cur = fx.colors.value(cslot, cur); break; }
                const QColor nc = QColorDialog::getColor(cur, this, tr("Cor do parâmetro"));
                if (!nc.isValid()) return;
                for (auto& fx : m_currentClip->frei0rFx)
                    if (fx.pluginName == pluginName) {
                        if (fx.colors.size() <= cslot) fx.colors.resize(cslot + 1);
                        fx.colors[cslot] = nc;
                        btn->setStyleSheet(QStringLiteral(
                            "background:%1; min-height:22px; border:1px solid %2;")
                                               .arg(nc.name(), themeColors().inputBorder.name()));
                        emit modified();
                        break;
                    }
            });
            form->addRow(pname, btn);
            ++ci;
        } else {
            auto* spin = new QDoubleSpinBox;
            if (type == 0 /* BOOL */) {
                spin->setRange(0.0, 1.0);
                spin->setSingleStep(1.0);
                spin->setDecimals(0);
            } else {
                const double def = info.paramDefaults.value(p, 0.0);
                const double lo = std::min(0.0, def * 2.0 - 1.0);
                const double hi = std::max(1.0, def * 2.0 + 1.0);
                spin->setRange(lo, hi);
                spin->setSingleStep(0.01);
                spin->setDecimals(3);
            }
            spin->setValue(fxPtr && vi < fxPtr->values.size()
                               ? fxPtr->values[vi]
                               : info.paramDefaults.value(p, 0.0));
            if (!hint.isEmpty()) spin->setToolTip(hint);
            const int slot = vi;
            connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                    [this, pluginName, slot](double v) {
                if (!m_currentClip) return;
                for (auto& fx : m_currentClip->frei0rFx)
                    if (fx.pluginName == pluginName && slot < fx.values.size()) {
                        fx.values[slot] = v; emit modified(); break;
                    }
            });
            form->addRow(pname, spin);
            ++vi;
        }
    }
    if (info.paramNames.isEmpty()) {
        pageLay->addWidget(new QLabel(tr("(sem parâmetros editáveis)")));
    }
    pageLay->addLayout(form);
    pageLay->addStretch();

    m_tabMap[effectId] = m_tabs->addTab(page, info.label.isEmpty() ? pluginName : info.label);
    m_tabPages[effectId] = page;
    m_tabs->setCurrentIndex(m_tabMap[effectId]);
}
