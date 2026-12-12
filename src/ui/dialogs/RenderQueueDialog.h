// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QDialog>
#include <QVector>
#include "colombina/export/ProjectExporter.h"

class QListWidget;
class QProgressBar;
class QPlainTextEdit;
class QPushButton;
class QThread;
class Capstano;
class ExportBuildWorker;
class Frei0rPluginManager;

// Fila de render: várias exportações (formatos/resoluções/fps diferentes)
// executadas em SEQUÊNCIA por um único ffmpeg por vez. Cada item é adicionado
// selecionando as configurações no ExportDialog (modo de configuração).
// A MONTAGEM do comando (que hoje inclui o pré-render das bandas Mesa) roda em
// THREAD separada com progresso e cancelamento — não congela a UI em projetos
// com composições 2D longas.
class RenderQueueDialog : public QDialog {
    Q_OBJECT
public:
    explicit RenderQueueDialog(Project* project, QWidget* parent = nullptr);
    ~RenderQueueDialog() override;
    void setFrei0rManager(Frei0rPluginManager* m) { m_frei0rManager = m; }
private slots:
    void addJob();
    void removeSelected();
    void moveSelected(int dir);
    void startQueue();
    // Fim de um job: controlada=true quando parado pelo teto de memória.
    void onJobFinished(int exitCode, bool controlada);
    void onCommandBuilt(const QStringList& args);
    void onBuildFailed(const QString& err);
private:
    void refreshList();
    void startNextJob();
    void log(const QString& line);
    void setBusy(bool busy);
    void finishBuildThread();
    Project* m_project = nullptr;
    Frei0rPluginManager* m_frei0rManager = nullptr;
    Project m_projectSnap;               // cópia isolada para a thread de build
    QVector<ExportSettings> m_jobs;
    int m_current = -1;
    // Dono ÚNICO do ffmpeg (Capstano.h). Um processo por vez — é o que a
    // fila exige — e substitui o QProcess que vivia aqui, duplicado com o
    // ExportDialog e o Unificar.
    Capstano* m_capstano = nullptr;
    QThread* m_buildThread = nullptr;
    ExportBuildWorker* m_buildWorker = nullptr;
    QListWidget* m_jobsList = nullptr;
    QProgressBar* m_progress = nullptr;
    QPlainTextEdit* m_log = nullptr;
    QPushButton* m_startBtn = nullptr;
    QPushButton* m_addBtn = nullptr;
    QPushButton* m_rmBtn = nullptr;
    QPushButton* m_clearBtn = nullptr;
    QPushButton* m_upBtn = nullptr;
    QPushButton* m_dnBtn = nullptr;
    QPushButton* m_cancelBtn = nullptr;
    double m_total = 0.0;
};