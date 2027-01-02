// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

// Sons da interface — os quatro mp3 de assets/efeitos sonoros/ embutidos
// no resources.qrc (alias sfx/*). One-shot num QMediaPlayer descartável
// por disparo (sons simultâneos não se atropelam). Liga/desliga em
// Configurações › Geral (chave "interfaceSounds", padrão LIGADO).
// Sem backend de áudio ou sem mp3 no sistema: falha em silêncio.
namespace Sfx {

// Inicialização: agenda o toque (250 ms — cai junto com a primeira
// pintura da janela, acompanhando a abertura). Chamado no fim do ctor do
// MainWindow (antes do show/exec).
void scheduleStartup();

// Segura/retoma o toque de inicialização quando uma tela MODAL vai abrir
// (ex.: mídia não localizada na abertura do projeto): sem isso o timer
// dispara durante o loop modal e o som toca atrás do diálogo. hold é
// no-op se o toque já aconteceu; release é no-op se nada está segurado —
// os dois podem ser chamados em sequências repetidas sem efeito colateral.
void holdStartup();
void releaseStartup();

void playError();        // erro.mp3 — falha de exportação etc.
void playExportDone();   // exportação concluida.mp3 — export ok
void playMissingMedia(); // midia não localizada.mp3 — tela de relink

} // namespace Sfx
