// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QDialog>
#include <QString>
#include "colombina/models/Project.h"
#include "colombina/export/ProjectExporter.h"

class QLineEdit;
class QComboBox;
class QSpinBox;
class QProgressBar;
class QPlainTextEdit;
class QPushButton;
class QCheckBox;
class Capstano;
class OfxPluginManager;
class Frei0rPluginManager;

class ExportDialog : public QDialog {
    Q_OBJECT
public:
    enum Mode { Render = 0, Configure = 1 };
    explicit ExportDialog(Project* project, QWidget* parent = nullptr, Mode mode = Render);
    ~ExportDialog() override;
    // Abre o diálogo só para configurar uma exportação (usado pela fila de
    // render): retorna as configurações escolhidas quando o usuário aceitar,
    // ou settings com outputPath vazio se cancelar.
    static ExportSettings askSettings(Project* project, QWidget* parent);
    // Define o gerenciador de plugins OFX para pré-renderização.
    void setOfxManager(OfxPluginManager* mgr) { m_ofxManager = mgr; }
    void setFrei0rManager(Frei0rPluginManager* mgr) { m_frei0rManager = mgr; }
private slots:
    void browseOutput();
    void startExport();
    void requestCancel();
    // Fim de um render: controlada=true quando parado pelo teto de memória.
    void onFinished(int exitCode, bool controlada);
private:
    ExportSettings currentSettings() const;
    void log(const QString& line);
    void deleteTempFiles();
    Project* m_project = nullptr;
    Mode m_mode = Render;
    QLineEdit* m_outEdit = nullptr;
    QComboBox* m_resCombo = nullptr;
    QComboBox* m_fpsCombo = nullptr;
    QComboBox* m_formatCombo = nullptr;
    QSpinBox* m_crfSpin = nullptr;
    QSpinBox* m_vbitrateSpin = nullptr;
    QSpinBox* m_abitrateSpin = nullptr;
    QCheckBox* m_transparentCheck = nullptr;
    QProgressBar* m_progress = nullptr;
    QPlainTextEdit* m_logEdit = nullptr;
    QPushButton* m_startBtn = nullptr;
    // Dono ÚNICO do ffmpeg (ver Capstano.h) — substitui o QProcess que
    // antes vivia aqui, na Fila e no Unificar, triplicado.
    Capstano* m_capstano = nullptr;
    bool m_cancelando = false; // pedido pelo usuário: não mostrar caixa de erro
    double m_total = 0.0;
    QString m_logFile;
    // Arquivos temporários de pré-renderiação (LAINKA/OFX) criados durante o
    // export. Sempre deletados no fim (sucesso, falha, cancelamento ou fecho).
    QStringList m_tempFiles;
    // Gerenciador de plugins OFX (opcional, para pré-renderização).
    OfxPluginManager* m_ofxManager = nullptr;
    Frei0rPluginManager* m_frei0rManager = nullptr;
};
