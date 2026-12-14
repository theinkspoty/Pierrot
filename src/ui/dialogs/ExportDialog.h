// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QDialog>
#include <QString>
#include "colombina/models/Project.h"
#include "colombina/export/ProjectExporter.h"
#include "colombina/export/Segmentos.h"

class QLineEdit;
class QComboBox;
class QSpinBox;
class QProgressBar;
class QPlainTextEdit;
class QPushButton;
class QCheckBox;
class Capstano;
class QVariantAnimation;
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
    // Barra de progresso "viva": valor interpolado até o alvo (os saltos
    // de ~1 s do ffmpeg viram uma craw suave) + texto contextual.
    void definirProgresso(int pct, bool direto = false);
    void atualizarTextoBarra();
    // ── Execução por segmentos (S3/F3 — Relatorio-Segmentacao-Plano §5) ──
    // Pula os já gravados (retomada), monta e roda o próximo, ou concatena.
    void iniciarProximoSegmento();
    void concatenar();
    // Falha num segmento: mantém os prontos, volta ao estado ocioso.
    void abortaSegmentos(const QString& motivo);
    void limparSegmentos(); // sucesso: apaga a pasta de segmentos
    QString caminhoSegmento(int i, bool parte) const;
    bool segmentoPronto(int i) const;
    bool prepararDirSegmentos(const ExportSettings& s);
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
    QVariantAnimation* m_animBarra = nullptr;
    double m_velAtual = 0.0; // velocidade do encode (Capstano: "1,3×")
    QString m_rotuloSeg;     // "Segmento 2/5" na barra (vazio = caminho único)
    QString m_logFile;
    // ── Estado da exportação segmentada (S3/F3) ──
    // m_segAtual < 0 = caminho único (inalterado) ou ocioso. Os segmentos
    // gravados ficam em ~/.cache/Pierrot/segments/<fp>/ até o concat dar
    // certo — cancelar ou falhar não perde o que já renderizou (§9).
    Project m_work; // cópia pré-renderizada (LAINKA/OFX), comum aos segmentos
    ExportSettings m_settings;
    QVector<segmentos::Janela> m_janelas;
    int m_segAtual = -1;
    bool m_concatenando = false;
    QString m_dirSegmentos;
    // Arquivos temporários de pré-renderiação (LAINKA/OFX) criados durante o
    // export. Sempre deletados no fim (sucesso, falha, cancelamento ou fecho).
    QStringList m_tempFiles;
    // Gerenciador de plugins OFX (opcional, para pré-renderização).
    OfxPluginManager* m_ofxManager = nullptr;
    Frei0rPluginManager* m_frei0rManager = nullptr;
};
