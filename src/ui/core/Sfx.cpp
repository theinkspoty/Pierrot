// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "Sfx.h"

#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <QtGlobal>

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QAudioOutput>
#include <QMediaPlayer>
#else
#include <QMediaContent>
#include <QMediaPlayer>
#endif

namespace Sfx {
namespace {

bool enabled() {
    return QSettings().value(QStringLiteral("interfaceSounds"), true).toBool();
}

void play(const char* rcPath) {
    if (!enabled()) return;

    // Player descartável por disparo: um erro logo após o "concluído"
    // toca por cima em vez de cortar o som anterior, e nada fica retido
    // depois do fim.
    auto* m = new QMediaPlayer;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    auto* out = new QAudioOutput(m); // filho do player: morre junto
    out->setVolume(0.7f);
    m->setAudioOutput(out);
    m->setSource(QUrl(QStringLiteral("qrc:/") + QLatin1String(rcPath)));
#else
    m->setVolume(70);
    m->setMedia(QMediaContent(
        QUrl(QStringLiteral("qrc:/") + QLatin1String(rcPath))));
#endif
    // Fim natural ou mídia inválida (mp3/backend indisponível) → liberta.
    QObject::connect(m, &QMediaPlayer::mediaStatusChanged, m,
                     [m](QMediaPlayer::MediaStatus st) {
                         if (st == QMediaPlayer::EndOfMedia
                             || st == QMediaPlayer::InvalidMedia)
                             m->deleteLater();
                     });
    m->play();
}

// Timer do toque de inicialização. Estático (app-lifetime) e sem pai:
// criado no primeiro scheduleStartup(), já com o QApplication na vida.
// hold/release só mexem nele — ver Sfx.h.250 ms: cai junto com a
// primeira pintura da janela (o ctor termina → show() → exec(); o som
// acompanha a abertura em vez de chegar atrasado).
QTimer* startupTimer() {
    static QTimer* t = [] {
        auto* q = new QTimer;
        q->setSingleShot(true);
        q->setInterval(250);
        QObject::connect(q, &QTimer::timeout, q,
                         []() { play("sfx/inicializacao.mp3"); });
        return q;
    }();
    return t;
}

bool s_startupHeld = false; // segurado por holdStartup, aguardando release

} // namespace

void scheduleStartup() {
    s_startupHeld = false;
    startupTimer()->start();
}

void holdStartup() {
    // Só segura o que ainda NÃO tocou: se o timer já disparou (app aberto
    // há mais de 250 ms), não há o que adiar.
    if (!startupTimer()->isActive()) return;
    startupTimer()->stop();
    s_startupHeld = true;
}

void releaseStartup() {
    if (!s_startupHeld) return;
    s_startupHeld = false;
    startupTimer()->start(); // toca de novo em250 ms — tela já fechada
}

void playError()        { play("sfx/erro.mp3"); }
void playExportDone()   { play("sfx/exportacao-concluida.mp3"); }
void playMissingMedia() { play("sfx/midia-nao-localizada.mp3"); }

} // namespace Sfx
