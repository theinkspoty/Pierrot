// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/dialogs/ProjectSettingsDialog.h"
#include "ui/core/Theme.h"

#include <QSpinBox>
#include <QComboBox>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QLabel>
#include <QCheckBox>
#include <QPushButton>

#include <algorithm>
#include <climits>

namespace {
int gcd(int a, int b) { while (b) { int t = a % b; a = b; b = t; } return a; }
}

// Presets de projeto estilo Vegas: pasta de resolução/fps.
struct ProjectPreset { const char* label; int w, h, fps; };
static const ProjectPreset kPresets[] = {
    { "720p (HD) · 25fps",   1280, 720,  25 },
    { "720p (HD) · 30fps",   1280, 720,  30 },
    { "1080p (Full HD) · 24fps", 1920, 1080, 24 },
    { "1080p (Full HD) · 30fps", 1920, 1080, 30 },
    { "1080p (Full HD) · 60fps", 1920, 1080, 60 },
    { "4K UHD · 30fps",      3840, 2160, 30 },
    { "Personalizado",       0, 0, 0 },
};
constexpr int kPresetCount = (int)(sizeof(kPresets) / sizeof(kPresets[0]));

ProjectSettingsDialog::ProjectSettingsDialog(int width, int height, int fps,
                                             bool useProxies, QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(tr("Configurações do projeto"));
    setMinimumWidth(480);

    setStyleSheet(dialogStyleSheet());

    m_preset = new QComboBox(this);
    for (const ProjectPreset& p : kPresets)
        m_preset->addItem(tr(p.label));

    m_w = new QSpinBox(this);
    m_w->setRange(64, 7680);
    m_w->setValue(width);
    m_h = new QSpinBox(this);
    m_h->setRange(64, 4320);
    m_h->setValue(height);

    m_fps = new QComboBox(this);
    for (int f : {24, 25, 30, 50, 60, 120})
        m_fps->addItem(QString("%1 fps").arg(f), f);
    const int idx = m_fps->findData(fps);
    if (idx >= 0) m_fps->setCurrentIndex(idx);
    else if (fps > 0) {
        // Projeto com fps fora da lista padrão: mostra o VALOR REAL em vez
        // de cair em24 em silêncio (o OK salvaria24 errado). Mesmo formato
        // da lista, sem tr (precedente da linha acima).
        m_fps->addItem(QString("%1 fps").arg(fps), fps);
        m_fps->setCurrentIndex(m_fps->count() - 1);
    }

    // Rótulo da proporção (ex.: 16:9). Dourado quando a proporção NOVA
    // difere da do projeto — mostra na hora o que muda ao trocar (PJ2).
    m_aspect = new QLabel(this);
    m_aspect->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_aspect->setStyleSheet(QStringLiteral("color:%1;").arg(themeColors().placeholderText.name()));
    m_origW = width;
    m_origH = height;

    // Detecta qual preset corresponde às configurações atuais.
    for (int i = 0; i < kPresetCount - 1; ++i)
        if (kPresets[i].w == width && kPresets[i].h == height
            && kPresets[i].fps == fps) {
            m_preset->setCurrentIndex(i);
            break;
        }
    connect(m_preset, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int i) {
        if (i >= 0 && i < kPresetCount - 1) {
            const ProjectPreset& p = kPresets[i];
            m_applyingPreset = true;
            m_w->setValue(p.w);
            m_h->setValue(p.h);
            const int fi = m_fps->findData(p.fps);
            if (fi >= 0) m_fps->setCurrentIndex(fi);
            m_applyingPreset = false;
        }
        updateAspect();
    });
    auto* resLay = new QHBoxLayout;
    resLay->addWidget(m_w, 1);
    resLay->addWidget(new QLabel(tr("x"), this));
    resLay->addWidget(m_h, 1);

    auto* vidForm = new QFormLayout;
    vidForm->addRow(tr("Preset:"), m_preset);
    vidForm->addRow(tr("Resolução:"), resLay);
    vidForm->addRow(tr("Proporção:"), m_aspect);
    vidForm->addRow(tr("Quadros/s:"), m_fps);
    // Limites VISÍVEIS (PJ2): o que os campos aceitam, sem precisar
    // descobrir empurrando o spin até o fim.
    int fpsLo = INT_MAX, fpsHi = 0;
    for (int i = 0; i < m_fps->count(); ++i) {
        const int f = m_fps->itemData(i).toInt();
        fpsLo = std::min(fpsLo, f);
        fpsHi = std::max(fpsHi, f);
    }
    auto* rangeHint = new QLabel(this);
    rangeHint->setStyleSheet(QStringLiteral("color:%1;")
                                 .arg(themeColors().placeholderText.name()));
    rangeHint->setText(tr("Limites: %1–%2 × %3–%4 px · %5–%6 fps")
                           .arg(m_w->minimum()).arg(m_w->maximum())
                           .arg(m_h->minimum()).arg(m_h->maximum())
                           .arg(fpsLo).arg(fpsHi));
    vidForm->addRow(QString(), rangeHint);

    auto* videoBox = new QGroupBox(tr("Vídeo"), this);
    videoBox->setLayout(vidForm);

    m_proxies = new QCheckBox(tr("Usar proxies (editar com transcode leve, qualidade cheia no export)"), this);
    m_proxies->setChecked(useProxies);
    m_proxies->setStyleSheet(QStringLiteral("color:%1;").arg(themeColors().text.name()));
    m_proxies->setToolTip(tr("Fontes 2K+ são transcondificadas para o preview e \n"
                             "thumbs (rápido). Desligue para decodificar o original \n"
                             "no preview. A exportação sempre usa o original."));

    auto* perfBox = new QGroupBox(tr("Desempenho"), this);
    auto* perfLay = new QVBoxLayout(perfBox);
    perfLay->addWidget(m_proxies);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("OK"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancelar"));

    // Mudar manualmente marca como "Personalizado".
    auto markCustom = [this]() {
        if (m_applyingPreset) return;
        m_preset->setCurrentIndex(kPresetCount - 1);
        updateAspect();
    };
    connect(m_w, QOverload<int>::of(&QSpinBox::valueChanged), this, markCustom);
    connect(m_h, QOverload<int>::of(&QSpinBox::valueChanged), this, markCustom);
    connect(m_fps, QOverload<int>::of(&QComboBox::currentIndexChanged), this, markCustom);

    updateAspect();

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 12, 16, 12);
    lay->setSpacing(10);
    lay->addWidget(videoBox);
    lay->addWidget(perfBox);
    lay->addWidget(buttons);
}

void ProjectSettingsDialog::updateAspect() {
    const int w = m_w->value(), h = m_h->value();
    const int g = gcd(qMax(1, w), qMax(1, h));
    const QString ratio = (g > 0) ? QString("%1:%2").arg(w / g).arg(h / g) : QStringLiteral("-");
    m_aspect->setText(QString("%1 × %2 (%3)").arg(w).arg(h).arg(ratio));
    // Destaque quando a proporção difere da do projeto (PJ2): o usuário
    // vê na hora, em dourado, que o FORMATO vai mudar ao confirmar.
    const int go = gcd(qMax(1, m_origW), qMax(1, m_origH));
    const QString ratioOrig = (go > 0) ? QString("%1:%2").arg(m_origW / go).arg(m_origH / go)
                                       : QStringLiteral("-");
    const QColor c = (ratio != ratioOrig) ? themeColors().accentGold
                                          : themeColors().placeholderText;
    m_aspect->setStyleSheet(QStringLiteral("color:%1;").arg(c.name()));
}

int ProjectSettingsDialog::width() const { return m_w->value(); }
int ProjectSettingsDialog::height() const { return m_h->value(); }
int ProjectSettingsDialog::fps() const { return m_fps->currentData().toInt(); }
bool ProjectSettingsDialog::usesProxies() const { return m_proxies->isChecked(); }
