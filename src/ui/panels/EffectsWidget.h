// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.
//
// Painel Effects — busca no topo + abas por tipo (Vídeo | Áudio | Texto |
// Plugins), cada uma com sua árvore de categorias + grade de miniaturas.
// A grade SENTE a árvore: clicar numa pasta/seção mostra só o que está
// nela; num efeito, a categoria dele fica visível com o card destacado.
// A busca casa nome + descrição + id nos DOIS painéis e sobrepõe a
// categoria. Vídeo reúne Efeitos (por categoria) e Predefinições —
// transições de vídeo ficam SÓ no menu da timeline (dono: fora da dock);
// Áudio reúne Efeitos e Transições; Plugins reúne frei0r e
// OFX. IDs: pierrot_* | frei0r:<nome> | <ofxId> | trans:<tipo> | text:<ação>.

#pragma once

#include <QWidget>
#include <QTreeWidget>
#include <QListWidget>
#include <QHash>

class QLineEdit;
class QTabWidget;
class Project;
struct Clip;
struct OfxPluginInfo;

#include "colombina/frei0r/Frei0rPluginManager.h"

static inline const char* const kMimeEffect = "application/x-pierrot-effect";

class EffectTree : public QTreeWidget {
    Q_OBJECT
public:
    using QTreeWidget::QTreeWidget;
protected:
    void startDrag(Qt::DropActions supportedActions) override;
};

// Grade de miniaturas (painel direito do layout dois painéis) — arrasta
// com o MESMO payload da árvore (kMimeEffect).
class EffectGrid : public QListWidget {
    Q_OBJECT
public:
    using QListWidget::QListWidget;
protected:
    void startDrag(Qt::DropActions supportedActions) override;
};

class EffectsWidget : public QWidget {
    Q_OBJECT
public:
    explicit EffectsWidget(QWidget* parent = nullptr);

    void setProject(Project* p) { m_project = p; }
    void setSelectedClip(Clip* clip);
    void setOfxPlugins(const QVector<OfxPluginInfo>& plugins);
    void setFrei0rPlugins(const QVector<Frei0rPluginInfo>& plugins);

signals:
    // effectId: pierrot_* | frei0r:* | <ofxId> | trans:* | text:*
    void effectSelected(const QString& effectId);

private slots:
    void onItemActivated();
    void onSearchChanged(const QString& text);
    // Sincronia árvore ↔ grade (clique na árvore filtra a grade; clique
    // na grade espelha a seleção na árvore sem recolher a categoria).
    void onTreeSelectionChanged();
    void onGridSelectionChanged();

private:
    void buildTree();
    void filterTree(const QString& text);
    // Aplica o filtro de categoria da árvore da aba `t` na grade dela.
    void syncPaneGrid(int t);
    void syncGridFromTree(); // syncPaneGrid(aba atual)
    EffectTree* makeTree();
    static QTreeWidgetItem* addFolder(QTreeWidget* tree, QTreeWidgetItem* parent,
                                      const QString& title);
    // source: "native" (feito no Pierrot), "frei0r" ou "ofx". Define a cor/badge
    // do item para deixar a origem visível à primeira vista.
    void addEffectItem(QTreeWidgetItem* parent, const QString& title,
                       const QString& id, const QString& tip = QString(),
                       const QString& source = QStringLiteral("native"));

    // Painel por aba (árvore + grade de miniaturas) — layout dois painéis
    // estilo browser de efeitos; índice = índice da aba.
    struct EffectPane {
        EffectTree* tree = nullptr;
        EffectGrid* grid = nullptr;
    };

    Project* m_project = nullptr;
    Clip* m_currentClip = nullptr;
    QTabWidget* m_tabs = nullptr;
    QVector<EffectPane> m_panes;
    QLineEdit* m_searchBox = nullptr;
    QVector<OfxPluginInfo> m_ofxPlugins;
    QVector<Frei0rPluginInfo> m_frei0rPlugins;
    // Guardas da sincronia: m_syncing evita o loop árvore↔grade (uma
    // atualiza a outra); m_rebuilding cobre o buildTree (os widgets velhos
    // ainda emite sinais durante a troca das abas).
    bool m_syncing = false;
    bool m_rebuilding = false;
};
