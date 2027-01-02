// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#pragma once

#include "colombina/models/Project.h"

#include <QDialog>
#include <QHash>
#include <QStringList>
#include <QVector>

class QLabel;
class QListWidget;
class QPushButton;

// Tela de "mídia faltando" (relink), aberta quando um projeto referencia
// arquivos que não estão mais em disco (movidos, renomeados ou apagados) —
// o mesmo fluxo do Vegas Pro ao abrir projeto com mídia sumida.
//
// Lista os arquivos ausentes (nome em destaque + caminho esperado embaixo,
// pedido do dono 29/12) e oferece quatro saídas:
//   • Localizar…       — re-aponta o item selecionado (e os irmãos de
//                        mesma pasta com o mesmo nome, em lote);
//   • Localizar tudo…  — escolhe UMA pasta e varre recursivo por nome,
//                        reconectando tudo o que bater;
//   • Remover do projeto — apaga as mídias selecionadas (a lista aceita
//                        várias — Shift/clique) e os clipes que usam elas:
//                        some com o que não se quer mais e o aviso não
//                        volta na próxima abertura;
//   • Abrir mesmo assim — segue com o que restou ausente.
//
// A arte (mascote com a chave inglesa) fica fixa à esquerda, mesmo arranjo
// do AboutDialog: arte de um lado, conteúdo rolando do outro.
//
// O diálogo NÃO toca no projeto: devolve um mapa caminho antigo → caminho
// novo (relinks()) e os ids excluídos (removedIds()) e quem chama aplica.
// Cancelar = mapa e lista vazios.
class MissingMediaDialog : public QDialog {
    Q_OBJECT
public:
    explicit MissingMediaDialog(const QVector<Project::MissingMedia>& missing,
                                QWidget* parent = nullptr);

    // Mapa caminho antigo → caminho novo dos itens reconectados. Só os
    // reconectados — itens ainda ausentes não aparecem aqui.
    QHash<QString, QString> relinks() const { return m_relinks; }

    // MediaItem::id das entradas que o usuário mandou excluir do projeto
    // (junto com os clipes que as usam). Vazio = nada excluído.
    QStringList removedIds() const { return m_removedIds; }

    // Quantos itens da lista continuam sem arquivo (os excluídos saem da
    // lista e do projeto — não entram nesta conta).
    int stillMissing() const;

private:
    void locateSelected();  // Localizar… (item selecionado + irmãos)
    void locateAll();       // Localizar tudo… (varre uma pasta por nome)
    void removeSelected();  // Remover do projeto (linhas selecionadas)
    void applyRelink(int row, const QString& newPath);
    void refreshRow(int row);
    void refreshStatus();

    QVector<Project::MissingMedia> m_entries;
    QHash<QString, QString> m_relinks; // antigo → novo
    QStringList m_removedIds;          // ids excluídos (ordem da lista)
    QListWidget* m_list = nullptr;
    QLabel* m_status = nullptr;        // "N de M reconectados"
    QPushButton* m_locateBtn = nullptr;
    QPushButton* m_locateAllBtn = nullptr;
    QPushButton* m_removeBtn = nullptr;
    QPushButton* m_openBtn = nullptr;
};
