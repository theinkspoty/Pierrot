// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/core/Theme.h"
#include <QApplication>
#include <QSettings>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

static ThemeColors s_current;
static AppTheme s_currentTheme = AppTheme::Dark;


static ThemeColors makeDarkPalette() {
    // Fidelidade Adobe Premiere Pro (tema escuro padrão), medida de
    // screenshots do app: chrome 100% neutro (#232323 painéis, #121212 área
    // de trilhos), texto #E1E1E1, e UM único acento — o azul Adobe #2680EB —
    // reservado para seleção, foco, playhead e valores numéricos. A cor vive
    // no conteúdo (clipes, waveforms, labels), nunca no chrome.
    ThemeColors c;
    c.window            = QColor(0x23, 0x23, 0x23);
    c.windowText        = QColor(0xE1, 0xE1, 0xE1);
    c.base              = QColor(0x1B, 0x1B, 0x1B);
    c.alternateBase     = QColor(0x20, 0x20, 0x20);
    c.text              = QColor(0xE1, 0xE1, 0xE1);
    c.button            = QColor(0x38, 0x38, 0x38);
    c.buttonText        = QColor(0xE1, 0xE1, 0xE1);
    c.brightText        = Qt::red;
    c.link              = QColor(0x26, 0x80, 0xEB);
    c.highlight         = QColor(0x26, 0x80, 0xEB);
    c.highlightedText   = Qt::white;
    c.toolTipBase       = QColor(0x2A, 0x2A, 0x2A);
    c.toolTipText       = QColor(0xE1, 0xE1, 0xE1);
    c.placeholderText   = QColor(0x7A, 0x7A, 0x7A);
    c.disabledText      = QColor(0x5C, 0x5C, 0x5C);
    c.disabledWindowText= QColor(0x5C, 0x5C, 0x5C);

    c.monitorBg         = QColor(0x0E, 0x0E, 0x0E); // nível 1: letterbox do monitor
    c.canvasBg          = QColor(0x00, 0x00, 0x00); // nível 2: o vídeo em si
    c.canvasBorder      = QColor(0x0A, 0x0A, 0x0A);
    c.monitorLabel      = QColor(0x9A, 0x9A, 0x9A);

    c.timelineBg        = QColor(0x18, 0x18, 0x18); // nível 3: timeline (entre monitor e painéis)
    c.timelineGrid      = QColor(0x23, 0x23, 0x23);
    c.rulerBg           = QColor(0x1A, 0x1A, 0x1A);
    c.rulerText         = QColor(0x9A, 0x9A, 0x9A);
    c.rulerTick         = QColor(0x3A, 0x3A, 0x3A);
    c.rulerTickMajor    = QColor(0x55, 0x55, 0x55);
    c.trackBg           = QColor(0x12, 0x12, 0x12);
    c.trackBgAlt        = QColor(0x0F, 0x0F, 0x0F);
    c.trackBorder       = QColor(0x08, 0x08, 0x08);
    c.trackLabelBg      = QColor(0x1A, 0x1A, 0x1A);
    c.trackLabelText    = QColor(0xD5, 0xD5, 0xD5);
    c.clipBg            = QColor(0x26, 0x26, 0x26);   // fundo neutro dos clipes de vídeo
    c.clipBorder        = QColor(0x14, 0x14, 0x14);
    c.clipBorderSelect  = QColor(0xFF, 0xD0, 0x40);   // seleção = borda dourada (Vegas)
    c.clipBorderSecondary = QColor(0xFF, 0xD0, 0x40, 120);
    c.clipText          = QColor(0xEA, 0xEA, 0xEA);
    c.clipThumbBorder   = QColor(0x14, 0x14, 0x14);
    c.playhead          = QColor(0x26, 0x80, 0xEB);   // CTI azul Adobe
    c.playheadHandle    = QColor(0x26, 0x80, 0xEB);
    c.selectionRect     = QColor(0x26, 0x80, 0xEB, 60);
    c.selectionFill     = QColor(0x26, 0x80, 0xEB, 28);

    c.transportBg       = QColor(0x1E, 0x1E, 0x1E);
    c.transportBorder   = QColor(0x0F, 0x0F, 0x0F);

    c.dockTitleBg       = QColor(0x1E, 0x1E, 0x1E);
    c.dockTitleBgHover  = QColor(0x26, 0x26, 0x26);
    c.dockTitleText     = QColor(0xC8, 0xC8, 0xC8);
    c.dockBorder        = QColor(0x0C, 0x0C, 0x0C);
    c.dockCloseHover    = QColor(0xE8, 0x11, 0x23);   // vermelho estilo Adobe/SO

    c.inputBg           = QColor(0x1B, 0x1B, 0x1B);
    c.inputBorder       = QColor(0x3A, 0x3A, 0x3A);
    c.inputFocus        = QColor(0x26, 0x80, 0xEB);
    c.inputFocusNeutral = QColor(0x5C, 0x60, 0x68);
    c.ctrlHover         = QColor(0x3A, 0x3E, 0x48);
    c.ctrlPress         = QColor(0x31, 0x32, 0x36);
    c.toolBtnBg         = QColor(0, 0, 0, 0);      // transparente (status quo)
    c.toolBtnHover      = QColor(0x0A, 0x0A, 0x0A, 70);
    c.toolBtnChecked    = QColor(0x26, 0x80, 0xEB, 55);
    c.spinText          = QColor(0x4D, 0xA3, 0xFF);   // valores numéricos azuis

    c.btnPrimary        = QColor(0x26, 0x80, 0xEB);
    c.btnPrimaryText    = QColor(0xFF, 0xFF, 0xFF);
    c.btnHover          = QColor(0x3E, 0x3E, 0x3E);
    c.btnActive         = QColor(0x26, 0x80, 0xEB);

    c.accent            = QColor(0x26, 0x80, 0xEB);
    c.accentGold        = QColor(0xFF, 0xB3, 0x40);
    c.iconNormal        = QColor(0xB8, 0xB8, 0xB8);
    c.iconMuted         = QColor(0x6E, 0x6E, 0x6E);

    c.tabBg             = QColor(0x1A, 0x1A, 0x1A);
    c.tabSelected       = QColor(0x26, 0x26, 0x26);
    c.tabSelectedText   = Qt::white;
    c.tabBorder         = QColor(0x26, 0x80, 0xEB);

    c.scrollbarBg       = QColor(0x12, 0x12, 0x12);
    c.scrollbarHandle   = QColor(0x4A, 0x4A, 0x4A);
    c.scrollbarHover    = QColor(0x60, 0x60, 0x60);

    c.welcomeBgTop      = QColor(0x1E, 0x1E, 0x20);
    c.welcomeBgBottom   = QColor(0x12, 0x12, 0x14);
    c.welcomeBtnGradStart = QColor(0x14, 0x73, 0xE6);
    c.welcomeBtnGradEnd   = QColor(0x26, 0x8C, 0xF5);

    c.expressBg         = QColor(0x23, 0x23, 0x23);
    c.expressCardBg     = QColor(0x2A, 0x2A, 0x2A);
    c.expressDescText   = QColor(0x9A, 0x9A, 0x9A);
    c.effectsSearchBg   = QColor(0x1B, 0x1B, 0x1B);
    c.effectsTreeBg     = QColor(0x1E, 0x1E, 0x1E);
    c.effectsPreviewBg  = QColor(0x12, 0x12, 0x12);

    c.graphBg           = QColor(0x16, 0x16, 0x16);
    c.graphGrid         = QColor(0x26, 0x26, 0x26);
    c.graphLine         = QColor(0x26, 0x80, 0xEB);
    c.graphKeyframe     = QColor(0xC4, 0xC8, 0xD2);
    c.graphLabel        = QColor(0x9A, 0x9A, 0x9A);
    c.graphRuler        = QColor(0x1A, 0x1A, 0x1A);
    c.graphAxis         = QColor(0x3A, 0x3A, 0x3A);
    c.graphRulerText    = QColor(0x96, 0x99, 0xA0);
    c.graphHandle       = QColor(0x26, 0x80, 0xEB);
    c.graphSel          = QColor(0x78, 0xE6, 0x96);   // verde (o de sempre)
    c.graphActive       = c.accentGold;

    c.pantaloneBg         = QColor(0x16, 0x16, 0x16);
    c.pantaloneRegion     = QColor(0x26, 0x80, 0xEB, 60);
    c.pantaloneHandle     = QColor(0x26, 0x80, 0xEB);

    c.sectionDivider    = QColor(0x0A, 0x0A, 0x0A);   // divisória quase invisível

    return c;
}

static ThemeColors makeLightPalette() {
    ThemeColors c;
    c.window            = QColor(195, 195, 198);
    c.windowText        = QColor(30, 30, 30);
    c.base              = QColor(225, 225, 228);
    c.alternateBase     = QColor(215, 215, 218);
    c.text              = QColor(30, 30, 30);
    c.button            = QColor(185, 185, 190);
    c.buttonText        = QColor(30, 30, 30);
    c.brightText        = QColor(220, 50, 50);
    c.link              = QColor(0, 110, 235);
    c.highlight         = QColor(0, 110, 235);
    c.highlightedText   = Qt::white;
    c.toolTipBase       = QColor(215, 215, 218);
    c.toolTipText       = QColor(30, 30, 30);
    c.placeholderText   = QColor(125, 125, 130);
    c.disabledText      = QColor(140, 140, 145);
    c.disabledWindowText= QColor(140, 140, 145);

    c.monitorBg         = QColor(42, 42, 44);
    c.canvasBg          = QColor(0, 0, 0);
    c.canvasBorder      = QColor(65, 65, 68);
    c.monitorLabel      = QColor(150, 150, 155);

    c.timelineBg        = QColor(180, 180, 184);
    c.timelineGrid      = QColor(160, 160, 165);
    c.rulerBg           = QColor(172, 172, 176);
    c.rulerText         = QColor(75, 75, 80);
    c.rulerTick         = QColor(152, 152, 157);
    c.rulerTickMajor    = QColor(125, 125, 130);
    c.trackBg           = QColor(192, 192, 196);
    c.trackBgAlt        = QColor(186, 186, 190);
    c.trackBorder       = QColor(162, 162, 167);
    c.trackLabelBg      = QColor(172, 172, 176);
    c.trackLabelText    = QColor(60, 60, 65);
    c.clipBg            = QColor(190, 190, 195);   // fundo neutro dos clipes de vídeo
    c.clipBorder        = QColor(170, 170, 175);
    c.clipBorderSelect  = QColor(0, 100, 225);
    c.clipBorderSecondary = QColor(0, 100, 225, 120);
    c.clipText          = QColor(10, 10, 10);
    c.clipThumbBorder   = QColor(158, 158, 163);
    c.playhead          = QColor(230, 158, 24);
    c.playheadHandle    = QColor(235, 176, 54);
    c.selectionRect     = QColor(0, 100, 225, 40);
    c.selectionFill     = QColor(0, 100, 225, 18);

    c.transportBg       = QColor(180, 180, 184);
    c.transportBorder   = QColor(160, 160, 165);

    c.dockTitleBg       = QColor(180, 180, 184);
    c.dockTitleBgHover  = QColor(170, 170, 175);
    c.dockTitleText     = QColor(35, 35, 40);
    c.dockBorder        = QColor(160, 160, 165);
    c.dockCloseHover    = QColor(200, 70, 70);

    c.inputBg           = QColor(225, 225, 228);
    c.inputBorder       = QColor(152, 152, 157);
    c.inputFocus        = QColor(0, 100, 225);
    c.inputFocusNeutral = QColor(180, 182, 188);
    c.ctrlHover         = QColor(200, 200, 205);
    c.ctrlPress         = QColor(170, 172, 178);
    c.toolBtnBg         = QColor(0, 0, 0, 0);
    c.toolBtnHover      = QColor(65, 65, 68, 70);
    c.toolBtnChecked    = QColor(0, 100, 225, 55);
    c.spinText          = QColor(0, 82, 185);

    c.btnPrimary        = QColor(0, 100, 225);
    c.btnPrimaryText    = Qt::white;
    c.btnHover          = QColor(185, 185, 195);
    c.btnActive         = QColor(0, 82, 200);

    c.accent            = QColor(0, 100, 225);
    c.accentGold        = QColor(230, 142, 10);
    c.iconNormal        = QColor(60, 60, 65);
    c.iconMuted         = QColor(130, 130, 135);

    c.tabBg             = QColor(188, 188, 192);
    c.tabSelected       = QColor(225, 225, 228);
    c.tabSelectedText   = QColor(30, 30, 30);   // aba clara: texto escuro
    c.tabBorder         = QColor(0, 100, 225);

    c.scrollbarBg       = QColor(205, 205, 208);
    c.scrollbarHandle   = QColor(150, 150, 155);
    c.scrollbarHover    = QColor(125, 125, 130);

    c.welcomeBgTop      = QColor(195, 195, 200);
    c.welcomeBgBottom   = QColor(165, 165, 170);
    c.welcomeBtnGradStart = QColor(0, 100, 225);
    c.welcomeBtnGradEnd   = QColor(25, 130, 245);

    c.expressBg         = QColor(188, 188, 192);
    c.expressCardBg     = QColor(215, 215, 218);
    c.expressDescText   = QColor(92, 92, 97);
    c.effectsSearchBg   = QColor(225, 225, 228);
    c.effectsTreeBg     = QColor(210, 210, 214);
    c.effectsPreviewBg  = QColor(165, 165, 170);

    c.graphBg           = QColor(210, 210, 214);
    c.graphGrid         = QColor(178, 178, 183);
    c.graphLine         = QColor(0, 110, 225);
    c.graphKeyframe     = QColor(125, 125, 130);
    c.graphLabel        = QColor(75, 75, 80);
    c.graphRuler        = QColor(176, 176, 181);
    c.graphAxis         = QColor(120, 120, 126);
    c.graphRulerText    = QColor(90, 90, 96);
    c.graphHandle       = QColor(0, 110, 225);
    c.graphSel          = QColor(0x00, 0x8C, 0x3C);   // verde escuro p/ fundo claro
    c.graphActive       = c.accentGold;

    c.pantaloneBg         = QColor(165, 165, 170);
    c.pantaloneRegion     = QColor(0, 100, 225, 50);
    c.pantaloneHandle     = QColor(0, 82, 185);

    c.sectionDivider    = QColor(0, 100, 225);

    return c;
}

const ThemeColors& themeColors() {
    return s_current;
}

AppTheme currentTheme() {
    return s_currentTheme;
}

static ThemeColors makeRidgePalette() {
    // Ridge Racer Type 4 (Namco, PS1) — tema amarelo dominante, por diversão.
    // A ideia: a interface inteira é amarelo. Botões de ferramenta são
    // pretos (ícones brancos por cima). Botões de ação (OK, Exportar…) são
    // vermelhos com texto branco. Texto sobre amarelo é sempre preto.
    //
    // A seleção é PRETA, não amarela: amarelo sobre amarelo some. O monitor
    // continua preto — o vídeo precisa de fundo neutro.
    // Clipes na timeline são escuros (grafite) para contrastar com a faixa
    // amarela; a borda de seleção de clipe é vermelha.
    ThemeColors c;
    c.window            = QColor(0xFF, 0xC8, 0x00);
    c.windowText        = QColor(0x00, 0x00, 0x00);
    c.base              = QColor(0xF5, 0xC0, 0x00);
    c.alternateBase     = QColor(0xE6, 0xB0, 0x00);
    c.text              = QColor(0x00, 0x00, 0x00);
    c.button            = QColor(0xE8, 0x11, 0x23);   // todo botao = vermelho
    c.buttonText        = QColor(0xFF, 0xFF, 0xFF);   // com texto branco
    c.brightText        = QColor(0xE8, 0x11, 0x23);
    c.link              = QColor(0x00, 0x00, 0x00);
    c.highlight         = QColor(0x00, 0x00, 0x00);   // selecao = preto
    c.highlightedText   = QColor(0xFF, 0xC8, 0x00);   // texto amarelo sobre preto
    c.toolTipBase       = QColor(0x1A, 0x1A, 0x1A);
    c.toolTipText       = QColor(0xFF, 0xFF, 0xFF);
    c.placeholderText   = QColor(0x6B, 0x52, 0x00, 150);
    c.disabledText      = QColor(0x4A, 0x3A, 0x00, 150);
    c.disabledWindowText= QColor(0x4A, 0x3A, 0x00, 150);

    c.monitorBg         = QColor(0x00, 0x00, 0x00);
    c.canvasBg          = QColor(0x00, 0x00, 0x00);
    c.canvasBorder      = QColor(0x00, 0x00, 0x00);
    c.monitorLabel      = QColor(0xFF, 0xFF, 0xFF);

    c.timelineBg        = QColor(0xFF, 0xC8, 0x00);
    c.timelineGrid      = QColor(0xE6, 0xB0, 0x00);
    c.rulerBg           = QColor(0xF5, 0xC0, 0x00);
    c.rulerText         = QColor(0x4A, 0x3A, 0x00);   // tinta escura: legível no amarelo
    c.rulerTick         = QColor(0xCC, 0x9A, 0x00);
    c.rulerTickMajor    = QColor(0x4A, 0x3A, 0x00);   // ticks maiores em tinta, não branco
    c.trackBg           = QColor(0xF5, 0xC0, 0x00);
    c.trackBgAlt        = QColor(0xE6, 0xB0, 0x00);
    c.trackBorder       = QColor(0x80, 0x66, 0x00);   // marrom quente (branco some no amarelo)
    c.trackLabelBg      = QColor(0xE6, 0xB0, 0x00);
    c.trackLabelText    = QColor(0x00, 0x00, 0x00);
    c.clipBg            = QColor(0x1A, 0x1A, 0x1A);   // grafite: contrasta com faixa amarela
    c.clipBorder        = QColor(0x00, 0x00, 0x00);
    c.clipBorderSelect  = QColor(0xE8, 0x11, 0x23);   // vermelho para clipe selecionado
    c.clipBorderSecondary = QColor(0xE8, 0x11, 0x23, 120);
    c.clipText          = QColor(0xFF, 0xFF, 0xFF);   // branco nos clipes escuros
    c.clipThumbBorder   = QColor(0xFF, 0xFF, 0xFF);
    c.playhead          = QColor(0xE8, 0x11, 0x23);   // vermelho: visivel sobre amarelo
    c.playheadHandle    = QColor(0xE8, 0x11, 0x23);
    c.selectionRect     = QColor(0x00, 0x00, 0x00, 60);
    c.selectionFill     = QColor(0x00, 0x00, 0x00, 28);

    c.transportBg       = QColor(0xF5, 0xC0, 0x00);
    c.transportBorder   = QColor(0x80, 0x66, 0x00);

    c.dockTitleBg       = QColor(0xFF, 0xC8, 0x00);
    c.dockTitleBgHover  = QColor(0xE6, 0xB0, 0x00);
    c.dockTitleText     = QColor(0x00, 0x00, 0x00);
    c.dockBorder        = QColor(0x80, 0x66, 0x00);
    c.dockCloseHover    = QColor(0xE8, 0x11, 0x23);

    c.inputBg           = QColor(0xFF, 0xF3, 0xC0);
    c.inputBorder       = QColor(0x80, 0x66, 0x00);   // marrom (branco some no amarelo claro)
    c.inputFocus        = QColor(0x00, 0x00, 0x00);
    c.inputFocusNeutral = QColor(0x80, 0x66, 0x00);
    c.ctrlHover         = QColor(0xFF, 0xFF, 0xFF, 80);   // flash branco no hover
    c.ctrlPress         = QColor(0xFF, 0xFF, 0xFF, 140);
    c.toolBtnBg         = QColor(0x00, 0x00, 0x00);   // ferramentas = preto
    c.toolBtnHover      = QColor(0x33, 0x33, 0x33);
    c.toolBtnChecked    = QColor(0xE8, 0x11, 0x23);   // ativa = vermelho
    c.spinText          = QColor(0x00, 0x00, 0x00);

    c.btnPrimary        = QColor(0xE8, 0x11, 0x23);
    c.btnPrimaryText    = QColor(0xFF, 0xFF, 0xFF);
    c.btnHover          = QColor(0xC4, 0x0F, 0x1F);
    c.btnActive         = QColor(0xA0, 0x0C, 0x19);

    c.accent            = QColor(0x00, 0x00, 0x00);
    c.accentGold        = QColor(0xE8, 0x11, 0x23);
    c.iconNormal        = QColor(0x00, 0x00, 0x00);
    c.iconMuted         = QColor(0x5A, 0x44, 0x00);   // tinta média, não #806600 fraco

    c.tabBg             = QColor(0xF5, 0xC0, 0x00);
    c.tabSelected       = QColor(0xE6, 0xB0, 0x00);
    c.tabSelectedText   = Qt::black;           // aba amarela: texto preto
    c.tabBorder         = QColor(0x80, 0x66, 0x00);

    c.scrollbarBg       = QColor(0xE6, 0xB0, 0x00);
    c.scrollbarHandle   = QColor(0x80, 0x66, 0x00);   // marrom (branco some na trilha amarela)
    c.scrollbarHover    = QColor(0x4A, 0x3A, 0x00);

    c.welcomeBgTop      = QColor(0xFF, 0xD4, 0x33);
    c.welcomeBgBottom   = QColor(0xE6, 0xB0, 0x00);
    c.welcomeBtnGradStart = QColor(0xE8, 0x11, 0x23);
    c.welcomeBtnGradEnd   = QColor(0xFF, 0xFF, 0xFF);   // gradiente vermelho -> branco

    c.expressBg         = QColor(0xFF, 0xC8, 0x00);
    c.expressCardBg     = QColor(0xFF, 0xFF, 0xFF);   // cards brancos no painel express
    c.expressDescText   = QColor(0x33, 0x33, 0x33);   // texto escuro sobre card branco
    c.effectsSearchBg   = QColor(0xFF, 0xF3, 0xC0);
    c.effectsTreeBg     = QColor(0xF5, 0xC0, 0x00);
    c.effectsPreviewBg  = QColor(0xFF, 0xFF, 0xFF);

    c.graphBg           = QColor(0xF5, 0xC0, 0x00);
    c.graphGrid         = QColor(0xE6, 0xB0, 0x00);
    c.graphLine         = QColor(0x00, 0x00, 0x00);   // curvas pretas sobre amarelo
    c.graphKeyframe     = QColor(0x1A, 0x14, 0x00);   // diamantes em tinta escura (branco some)
    c.graphLabel        = QColor(0x4A, 0x3A, 0x00);
    c.graphRuler        = QColor(0xF5, 0xC0, 0x00);
    c.graphAxis         = QColor(0x4A, 0x3A, 0x00);
    c.graphRulerText    = QColor(0x4A, 0x3A, 0x00);
    c.graphHandle       = QColor(0x4A, 0x3A, 0x00);   // alças/handles em tinta, não branco
    c.graphSel          = QColor(0xFF, 0xFF, 0xFF);   // branco salta no amarelo
    c.graphActive       = c.accentGold;

    c.pantaloneBg         = QColor(0xF5, 0xC0, 0x00);
    c.pantaloneRegion     = QColor(0x00, 0x00, 0x00, 60);
    c.pantaloneHandle     = QColor(0x00, 0x00, 0x00);

    c.sectionDivider    = QColor(0x80, 0x66, 0x00);   // marrom (branco some no amarelo)

    return c;
}

static ThemeColors makeJapan95Palette() {
    // Japan 95 — tema CLARO com vermelho hinomaru. Referência: gráfica
    // japonesa de meados dos anos 90 (embalagens Sony/Nintendo, rótulos de
    // VHS, o disco vermelho da bandeira). Papel off-white quente, tinta
    // preta e um único vermelho forte para tudo que é ativo: seleção,
    // playhead, foco, botão primário, tab ativa.
    //
    // O monitor continua escuro (o vídeo precisa de fundo neutro). Clipes
    // são brancos sobre as faixas cor de papel, com borda de seleção
    // vermelha — mais limpo que o azul do tema Claro.
    ThemeColors c;
    c.window            = QColor(0xF2, 0xEF, 0xE7);   // papel off-white
    c.windowText        = QColor(0x1F, 0x1D, 0x1A);   // tinta preta
    c.base              = QColor(0xFB, 0xFA, 0xF5);   // branco-papel dos inputs
    c.alternateBase     = QColor(0xEC, 0xE7, 0xDB);
    c.text              = QColor(0x1F, 0x1D, 0x1A);
    c.button            = QColor(0xFF, 0xFF, 0xFF);
    c.buttonText        = QColor(0x1F, 0x1D, 0x1A);
    c.brightText        = QColor(0xC8, 0x10, 0x2E);   // vermelho hinomaru
    c.link              = QColor(0xC8, 0x10, 0x2E);
    c.highlight         = QColor(0xC8, 0x10, 0x2E);   // seleção = vermelho
    c.highlightedText   = Qt::white;
    c.toolTipBase       = QColor(0x26, 0x23, 0x1F);   // tooltip = bloco de tinta
    c.toolTipText       = Qt::white;
    c.placeholderText   = QColor(0x8C, 0x85, 0x77);
    c.disabledText      = QColor(0xAB, 0xA4, 0x95);
    c.disabledWindowText= QColor(0xAB, 0xA4, 0x95);

    c.monitorBg         = QColor(0x24, 0x22, 0x20);   // preto quente (vídeo)
    c.canvasBg          = QColor(0x00, 0x00, 0x00);
    c.canvasBorder      = QColor(0x3B, 0x38, 0x33);
    c.monitorLabel      = QColor(0xCF, 0xC8, 0xBB);

    c.timelineBg        = QColor(0xEC, 0xE7, 0xDB);
    c.timelineGrid      = QColor(0xDB, 0xD4, 0xC4);
    c.rulerBg           = QColor(0xF2, 0xEF, 0xE7);
    c.rulerText         = QColor(0x3B, 0x37, 0x2F);
    c.rulerTick         = QColor(0xC9, 0xC2, 0xB2);
    c.rulerTickMajor    = QColor(0x3B, 0x37, 0x2F);
    c.trackBg           = QColor(0xFB, 0xFA, 0xF5);
    c.trackBgAlt        = QColor(0xF0, 0xEB, 0xE0);
    c.trackBorder       = QColor(0xC2, 0xBB, 0xAC);
    c.trackLabelBg      = QColor(0xE8, 0xE3, 0xD7);
    c.trackLabelText    = QColor(0x1F, 0x1D, 0x1A);
    c.clipBg            = QColor(0xF5, 0xE9, 0xCF);   // papel-manilha: aparece
                                                      // sobre a faixa branca
    c.clipBorder        = QColor(0xBC, 0xB3, 0x9D);
    c.clipBorderSelect  = QColor(0xC8, 0x10, 0x2E);   // seleção vermelha
    c.clipBorderSecondary = QColor(0xC8, 0x10, 0x2E, 120);
    c.clipText          = QColor(0x1F, 0x1D, 0x1A);
    c.clipThumbBorder   = QColor(0xC7, 0xC0, 0xB2);
    c.playhead          = QColor(0xC8, 0x10, 0x2E);   // agulha vermelha
    c.playheadHandle    = QColor(0xC8, 0x10, 0x2E);
    c.selectionRect     = QColor(0xC8, 0x10, 0x2E, 40);
    c.selectionFill     = QColor(0xC8, 0x10, 0x2E, 18);

    c.transportBg       = QColor(0xF2, 0xEF, 0xE7);
    c.transportBorder   = QColor(0xC2, 0xBB, 0xAC);

    c.dockTitleBg       = QColor(0xE5, 0xDE, 0xCC);   // mais escuro que a
                                                      // janela: título aparece
    c.dockTitleBgHover  = QColor(0xDC, 0xD4, 0xBE);
    c.dockTitleText     = QColor(0x1F, 0x1D, 0x1A);
    c.dockBorder        = QColor(0xC2, 0xBB, 0xAC);
    c.dockCloseHover    = QColor(0xC8, 0x10, 0x2E);

    c.inputBg           = QColor(0xFF, 0xFF, 0xFF);
    c.inputBorder       = QColor(0xC2, 0xBB, 0xAC);
    c.inputFocus        = QColor(0xC8, 0x10, 0x2E);   // foco vermelho
    c.inputFocusNeutral = QColor(0xD6, 0xD0, 0xC2);
    c.ctrlHover         = QColor(0xEA, 0xE2, 0xCB);
    c.ctrlPress         = QColor(0xDE, 0xD5, 0xB9);
    c.toolBtnBg         = QColor(0, 0, 0, 0);         // transparente (como
                                                      // Dark/Light; hoverchecked faz o trabalho)
    c.toolBtnHover      = QColor(0x1F, 0x1D, 0x1A, 60);
    c.toolBtnChecked    = QColor(0xC8, 0x10, 0x2E, 55); // ferramenta ativa
    c.spinText          = QColor(0xA0, 0x0C, 0x24);

    c.btnPrimary        = QColor(0xC8, 0x10, 0x2E);
    c.btnPrimaryText    = Qt::white;
    // Hover/pressed dos botões brancos: creme claro (texto tinta continua
    // legível). O hover dos botões PRIMÁRIOS vem de inputFocus (vermelho).
    c.btnHover          = QColor(0xED, 0xE5, 0xD0);
    c.btnActive         = QColor(0xDF, 0xD5, 0xBC);

    c.accent            = QColor(0xC8, 0x10, 0x2E);
    c.accentGold        = QColor(0xD4, 0xA0, 0x17);
    c.iconNormal        = QColor(0x3B, 0x37, 0x2F);
    c.iconMuted         = QColor(0x8C, 0x85, 0x77);

    c.tabBg             = QColor(0xEC, 0xE7, 0xDB);
    c.tabSelected       = QColor(0xFB, 0xFA, 0xF5);
    c.tabSelectedText   = c.windowText;        // papel: texto tinta
    c.tabBorder         = QColor(0xC8, 0x10, 0x2E);   // sublinhado vermelho

    // Tipografia: pilha de gothics japoneses (padrão em UIs japonesas).
    c.uiFont            = japaneseUiFontStack();

    c.scrollbarBg       = QColor(0xEC, 0xE7, 0xDB);
    c.scrollbarHandle   = QColor(0xB5, 0xAE, 0x9E);
    c.scrollbarHover    = QColor(0x8C, 0x85, 0x77);

    c.welcomeBgTop      = QColor(0xF7, 0xF4, 0xEC);
    c.welcomeBgBottom   = QColor(0xE6, 0xE0, 0xD2);
    c.welcomeBtnGradStart = QColor(0xC8, 0x10, 0x2E);
    c.welcomeBtnGradEnd   = QColor(0x7F, 0x09, 0x1C); // gradiente vermelho

    c.expressBg         = QColor(0xEC, 0xE7, 0xDB);
    c.expressCardBg     = QColor(0xFF, 0xFF, 0xFF);
    c.expressDescText   = QColor(0x6B, 0x64, 0x59);
    c.effectsSearchBg   = QColor(0xFB, 0xFA, 0xF5);
    c.effectsTreeBg     = QColor(0xF0, 0xEB, 0xE0);
    c.effectsPreviewBg  = QColor(0xFF, 0xFF, 0xFF);

    c.graphBg           = QColor(0xF0, 0xEB, 0xE0);
    c.graphGrid         = QColor(0xDB, 0xD4, 0xC4);
    c.graphLine         = QColor(0xC8, 0x10, 0x2E);   // curvas vermelhas
    c.graphKeyframe     = QColor(0x5A, 0x54, 0x4A);
    c.graphLabel        = QColor(0x3B, 0x37, 0x2F);
    c.graphRuler        = QColor(0xF2, 0xEF, 0xE7);
    c.graphAxis         = QColor(0x8C, 0x85, 0x77);
    c.graphRulerText    = QColor(0x3B, 0x37, 0x2F);
    c.graphHandle       = QColor(0xC8, 0x10, 0x2E);   // alças vermelhas
    c.graphSel          = QColor(0x1A, 0x50, 0x8C);   // azul profundo na creme
    c.graphActive       = c.accentGold;

    c.pantaloneBg         = QColor(0xF0, 0xEB, 0xE0);
    c.pantaloneRegion     = QColor(0xC8, 0x10, 0x2E, 50);
    c.pantaloneHandle     = QColor(0xC8, 0x10, 0x2E);

    c.sectionDivider    = QColor(0xC8, 0x10, 0x2E);

    return c;
}

static const ThemeColors& builtinPalette(AppTheme theme) {
    static const ThemeColors dark   = makeDarkPalette();
    static const ThemeColors light  = makeLightPalette();
    static const ThemeColors ridge  = makeRidgePalette();
    static const ThemeColors japan  = makeJapan95Palette();
    switch (theme) {
    case AppTheme::Light:      return light;
    case AppTheme::RidgeRacer: return ridge;
    case AppTheme::Japan95:    return japan;
    case AppTheme::Dark:       break;
    }
    return dark;
}

static const ThemeColors& paletteFor(AppTheme theme) {
    // Tema por paleta: se houver um .pierrot-theme ativo, parte do tema
    // embutido e sobrescreve os campos presentes no arquivo. Isso alimenta
    // TODA a UI (stylesheets gerados, QPalette e os widgets desenhados por
    // código), tornando o tema completo.
    const QString ext = savedExternalPalette();
    if (ext.isEmpty())
        return builtinPalette(theme);
    // Cache por (tema, arquivo): evita reler o arquivo a cada stylesheet.
    static AppTheme cachedTheme = AppTheme::Dark;
    static QString  cachedExt;
    static ThemeColors cached;
    if (cachedTheme != theme || cachedExt != ext) {
        cached = builtinPalette(theme);
        QFile f(externalThemesDir() + QLatin1Char('/') + ext);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text))
            applyThemeColorText(cached, QString::fromUtf8(f.readAll()));
        cachedTheme = theme;
        cachedExt = ext;
    }
    return cached;
}

void applyAppPalette(QApplication* app, AppTheme theme) {
    s_current = paletteFor(theme);
    s_currentTheme = theme;
    const auto& c = s_current;

    QPalette pal;
    pal.setColor(QPalette::Window, c.window);
    pal.setColor(QPalette::WindowText, c.windowText);
    pal.setColor(QPalette::Base, c.base);
    pal.setColor(QPalette::AlternateBase, c.alternateBase);
    pal.setColor(QPalette::Text, c.text);
    pal.setColor(QPalette::Button, c.button);
    pal.setColor(QPalette::ButtonText, c.buttonText);
    pal.setColor(QPalette::BrightText, c.brightText);
    pal.setColor(QPalette::Link, c.link);
    pal.setColor(QPalette::Highlight, c.highlight);
    pal.setColor(QPalette::HighlightedText, c.highlightedText);
    pal.setColor(QPalette::ToolTipBase, c.toolTipBase);
    pal.setColor(QPalette::ToolTipText, c.toolTipText);
    pal.setColor(QPalette::PlaceholderText, c.placeholderText);
    pal.setColor(QPalette::Disabled, QPalette::Text, c.disabledText);
    pal.setColor(QPalette::Disabled, QPalette::WindowText, c.disabledWindowText);
    // Roles que o Qt usa para chrome default (setas de scrollbar, bordas de
    // groupbox, separadores de menu). Sem preencher, ficam no cinza do Qt e
    // destoam do tema — no Ridge, cinza sobre amarelo é a "parte sem cor".
    pal.setColor(QPalette::Light,       c.window.lighter(120));
    pal.setColor(QPalette::Midlight,    c.window.lighter(110));
    pal.setColor(QPalette::Dark,        c.window.darker(120));
    pal.setColor(QPalette::Mid,         c.window.darker(110));
    pal.setColor(QPalette::Shadow,      c.window.darker(150));
    pal.setColor(QPalette::LinkVisited, c.link);
    app->setPalette(pal);
}

AppTheme savedTheme() {
    QSettings s;
    const int v = s.value("theme", int(AppTheme::Dark)).toInt();
    // leitura defensiva: config antiga/corrompida nunca deve sair do enum
    return (v >= int(AppTheme::Dark) && v <= int(AppTheme::Japan95))
        ? static_cast<AppTheme>(v) : AppTheme::Dark;
}

void saveTheme(AppTheme theme) {
    QSettings s;
    s.setValue("theme", int(theme));
}

QString externalThemesDir() {
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
           + QStringLiteral("/themes");
}

// ── Tema por paleta (.pierrot-theme) ────────────────────────────
// Mapa chave ↔ campo de ThemeColors. A ORDEM aqui é a ordem de saída do
// arquivo exportado; a chave é o nome estável que o usuário edita.
namespace {
struct PaletteField {
    const char* key;
    QColor ThemeColors::* member;
};
const PaletteField kPaletteFields[] = {
    { "window",              &ThemeColors::window },
    { "windowText",          &ThemeColors::windowText },
    { "base",                &ThemeColors::base },
    { "alternateBase",       &ThemeColors::alternateBase },
    { "text",                &ThemeColors::text },
    { "button",              &ThemeColors::button },
    { "buttonText",          &ThemeColors::buttonText },
    { "brightText",          &ThemeColors::brightText },
    { "link",                &ThemeColors::link },
    { "highlight",           &ThemeColors::highlight },
    { "highlightedText",     &ThemeColors::highlightedText },
    { "toolTipBase",         &ThemeColors::toolTipBase },
    { "toolTipText",         &ThemeColors::toolTipText },
    { "placeholderText",     &ThemeColors::placeholderText },
    { "disabledText",        &ThemeColors::disabledText },
    { "disabledWindowText",  &ThemeColors::disabledWindowText },
    { "monitorBg",           &ThemeColors::monitorBg },
    { "canvasBg",            &ThemeColors::canvasBg },
    { "canvasBorder",        &ThemeColors::canvasBorder },
    { "monitorLabel",        &ThemeColors::monitorLabel },
    { "timelineBg",          &ThemeColors::timelineBg },
    { "timelineGrid",        &ThemeColors::timelineGrid },
    { "rulerBg",             &ThemeColors::rulerBg },
    { "rulerText",           &ThemeColors::rulerText },
    { "rulerTick",           &ThemeColors::rulerTick },
    { "rulerTickMajor",      &ThemeColors::rulerTickMajor },
    { "trackBg",             &ThemeColors::trackBg },
    { "trackBgAlt",          &ThemeColors::trackBgAlt },
    { "trackBorder",         &ThemeColors::trackBorder },
    { "trackLabelBg",        &ThemeColors::trackLabelBg },
    { "trackLabelText",      &ThemeColors::trackLabelText },
    { "clipBg",              &ThemeColors::clipBg },
    { "clipBorder",          &ThemeColors::clipBorder },
    { "clipBorderSelect",    &ThemeColors::clipBorderSelect },
    { "clipBorderSecondary", &ThemeColors::clipBorderSecondary },
    { "clipText",            &ThemeColors::clipText },
    { "clipThumbBorder",     &ThemeColors::clipThumbBorder },
    { "playhead",            &ThemeColors::playhead },
    { "playheadHandle",      &ThemeColors::playheadHandle },
    { "selectionRect",       &ThemeColors::selectionRect },
    { "selectionFill",       &ThemeColors::selectionFill },
    { "transportBg",         &ThemeColors::transportBg },
    { "transportBorder",     &ThemeColors::transportBorder },
    { "dockTitleBg",         &ThemeColors::dockTitleBg },
    { "dockTitleBgHover",    &ThemeColors::dockTitleBgHover },
    { "dockTitleText",       &ThemeColors::dockTitleText },
    { "dockBorder",          &ThemeColors::dockBorder },
    { "dockCloseHover",      &ThemeColors::dockCloseHover },
    { "inputBg",             &ThemeColors::inputBg },
    { "inputBorder",         &ThemeColors::inputBorder },
    { "inputFocus",          &ThemeColors::inputFocus },
    { "inputFocusNeutral",   &ThemeColors::inputFocusNeutral },
    { "ctrlHover",           &ThemeColors::ctrlHover },
    { "ctrlPress",           &ThemeColors::ctrlPress },
    { "toolBtnBg",           &ThemeColors::toolBtnBg },
    { "toolBtnHover",        &ThemeColors::toolBtnHover },
    { "toolBtnChecked",      &ThemeColors::toolBtnChecked },
    { "spinText",            &ThemeColors::spinText },
    { "btnPrimary",          &ThemeColors::btnPrimary },
    { "btnPrimaryText",      &ThemeColors::btnPrimaryText },
    { "btnHover",            &ThemeColors::btnHover },
    { "btnActive",           &ThemeColors::btnActive },
    { "accent",              &ThemeColors::accent },
    { "accentGold",          &ThemeColors::accentGold },
    { "iconNormal",          &ThemeColors::iconNormal },
    { "iconMuted",           &ThemeColors::iconMuted },
    { "tabBg",               &ThemeColors::tabBg },
    { "tabSelected",         &ThemeColors::tabSelected },
    { "tabSelectedText",     &ThemeColors::tabSelectedText },
    { "tabBorder",           &ThemeColors::tabBorder },
    { "scrollbarBg",         &ThemeColors::scrollbarBg },
    { "scrollbarHandle",     &ThemeColors::scrollbarHandle },
    { "scrollbarHover",      &ThemeColors::scrollbarHover },
    { "welcomeBgTop",        &ThemeColors::welcomeBgTop },
    { "welcomeBgBottom",     &ThemeColors::welcomeBgBottom },
    { "welcomeBtnGradStart", &ThemeColors::welcomeBtnGradStart },
    { "welcomeBtnGradEnd",   &ThemeColors::welcomeBtnGradEnd },
    { "expressBg",           &ThemeColors::expressBg },
    { "expressCardBg",       &ThemeColors::expressCardBg },
    { "expressDescText",     &ThemeColors::expressDescText },
    { "effectsSearchBg",     &ThemeColors::effectsSearchBg },
    { "effectsTreeBg",       &ThemeColors::effectsTreeBg },
    { "effectsPreviewBg",    &ThemeColors::effectsPreviewBg },
    { "graphBg",             &ThemeColors::graphBg },
    { "graphGrid",           &ThemeColors::graphGrid },
    { "graphLine",           &ThemeColors::graphLine },
    { "graphKeyframe",       &ThemeColors::graphKeyframe },
    { "graphLabel",          &ThemeColors::graphLabel },
    { "graphSel",            &ThemeColors::graphSel },
    { "graphActive",         &ThemeColors::graphActive },
    { "graphRuler",          &ThemeColors::graphRuler },
    { "graphAxis",           &ThemeColors::graphAxis },
    { "graphRulerText",      &ThemeColors::graphRulerText },
    { "graphHandle",         &ThemeColors::graphHandle },
    { "pantaloneBg",         &ThemeColors::pantaloneBg },
    { "pantaloneRegion",     &ThemeColors::pantaloneRegion },
    { "pantaloneHandle",     &ThemeColors::pantaloneHandle },
    { "sectionDivider",      &ThemeColors::sectionDivider },
};
} // namespace

QStringList listExternalPalettes() {
    QDir dir(externalThemesDir());
    return dir.entryList(QStringList{QStringLiteral("*.pierrot-theme")},
                         QDir::Files, QDir::Name);
}

QString savedExternalPalette() {
    QSettings s;
    const QString name = s.value("externalPalette").toString();
    if (name.isEmpty())
        return {};
    const QString path = externalThemesDir() + QLatin1Char('/') + name;
    return QFileInfo::exists(path) ? name : QString();
}

void saveExternalPalette(const QString& name) {
    QSettings s;
    if (name.isEmpty())
        s.remove("externalPalette");
    else
        s.setValue("externalPalette", name);
}

QString serializeThemeColors(const ThemeColors& c, const QString& title) {
    QString out;
    out += QStringLiteral("# Pierrot — tema por paleta (.pierrot-theme)\n");
    out += QStringLiteral("# Edite os valores #RRGGBB e reimporte em\n");
    out += QStringLiteral("# Ajustes ▸ Interface ▸ Tema por paleta. Chaves ausentes\n");
    out += QStringLiteral("# herdam do tema embutido. Requer reinício do aplicativo.\n");
    if (!title.isEmpty())
        out += QStringLiteral("# ") + title + QLatin1Char('\n');
    out += QLatin1Char('\n');
    for (const auto& f : kPaletteFields) {
        const QColor col = c.*f.member;
        const QString val = (col.alpha() == 255)
                                ? col.name(QColor::HexRgb)
                                : col.name(QColor::HexArgb);
        out += QString::fromLatin1(f.key) + QStringLiteral(" = ") + val
               + QLatin1Char('\n');
    }
    if (!c.uiFont.isEmpty())
        out += QStringLiteral("uiFont = ") + c.uiFont + QLatin1Char('\n');
    return out;
}

bool applyThemeColorText(ThemeColors& c, const QString& text) {
    int bad = 0;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString& raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))
            || line.startsWith(QLatin1Char(';')))
            continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq < 0) { ++bad; continue; }
        const QString key = line.left(eq).trimmed();
        const QString val = line.mid(eq + 1).trimmed();
        if (key == QLatin1String("uiFont")) { c.uiFont = val; continue; }
        bool found = false;
        for (const auto& f : kPaletteFields) {
            if (key == QLatin1String(f.key)) {
                const QColor col(val);
                if (col.isValid())
                    c.*f.member = col;
                else
                    ++bad;
                found = true;
                break;
            }
        }
        if (!found)
            ++bad;
    }
    return bad == 0;
}

QString exportCurrentPalette() {
    return serializeThemeColors(themeColors());
}

QString savedLanguage() {
    // Casar com os índices do combo de idioma em SettingsDialog.
    QSettings s;
    switch (s.value("language", 0).toInt()) {
    case 2:  return QStringLiteral("ja");
    case 1:  return QStringLiteral("en");
    default: return QStringLiteral("pt");
    }
}

QString japaneseUiFontStack() {
    // Pilha de gothics japoneses (padrão em UIs japonesas). Qt usa a
    // primeira família instalada; sem nenhuma, cai no sans padrão.
    return QStringLiteral(
        "Noto Sans CJK JP, IPAGothic, IPAPAGothic, TakaoGothic, "
        "Hiragino Kaku Gothic ProN, Yu Gothic UI, Meiryo, sans-serif");
}

QString globalStyleSheet(AppTheme theme) {
    const auto& c = paletteFor(theme);
    const QString wDock = theme == AppTheme::Japan95
                              ? QStringLiteral("font-weight: 600;")
                              : QString();
    return QStringLiteral(R"(
        QDockWidget {
            color: %1;
        }
        QDockWidget::title {
            background-color: %2;
            border-bottom: 1px solid %3;
            padding: 1px 4px 1px 6px;
            spacing: 4px;
            %7
        }
        QDockWidget::title:hover {
            background-color: %5;
        }
        QDockWidget::float-button,
        QDockWidget::close-button {
            background: transparent;
            border: none;
            padding: 1px;
            icon-size: 12px;
            subcontrol-position: top right;
        }
        QDockWidget::float-button:hover,
        QDockWidget::close-button:hover {
            background-color: %6;
            border-radius: 3px;
        }
    )").arg(c.dockTitleText.name(),
            c.dockTitleBg.name(),
            c.dockBorder.name(),
            c.dockTitleBg.name(),
            c.dockTitleBgHover.name(),
            theme == AppTheme::Light ? QStringLiteral("#e0b0b0") : c.dockCloseHover.name(),
            wDock);
}

QString flatControlStyleSheet(AppTheme theme) {
    const auto& c = paletteFor(theme);
    const QString win      = c.window.name();
    const QString base     = c.base.name();
    const QString alt      = c.alternateBase.name();
    const QString txt      = c.windowText.name();
    const QString text     = c.text.name();
    const QString btn      = c.button.name();
    const QString btntxt   = c.buttonText.name();
    const QString hover    = c.ctrlHover.name();
    const QString press    = c.ctrlPress.name();
    const QString brd      = c.trackBorder.name();
    const QString input    = c.inputBg.name();
    const QString inputbrd = c.inputBorder.name();
    const QString focus    = c.inputFocus.name();
    const QString accent   = c.accent.name();
    const QString primary  = c.btnPrimary.name();
    const QString primaryTxt = c.btnPrimaryText.name();
    // Tom mais claro do primário: gradiente vertical do chunk da barra
    // (o %32 do QProgressBar) — profundidade sem sair da identidade.
    const QString primaryLight = c.btnPrimary.lighter(125).name();
    const QString hl       = c.highlight.name();
    const QString hltxt    = c.highlightedText.name();
    const QString disabled = c.disabledText.name();
    const QString tooltip  = c.toolTipBase.name();
    const QString tiptext  = c.toolTipText.name();
    const QString titleTxt = c.trackLabelText.name();
    const QString scBg     = c.scrollbarBg.name();
    const QString scH      = c.scrollbarHandle.name();
    const QString scHo     = c.scrollbarHover.name();
    const QString tabSel   = c.tabSelected.name();
    const QString btnPrimaryTxt = c.btnPrimaryText.name();
    // Foco neutro (Premiere): sem borda ciano em hover/focus de inputs.
    const QString fneut = c.inputFocusNeutral.name();
    // Divisória entre painéis: quase invisível, como no Premiere.
    const QString div   = c.dockBorder.name();
    // Japan95: menu e abas em negrito (tipografia de UI japonesa).
    const QString wChrome = theme == AppTheme::Japan95
                                ? QStringLiteral("font-weight: 600;")
                                : QString();
    const QString tabTxt = c.tabSelectedText.name();

    return QStringLiteral(R"(
        QMenuBar {
            background: %1; color: %2;
            border-bottom: 1px solid %4;
            padding: 1px;
            %30
        }
        QMenuBar::item { background: transparent; padding: 3px 8px; border-radius: 2px; }
        QMenuBar::item:selected { background: %5; border-radius: 2px; }

        QMenu {
            background: %3; color: %2;
            border: 1px solid %6; padding: 3px;
        }
        QMenu::item {
            background: transparent; padding: 4px 16px 4px 10px;
            border-radius: 2px;
        }
        QMenu::item:selected { background: %11; color: %12; }
        QMenu::item:disabled { color: %13; }
        QMenu::separator { height: 1px; background: %6; margin: 4px 6px; }
        QMenu::icon { padding-left: 6px; }

        QToolBar { background: %1; border: none; spacing: 2px; padding: 2px; }

        QStatusBar {
            background: %1; color: %2;
            border-top: 1px solid %6;
        }

        QToolTip {
            background: %17; color: %18;
            border: 1px solid %6; padding: 3px 6px;
        }

        QPushButton {
            background: %7; color: %8;
            border: 1px solid %10; border-radius: 2px;
            padding: 2px 8px;
        }
        QPushButton:hover { background: %5; }
        QPushButton:pressed { background: %14; }
        QPushButton:checked { background: %14; border-color: %27; }
        QPushButton:disabled { color: %13; background: %3; }
        QPushButton[primary="true"],
        QPushButton#primary {
            background: %15; color: %19;
            border: 1px solid %15;
            font-weight: 600;
        }
        QPushButton[primary="true"]:hover,
        QPushButton#primary:hover { background: %20; border-color: %20; }

        QToolButton {
            background: transparent; color: %2;
            border: 1px solid transparent; border-radius: 2px;
            padding: 2px;
        }
        QToolButton:hover { background: %5; border-color: %6; }
        QToolButton:pressed,
        QToolButton:checked {
            background: %9; border-color: %27;
        }
        QToolButton:disabled { color: %13; }

        QComboBox {
            background: %16; color: %2;
            border: 1px solid %10; border-radius: 2px;
            padding: 2px 6px;
        }
        QComboBox:hover, QComboBox:focus { border-color: %27; }
        QComboBox:disabled { color: %13; background: %3; }
        QComboBox::drop-down {
            subcontrol-origin: padding; subcontrol-position: center right;
            width: 20px; border: none; border-left: 1px solid %10;
        }
        QComboBox::down-arrow {
            image: url(:/icons/arrow-down.png); width: 12px; height: 12px;
        }
        QComboBox QAbstractItemView {
            background: %3; color: %2;
            border: 1px solid %6;
            selection-background-color: %11; selection-color: %12;
            outline: 0;
        }

        QLineEdit, QSpinBox, QDoubleSpinBox, QDateTimeEdit, QDateEdit, QTimeEdit {
            background: %16; color: %2;
            border: 1px solid %10; border-radius: 2px;
            padding: 2px 5px;
            selection-background-color: %11; selection-color: %12;
        }
        QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus,
        QDateTimeEdit:focus, QDateEdit:focus, QTimeEdit:focus {
            border-color: %27;
        }
        QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled {
            color: %13; background: %3;
        }
        QSpinBox::up-button, QDoubleSpinBox::up-button,
        QSpinBox::down-button, QDoubleSpinBox::down-button {
            width: 16px; border: none; background: transparent;
        }
        QSpinBox::up-arrow, QDoubleSpinBox::up-arrow {
            image: url(:/icons/arrow-up.png); width: 11px; height: 11px;
        }
        QSpinBox::down-arrow, QDoubleSpinBox::down-arrow {
            image: url(:/icons/arrow-down.png); width: 11px; height: 11px;
        }

        QCheckBox, QRadioButton {
            background: transparent; color: %2; spacing: 6px;
        }
        QCheckBox::indicator, QRadioButton::indicator {
            width: 14px; height: 14px;
            background: %16; border: 1px solid %10; border-radius: 2px;
        }
        QRadioButton::indicator { border-radius: 7px; }
        QCheckBox::indicator:hover, QRadioButton::indicator:hover { border-color: %27; }
        QCheckBox::indicator:checked {
            background: %21; border-color: %21;
            image: url(:/icons/check.png);
        }
        QRadioButton::indicator:checked {
            background: %21; border-color: %21;
            image: url(:/icons/radio.png);
        }
        QCheckBox::indicator:disabled, QRadioButton::indicator:disabled {
            background: %3; border-color: %6;
        }

        QGroupBox { border: 1px solid %6; border-radius: 3px; margin-top: 6px; }
        QGroupBox::title {
            subcontrol-origin: margin; left: 8px; padding: 0 4px;
            color: %22; background: transparent;
        }

        QTabWidget::pane { border: 1px solid %6; top: -1px; }
        QTabBar::tab {
            background: transparent; color: %2;
            border: 1px solid transparent;
            padding: 4px 9px;
            %30
        }
        QTabBar::tab:selected {
            background: %29; color: %31;
        }
        QTabBar::tab:hover:!selected { background: %5; }

        QHeaderView::section {
            background: %1; color: %22;
            border: none; border-right: 1px solid %6; border-bottom: 1px solid %6;
            padding: 3px 6px;
        }

        QTreeView, QListView, QTableView, QTableWidget, QListWidget {
            background: %3; color: %2;
            alternate-background-color: %23;
            border: 1px solid %6; outline: 0;
        }
        QTreeView::item:hover, QListView::item:hover,
        QTableView::item:hover, QListWidget::item:hover { background: %5; }
        QTreeView::item:selected, QListView::item:selected,
        QTableView::item:selected, QListWidget::item:selected {
            background: %11; color: %12;
        }

        /* ── Padrão de slider (Vol/Pan/Level + Technicolor + Pantalone) ──
           Trilho escuro, preenchimento em accent, cursor claro com borda —
           a mesma cara do slider do cabeçalho (2026-12-10). */
        QSlider::groove:horizontal {
            height: 4px; background: %24; border-radius: 2px;
        }
        QSlider::sub-page:horizontal {
            background: %21; border-radius: 2px;
        }
        QSlider::add-page:horizontal {
            background: transparent;
        }
        QSlider::handle:horizontal {
            background: %2; border: 1px solid %10;
            width: 11px; height: 14px; margin: -5px 0; border-radius: 3px;
        }
        QSlider::handle:horizontal:hover { border-color: %21; }
        QSlider::groove:vertical {
            width: 4px; background: %24; border-radius: 2px;
        }
        QSlider::sub-page:vertical {
            background: %21; border-radius: 2px;
        }
        QSlider::handle:vertical {
            background: %2; border: 1px solid %10;
            width: 14px; height: 11px; margin: 0 -5px; border-radius: 3px;
        }

        QScrollBar:vertical { background: %24; width: 10px; margin: 0; }
        QScrollBar::handle:vertical {
            background: %25; min-height: 24px; border-radius: 2px; margin: 1px;
        }
        QScrollBar::handle:vertical:hover { background: %26; }
        QScrollBar:horizontal { background: %24; height: 10px; margin: 0; }
        QScrollBar::handle:horizontal {
            background: %25; min-width: 24px; border-radius: 2px; margin: 1px;
        }
        QScrollBar::handle:horizontal:hover { background: %26; }
        QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
        QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

        QSplitter::handle { background: %28; }
        QSplitter::handle:horizontal { width: 3px; }
        QSplitter::handle:vertical { height: 3px; }

        QProgressBar {
            border: 1px solid %6; border-radius: 11px;
            background: %3; color: %2; text-align: center;
            min-height: 22px; max-height: 22px;
            font-weight: 600; font-size: 11px;
        }
        QProgressBar::chunk {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                                        stop:0 %32, stop:1 %15);
            border-radius: 10px;
        }

        QDialog, QMessageBox { background: %1; }

        QTextEdit, QPlainTextEdit {
            background: %16; color: %2;
            border: 1px solid %10; border-radius: 2px;
            selection-background-color: %11; selection-color: %12;
        }
    )")
.arg(win, txt, base, brd, hover, brd,
     btn, btntxt, press, inputbrd,
     hl, hltxt, disabled, press, primary,
     input, tooltip, tiptext, btnPrimaryTxt, focus,
     accent, titleTxt, alt, scBg, scH, scHo,
     fneut, div, tabSel, wChrome, tabTxt, primaryLight);
}

QString dialogStyleSheet() {
    const auto& c = themeColors();
    // Japan95: títulos de grupo em negrito forte.
    const QString wTitle = currentTheme() == AppTheme::Japan95
                               ? QStringLiteral("font-weight: 700;")
                               : QString();
    return QStringLiteral(R"(
        QDialog { background: %1; }
        QLabel { color: %2; }
        QGroupBox {
            font-weight: 600;
            border: 1px solid %3;
            border-radius: 6px;
            margin-top: 14px;
            background: %4;
            color: %5;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            left: 12px;
            top: 4px;
            padding: 0 4px;
            color: %6;
            %21
        }
        QLineEdit, QComboBox, QSpinBox {
            background: %7;
            border: 1px solid %8;
            border-radius: 4px;
            color: %9;
            padding: 3px 6px;
            min-height: 17px;
        }
        QLineEdit:focus, QComboBox:focus, QSpinBox:focus { border-color: %10; }
        QComboBox::drop-down { border: none; }
        QComboBox QAbstractItemView {
            background: %11;
            border: 1px solid %12;
            color: %13;
            selection-background-color: %14;
        }
        QPushButton {
            background: %15;
            border: 1px solid %16;
            border-radius: 4px;
            color: %17;
            padding: 4px 12px;
        }
        QPushButton:hover { background: %18; border-color: %19; }
        QPushButton:pressed { background: %20; }
        QCheckBox { color: %9; }
    )")
        .arg(c.window.name(), c.text.name(), c.dockBorder.name(),
             c.button.name(), c.buttonText.name(), c.accent.name(),
             c.inputBg.name(), c.inputBorder.name(), c.text.name(),
             c.inputFocus.name(), c.button.name(), c.inputBorder.name(),
             c.text.name(), c.highlight.name(), c.button.name(),
             c.inputBorder.name(), c.buttonText.name(), c.btnHover.name(),
             c.dockBorder.name(), c.btnActive.name(), wTitle);
}
