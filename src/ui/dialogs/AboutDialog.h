// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include <QDialog>

class QPushButton;

// Janela "Sobre o Pierrot" (Ajuda ▸ Sobre o Pierrot…): cabeçalho com a
// mascote e as versões dos motores, corpo com recursos, temas, licença,
// créditos e links, e um botão que copia a linha de versão para relatos
// de problema. Substitui a QMessageBox de HTML antiga, que esticava o
// retrato da mascote e trazia conteúdo desatualizado.
class AboutDialog : public QDialog {
    Q_OBJECT
public:
    explicit AboutDialog(QWidget* parent = nullptr);

private:
    void copyVersion();

    QPushButton* m_copyBtn = nullptr;
    QString m_copyText; // texto original do botão (restaura após copiar)
};
