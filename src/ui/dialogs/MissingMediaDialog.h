// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include "colombina/models/Project.h"

#include <QDialog>
#include <QHash>
#include <QVector>

class QLabel;
class QListWidget;
class QPushButton;

// Tela de "mídia faltando" (relink), aberta quando um projeto referencia
// arquivos que não estão mais em disco (movidos, renomeados ou apagados) —
// o mesmo fluxo do Vegas Pro ao abrir projeto com mídia sumida.
//
// Lista os arquivos ausentes (nome em destaque + caminho esperado embaixo,
// pedido do dono 29/12) e oferece três saídas:
//   • Localizar…       — re-aponta o item selecionado (e os irmãos de
//                        mesma pasta com o mesmo nome, em lote);
//   • Localizar tudo…  — escolhe UMA pasta e varre recursivo por nome,
//                        reconectando tudo o que bater;
//   • Abrir mesmo assim — segue com o que restou ausente.
//
// A arte (mascote com a chave inglesa) fica fixa à esquerda, mesmo arranjo
// do AboutDialog: arte de um lado, conteúdo rolando do outro.
//
// O diálogo NÃO toca no projeto: devolve um mapa caminho antigo → caminho
// novo (relinks()) e quem chama aplica. Cancelar = mapa vazio.
class MissingMediaDialog : public QDialog {
    Q_OBJECT
public:
    explicit MissingMediaDialog(const QVector<Project::MissingMedia>& missing,
                                QWidget* parent = nullptr);

    // Mapa caminho antigo → caminho novo dos itens reconectados. Só os
    // reconectados — itens ainda ausentes não aparecem aqui.
    QHash<QString, QString> relinks() const { return m_relinks; }

    // Quantos itens da lista continuam sem arquivo.
    int stillMissing() const;

private:
    void locateSelected();  // Localizar… (item selecionado + irmãos)
    void locateAll();       // Localizar tudo… (varre uma pasta por nome)
    void applyRelink(int row, const QString& newPath);
    void refreshRow(int row);
    void refreshStatus();

    QVector<Project::MissingMedia> m_entries;
    QHash<QString, QString> m_relinks; // antigo → novo
    QListWidget* m_list = nullptr;
    QLabel* m_status = nullptr;        // "N de M reconectados"
    QPushButton* m_locateBtn = nullptr;
    QPushButton* m_locateAllBtn = nullptr;
    QPushButton* m_openBtn = nullptr;
};
