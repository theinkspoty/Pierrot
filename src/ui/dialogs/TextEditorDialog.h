// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QWidget>
#include <QDialog>
#include <QColor>
#include "colombina/models/Project.h"

class QPlainTextEdit;
class QFontComboBox;
class QDoubleSpinBox;
class QCheckBox;
class QSlider;
class QPushButton;
class QLabel;
class QTabWidget;
class QTimer;
class QEvent;
class TextPreview;

// Formulário de edição de texto/título, reutilizado em dois contextos:
//   • dentro do diálogo modal (TextEditorDialog), aplicando só no OK;
//   • dentro de um painel dockável (live), aplicando a cada mudança.
// Edita o TextStyle efetivo do clipe: se ele estiver vinculado a um
// TextResource (cópia unificada), escreve no recurso (atualiza os vinculados).
//
// O alvo é guardado por ID (não por ponteiro): o restore do undo recria os
// clipes e um Clip* ficaria pendurado até a próxima troca de seleção.
class TextEditorWidget : public QWidget {
    Q_OBJECT
public:
    explicit TextEditorWidget(QWidget* parent = nullptr);

    // Define o clipe editado (nullptr desabilita o formulário).
    void setContext(Project* project, Clip* clip);
    // Modo live: cada mudança é aplicada na hora (emite changed()). Desligado,
    // o formulário só escreve quando apply() é chamado (diálogo modal).
    void setLive(bool live) { m_live = live; }
    // Escreve os controles no estilo do clipe e emite changed().
    void apply();
    // Re-lê o modelo (mudança noutra porta: Propriedades, timeline, undo).
    // No-op se o widget não tiver alvo ou se o usuário estiver digitando.
    void resyncFromModel();
    // Fecha a tira de edição pendente (empurra o undo agora). Chamado antes
    // de um undo/redo: o snapshot tem que existir ANTES do restore.
    void flushPendingUndo();

signals:
    void changed();
    // Fim de uma tira de edição → MainWindow::pushUndo (semântica PÓS da
    // pilha de snapshots; ver Arquivos/Relatorios/Relatorio-Undo-2-Acoes.md).
    void editStart();

protected:
    void changeEvent(QEvent* ev) override;

private:
    void applyStyles();
    QPushButton* makeSwatch(const QColor& color, QWidget* parent);
    void pickColor(QPushButton* btn);
    void syncFromStyle();
    void refreshPreview();
    void onEdited();
    TextStyle currentStyle() const;
    TextStyle* style() const;
    Clip* targetClip() const;
    void updateValueLabels();
    void setOutlineEnabled(bool on);
    void setBackgroundEnabled(bool on);

    Project* m_project = nullptr;
    QString m_clipId;        // id do clipe alvo (vazio = sem alvo)
    bool m_live = false;
    bool m_updating = false; // evita reentrância ao carregar os controles
    QTimer* m_undoTimer = nullptr; // coalescência do push de undo (700 ms)

    TextPreview* m_preview = nullptr;
    QLabel* m_emptyHint = nullptr;
    QTabWidget* m_tabs = nullptr;

    QPlainTextEdit* m_text = nullptr;
    QFontComboBox* m_font = nullptr;
    QDoubleSpinBox* m_size = nullptr;   // % da altura do quadro
    QCheckBox* m_bold = nullptr;
    QPushButton* m_fillBtn = nullptr;
    QCheckBox* m_outlineOn = nullptr;
    QDoubleSpinBox* m_outlineW = nullptr; // % da altura
    QPushButton* m_outlineBtn = nullptr;
    QCheckBox* m_bgOn = nullptr;
    QPushButton* m_bgBtn = nullptr;
    QPushButton* m_alignBtns[3] = {nullptr, nullptr, nullptr};
    QSlider* m_posX = nullptr;
    QSlider* m_posY = nullptr;
    QLabel* m_posXVal = nullptr;
    QLabel* m_posYVal = nullptr;
};

// Diálogo modal clássico (criação/edição de um clipe de texto).
class TextEditorDialog : public QDialog {
    Q_OBJECT
public:
    explicit TextEditorDialog(Project* project, Clip* clip, QWidget* parent = nullptr);
    void accept() override;

private:
    TextEditorWidget* m_editor = nullptr;
};
