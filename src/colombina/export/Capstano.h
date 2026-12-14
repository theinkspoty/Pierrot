// Pierrot — editor de vídeo
// Copyright © 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QObject>
#include <QProcess>
#include <QByteArray>
#include <QStringList>

class QTimer;

// Capstano — o TRANSPORT da renderização: dono ÚNICO do ffmpeg.
//
// Analogia com a mesa de fita (princípio 🎛️ "delicadeza de hardware",
// Arquivos/Ideias-usuario.md):
//
//   · capstan + rolo de pressão → define a VELOCIDADE. Aqui: o processo
//     é único e o teto de memória impede a corrida desenfreada que
//     transformava o export em29 GB e OOM kill.
//   · braço de tensão → sensor que INFORMA, não que reclama. O sinal
//     `tensao` emite o VmRSS periódico; quem quiser reduz a taxa, reduz.
//     (No FFmpeg o aviso "100 buffers queued" estava ligado na buzina —
//     `warning_limit *= 10` — e não no servo.)
//   · embreagem de deslize → parada CONTROLADA quando estoura o teto:
//     TERM →, se persistir, KILL. Em vez de deixar o OOM killer rasgar
//     a fita (o OOM mata o processo sem aviso e sem registrar nada).
//
// Substitui os3 QProcess duplicados em ExportDialog, RenderQueueDialog e
// TimelineWidget (Unificar), e centraliza o parse de progresso que hoje
// está escrito DUAS vezes (ExportDialog:512 e RenderQueueDialog:279).
// Contrato completo: Arquivos/Relatorios/Relatorio-Capstano-Contrato.md
class Capstano : public QObject {
    Q_OBJECT

public:
    struct Pedido {
        // argv do ffmpeg, SEM o próprio "ffmpeg" (o Capstano resolve o binário).
        QStringList args;
        // Duração da timeline em segundos;0 = sem barra de progresso.
        double duracaoSeg = 0.0;
        QString binario = QStringLiteral("ffmpeg");
    };

    // Teto de memória (VmRSS do filho, em KB).8 GB — valor que o watchdog
    // dos testes mostrou ser suficiente pra conter o vazamento sem
    // sufocar a máquina (31 GB).
    static constexpr qint64 kTetoRssKbPadrao = 8LL * 1024 * 1024;

    explicit Capstano(QObject* parent = nullptr);
    ~Capstano() override;

    void setTetoRssKb(qint64 kb);
    qint64 tetoRssKb() const { return m_tetoKb; }

    bool ocupado() const;
    // Log acumulado (linhas de progresso excluídas) — o Unificar mostra
    // o fim dele quando o ffmpeg falha.
    QString ultimoLog() const { return m_log; }

public slots:
    // Inicia um render. Devolve false se não começou (já ocupado ou o
    // ffmpeg não abriu) — nesse caso emite `linha` com o motivo, mas NÃO
    // emite `terminou`, porque quem chama decide o que fazer (o ExportDialog
    // limpa temporários, a Fila pula pro próximo job).
    // Se já houver um render em andamento, nunca dois processos juntos:
    // o Capstano é dono ÚNICO.
    bool iniciar(const Pedido& pedido);
    // Parada controlada: TERM e, se persistir após2s, KILL.
    void parar();

signals:
    // Linha de log do ffmpeg (linhas de progresso já filtradas).
    void linha(const QString& texto);
    // Percentual0-100 e velocidade (x,0 quando não informada).
    void progresso(int percentual, double speed);
    // Amostra periódica de memória do filho em KB (0 = processo sumiu).
    void tensao(qint64 rssKb);
    // Fim do render. controlada=true quando parado pelo teto ou por parar().
    void terminou(int exitCode, bool controlada);

private slots:
    void aoLer();
    void aoTerminar(int exitCode, QProcess::ExitStatus status);
    void aoTique();

private:
    qint64 lerRssKb() const;
    void emitirProgresso(const QString& linha);

    QProcess m_proc;
    QTimer* m_tique = nullptr;
    QByteArray m_buf;   // resto de linha entre leituras (ffmpeg usa \r)
    QString m_log;      // log sem as linhas de progresso
    double m_duracaoSeg = 0.0;
    qint64 m_tetoKb = kTetoRssKbPadrao;
    bool m_controlada = false;
};
