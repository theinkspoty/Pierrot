// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/panels/EffectsWidget.h"
#include "colombina/models/Project.h"
#include "ui/monitor/PreviewWidget.h"
#include "colombina/frei0r/Frei0rPluginManager.h"
#include "ui/core/Theme.h"

#include <QVBoxLayout>
#include <QLabel>
#include <QFont>
#include <QDrag>
#include <QMimeData>
#include <QPixmap>
#include <QPainter>
#include <QLinearGradient>
#include <QIcon>
#include <QLineEdit>
#include <QTreeWidgetItem>
#include <QSet>
#include <QTabWidget>
#include <QSplitter>

// ── EffectTree: arrasto Premiere ─────────────────────────────────────────

// Arraste compartilhado árvore/grade — mesmo payload (kMimeEffect), o
// drop no clipe não distingue a origem.
static void startEffectDrag(QWidget* source, const QString& effectId,
                            const QString& label) {
    auto* drag = new QDrag(source);
    auto* md = new QMimeData;
    md->setData(QLatin1String(kMimeEffect), effectId.toUtf8());
    drag->setMimeData(md);

    QPixmap pix(140, 28);
    pix.fill(QColor(40, 42, 48, 200));
    QPainter p(&pix);
    p.setPen(QColor(220, 221, 222));
    p.setFont(QFont(QStringLiteral("sans-serif"), 9));
    p.drawText(pix.rect(), Qt::AlignCenter,
               label.isEmpty() ? effectId : label);
    p.end();
    drag->setPixmap(pix);
    drag->exec(Qt::CopyAction);
}

void EffectTree::startDrag(Qt::DropActions) {
    auto* item = currentItem();
    if (!item) return;
    const QVariant v = item->data(0, Qt::UserRole);
    if (!v.isValid()) return;
    startEffectDrag(this, v.toString(), item->text(0));
}

void EffectGrid::startDrag(Qt::DropActions) {
    auto* item = currentItem();
    if (!item) return;
    const QVariant v = item->data(Qt::UserRole);
    if (!v.isValid()) return;
    startEffectDrag(this, v.toString(), item->text());
}

// ── Helpers de árvore ────────────────────────────────────────────────────

QTreeWidgetItem* EffectsWidget::addFolder(QTreeWidget* tree, QTreeWidgetItem* parent,
                                          const QString& title) {
    auto* item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(tree);
    item->setText(0, title);
    // Pastas SELECIONÁVEIS: a sincronia árvore↔grade precisa que clicar
    // numa pasta troque o currentItem (o flag antigo impedia). Seguro —
    // startDrag/onItemActivated já ignoram itens sem Qt::UserRole.
    item->setFlags(item->flags() | Qt::ItemIsSelectable);
    QFont bold;
    bold.setBold(true);
    item->setFont(0, bold);
    item->setExpanded(true);
    // Faixa de seção (estilo Vegas): linha mais alta com fundo próprio e
    // cor de destaque do tema — separa os grupos sem bordas duras.
    item->setSizeHint(0, QSize(0, 26));
    item->setBackground(0, QBrush(themeColors().alternateBase));
    item->setForeground(0, themeColors().link);
    return item;
}

// ── Miniaturas de preview dos efeitos (Ideia #23) ─────────────────────
// Arte do dono (imagens/pierrot-fx-thumb.png,1280×720) como sample — é
// ela que os efeitos "vestem". Se o recurso faltar, cai no card sintético
// (degradê, área de chroma, círculo, xadres, tiras). Cache por id;
// ids sem suporte devolvem QIcon() e o chamador cai no ícone antigo.
static const QImage& effectSampleCard() {
    static const QImage img = [] {
        QImage art(QStringLiteral(":/fx-thumb.png"));
        if (!art.isNull()) {
            return art.convertToFormat(QImage::Format_ARGB32)
                .scaled(128, 72, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
        QImage im(128, 72, QImage::Format_ARGB32);
        im.fill(Qt::transparent);
        QPainter p(&im);
        p.setRenderHint(QPainter::Antialiasing);
        QLinearGradient sky(0, 0, 0, im.height());
        sky.setColorAt(0.0, QColor(40, 90, 170));
        sky.setColorAt(1.0, QColor(170, 210, 240));
        p.fillRect(im.rect(), sky);
        // Área verde (o chroma key fica transparente aqui — vê o corte).
        p.fillRect(QRect(0, im.height() - 26, 42, 26), QColor(0, 180, 60));
        // Círculo quente (rosto substituto).
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(240, 190, 140));
        p.drawEllipse(QPointF(64, 32), 17, 17);
        // Xadres (leitura de blur/grain/psx).
        for (int y = 0; y < 3; ++y)
            for (int x = 0; x < 3; ++x)
                if ((x + y) % 2 == 0)
                    p.fillRect(QRect(96 + x * 10, im.height() - 26 + y * 9, 10, 9),
                               QColor(235, 235, 235));
        // Tiras diagonais (contraste/grão).
        p.setPen(QPen(QColor(255, 255, 255, 140), 2));
        for (int x = -20; x < im.width(); x += 9)
            p.drawLine(QPoint(x, 0), QPoint(x + 18, 18));
        p.end();
        return im;
    }();
    return img;
}

static QIcon effectPreviewIcon(const QString& id) {
    static QHash<QString, QIcon> cache;
    const auto it = cache.constFind(id);
    if (it != cache.constEnd()) return it.value();

    Clip c;
    if (id == QLatin1String("pierrot_brightness")) c.brightness = 0.5;
    else if (id == QLatin1String("pierrot_contrast")) c.contrast = 1.9;
    else if (id == QLatin1String("pierrot_saturation")) c.saturation = 0.15;
    else if (id == QLatin1String("pierrot_blur")) c.blur = 6.0;
    else if (id == QLatin1String("pierrot_grayscale")) c.grayscale = true;
    else if (id == QLatin1String("pierrot_filmgrain")) {
        c.filmGrain = true;
        c.filmGrainAmount = 0.6;
        c.filmGrainSize = 2;
    } else if (id == QLatin1String("pierrot_psx")) {
        c.psxEnabled = true;
        c.psxBits = 4;
        c.psxDither = true;
    } else if (id == QLatin1String("pierrot_chromakey")) {
        c.chromaKey = true;
        c.chromaKeyColor = QColor(0, 180, 60); // = a área verde do sample
        c.chromaKeySimilarity = 0.30;
        c.chromaKeySoftness = 0.25;
    } else if (id == QLatin1String("pierrot_peaky")) {
        c.peakyEnabled = true;
    } else {
        return QIcon(); // sem suporte (lumetri/lainka/motion/particles)
    }

    QImage img = effectSampleCard().copy();
    if (id == QLatin1String("pierrot_chromakey")) {
        // A arte pode não ter área verde: pinta uma no canto — o thumb do
        // chroma precisa mostrar o corte (combinado na conversa da mascote).
        QPainter gp(&img);
        gp.fillRect(QRect(0, img.height() - 26, 42, 26), QColor(0, 180, 60));
    }
    PreviewWidget::applyBasicEffectsOn(img, c, 0.0);
    const QIcon ic = QIcon(QPixmap::fromImage(img));
    cache.insert(id, ic);
    return ic;
}

void EffectsWidget::addEffectItem(QTreeWidgetItem* parent, const QString& title,
                                  const QString& id, const QString& tip,
                                  const QString& source) {
    auto* item = new QTreeWidgetItem(parent);
    item->setText(0, title);
    item->setData(0, Qt::UserRole, id);
    if (!tip.isEmpty()) item->setToolTip(0, tip);

    // Badge de origem: deixa óbvio o que é nativo x plugin (frei0r/OFX), o
    // ponto mais confuso do painel. Nativo fica sem marca; plugin ganha um
    // quadradinho colorido + tom no texto.
    QColor badge;
    QString tag;
    if (source == QLatin1String("frei0r")) {
        badge = QColor(124, 196, 116);
        tag = tr("frei0r");
    } else if (source == QLatin1String("ofx")) {
        badge = QColor(186, 150, 232);
        tag = tr("OFX");
    }
    QIcon rowIcon;
    if (!badge.isValid()) {
        // Nativo: miniatura de preview REAL do efeito (Ideia #23) — o
        // sample padrão é aplicado uma vez e cacheado. Sem suporte, cai
        // no quadradinho com a inicial (canvas56×32 = mesmo tamanho).
        rowIcon = effectPreviewIcon(id);
        if (rowIcon.isNull()) {
            QPixmap pm(56, 32);
            pm.fill(Qt::transparent);
            QPainter ip(&pm);
            ip.setRenderHint(QPainter::Antialiasing, true);
            ip.setPen(Qt::NoPen);
            ip.setBrush(QColor(96, 132, 190));
            ip.drawRoundedRect(QRectF(20, 6, 16, 20), 4, 4);
            ip.setPen(Qt::white);
            QFont f;
            f.setBold(true);
            f.setPixelSize(ThemeFont::micro);
            ip.setFont(f);
            ip.drawText(QRect(0, 0, 56, 32), Qt::AlignCenter,
                        title.left(1).toUpper());
            rowIcon = QIcon(pm);
        }
        item->setIcon(0, rowIcon);
        item->setSizeHint(0, QSize(0, 38));
    } else {
        QPixmap pm(56, 32);
        pm.fill(Qt::transparent);
        {
            QPainter bp(&pm);
            bp.setRenderHint(QPainter::Antialiasing, true);
            bp.setPen(Qt::NoPen);
            bp.setBrush(badge);
            bp.drawEllipse(24, 12, 8, 8);
        }
        rowIcon = QIcon(pm);
        item->setIcon(0, rowIcon);
        item->setSizeHint(0, QSize(0, 38));
        item->setForeground(0, badge.lighter(115));
        const QString hint = tip.isEmpty() ? tag : (tag + QStringLiteral(" — ") + tip);
        item->setToolTip(0, hint);
    }

    // Grade do painel direito: mesmo ícone/id/tooltip — o arraste usa o
    // mesmo payload (kMimeEffect), o drop não distingue a origem.
    if (!m_panes.isEmpty() && m_panes.last().grid) {
        auto* gi = new QListWidgetItem(rowIcon, title);
        gi->setData(Qt::UserRole, id);
        gi->setToolTip(item->toolTip(0));
        gi->setSizeHint(QSize(172, 120));
        if (badge.isValid()) gi->setForeground(badge.lighter(115));
        m_panes.last().grid->addItem(gi);
    }
}

// ── Construtor — layout Premiere (busca + abas por tipo) ─────────────────

EffectsWidget::EffectsWidget(QWidget* parent) : QWidget(parent) {
    // Visual (acordo: referências Vegas/Premiere — Aparencia.md):
    // painel com respiro lateral, busca em "pílula" com foco em destaque,
    // abas com sublinhado de acento (estilo Premiere).
    auto* rootLay = new QVBoxLayout(this);
    rootLay->setContentsMargins(8, 6, 8, 4);
    rootLay->setSpacing(6);

    // Busca no topo (como o Effects do Premiere).
    m_searchBox = new QLineEdit(this);
    m_searchBox->setPlaceholderText(tr("Buscar efeitos…"));
    m_searchBox->setClearButtonEnabled(true);
    m_searchBox->setStyleSheet(QStringLiteral(
        "QLineEdit { background:%1; color:%2; border:1px solid rgba(255,255,255,0.09); "
        "border-radius:6px; padding:5px 8px; font-size:11px; }"
        "QLineEdit:hover { border-color:rgba(255,255,255,0.18); }"
        "QLineEdit:focus { border:1px solid rgba(90,150,230,0.70); }")
        .arg(themeColors().effectsSearchBg.name())
        .arg(themeColors().text.name()));
    rootLay->addWidget(m_searchBox);

    // Abas por tipo de efeito (Vídeo | Áudio | Texto | Plugins); cada aba
    // tem sua própria árvore.
    m_tabs = new QTabWidget(this);
    m_tabs->setDocumentMode(true);
    m_tabs->setStyleSheet(QStringLiteral(
        "QTabWidget::pane { border:none; }"
        "QTabBar::tab { background:transparent; color:%1; padding:4px 9px;"
        " margin-right:3px; font-size:11px; }"
        "QTabBar::tab:selected { color:%1;"
        " border-bottom:2px solid rgb(90,150,230); }"
        "QTabBar::tab:hover { color:rgba(255,255,255,0.85); }")
        .arg(themeColors().text.name()));
    rootLay->addWidget(m_tabs, 1);

    connect(m_searchBox, &QLineEdit::textChanged,
            this, &EffectsWidget::onSearchChanged);

    buildTree();
}

// Cria uma árvore de efeitos padrão (opções + arrasto) para uma aba.
EffectTree* EffectsWidget::makeTree() {
    auto* tree = new EffectTree(this);
    tree->setHeaderHidden(true);
    tree->setRootIsDecorated(true);
    tree->setIndentation(16);
    // Ícones em56×32: as miniaturas de preview (Ideia #23) precisam de
    // espaço — pontos/quadradinhos de fallback usam o mesmo canvas.
    tree->setIconSize(QSize(56, 32));
    tree->setSelectionMode(QAbstractItemView::SingleSelection);
    tree->setDragEnabled(true);
    tree->setDragDropMode(QAbstractItemView::DragOnly);
    // Itens com cantos arredondados, respiro e seleção com barra de acento
    // (padrão Premiere); hover sutil. O fundo/cores vêm do tema ativo.
    tree->setStyleSheet(QStringLiteral(
        "QTreeWidget { background:%1; border:none; font-size:11px; }"
        "QTreeWidget::item { padding:4px 5px; border-radius:5px;"
        " margin:1px 0px; color:%2; }"
        "QTreeWidget::item:hover { background:rgba(255,255,255,0.07); }"
        "QTreeWidget::item:selected { background:rgba(80,140,220,0.30);"
        " border-left:2px solid rgb(90,150,230); color:%2; }"
        "QTreeWidget::branch { background:transparent; }")
        .arg(themeColors().base.name())
        .arg(themeColors().text.name()));
    connect(tree, &QTreeWidget::itemDoubleClicked,
            this, [this](QTreeWidgetItem*) { onItemActivated(); });
    connect(tree, &QTreeWidget::itemActivated,
            this, [this](QTreeWidgetItem*, int) { onItemActivated(); });
    return tree;
}

// ── Árvore por abas (Vídeo | Áudio | Texto | Plugins) ────────────────────

// Acha um item da árvore pelo id do efeito (espelha a ativação do grid).
static QTreeWidgetItem* findTreeItemById(QTreeWidgetItem* root, const QString& id) {
    if (!root) return nullptr;
    if (root->data(0, Qt::UserRole).toString() == id) return root;
    for (int i = 0; i < root->childCount(); ++i)
        if (auto* f = findTreeItemById(root->child(i), id)) return f;
    return nullptr;
}

void EffectsWidget::buildTree() {
    const int wasTab = m_tabs->currentIndex();
    // Os widgets velhos (deleteLater) ainda emitem sinais durante a troca
    // das abas — as guardas de sincronia ignoram enquanto isto estiver true.
    m_rebuilding = true;
    m_panes.clear();
    // Remove as árvores das abas antigas (recriadas a seguir).
    while (m_tabs->count() > 0) {
        QWidget* w = m_tabs->widget(0);
        m_tabs->removeTab(0);
        w->deleteLater();
    }

    // Painel = árvore (esquerda) + grade de miniaturas (direita) — layout
    // dois painéis estilo browser de efeitos. Registrado em m_panes ANTES
    // dos itens: addEffectItem popula a grade do último painel.
    auto makePane = [this](EffectTree* tree) -> QWidget* {
        auto* grid = new EffectGrid(this);
        grid->setViewMode(QListView::IconMode);
        grid->setIconSize(QSize(160, 90));
        grid->setGridSize(QSize(180, 128));
        grid->setResizeMode(QListView::Adjust);
        grid->setMovement(QListView::Static);
        grid->setWrapping(true);
        grid->setSpacing(4);
        grid->setSelectionMode(QAbstractItemView::SingleSelection);
        grid->setDragEnabled(true);
        grid->setDragDropMode(QAbstractItemView::DragOnly);
        grid->setStyleSheet(QStringLiteral(
            "QListWidget { background:%1; border:none; font-size:11px; }"
            "QListWidget::item { padding:6px; border-radius:6px; color:%2; }"
            "QListWidget::item:hover { background:rgba(255,255,255,0.07); }"
            "QListWidget::item:selected { background:rgba(80,140,220,0.30);"
            " border:1px solid rgb(90,150,230); color:%2; }")
            .arg(themeColors().base.name())
            .arg(themeColors().text.name()));

        // Duplo clique/Enter = mesmo caminho da árvore (espelha o item e
        // emite o mesmo effectSelected).
        const auto activate = [this, tree](QListWidgetItem* gi) {
            const QString id = gi->data(Qt::UserRole).toString();
            for (int i = 0; i < tree->topLevelItemCount(); ++i) {
                if (auto* f = findTreeItemById(tree->topLevelItem(i), id)) {
                    tree->setCurrentItem(f);
                    break;
                }
            }
            onItemActivated();
        };
        connect(grid, &QListWidget::itemDoubleClicked, this, activate);
        connect(grid, &QListWidget::itemActivated, this, activate);

        // Sincronia árvore ↔ grade (slots declarados no .h).
        connect(tree, &QTreeWidget::currentItemChanged, this,
                [this](QTreeWidgetItem*, QTreeWidgetItem*) {
                    onTreeSelectionChanged();
                });
        connect(grid, &QListWidget::currentRowChanged, this,
                [this](int) { onGridSelectionChanged(); });

        auto* pane = new QWidget;
        auto* spl = new QSplitter(Qt::Horizontal, pane);
        spl->setChildrenCollapsible(false);
        auto* pl = new QHBoxLayout(pane);
        pl->setContentsMargins(0, 0, 0, 0);
        pl->addWidget(spl);
        tree->setMinimumWidth(150);
        spl->addWidget(tree);
        spl->addWidget(grid);
        spl->setStretchFactor(0, 0);
        spl->setStretchFactor(1, 1);
        spl->setSizes({220, 640});
        m_panes.append({tree, grid});
        return pane;
    };

    // ── Aba Vídeo: Video Effects (por categoria) + Transitions + Presets ─
    EffectTree* videoTree = makeTree();
    QWidget* videoPane = makePane(videoTree);

    auto* videoFx = addFolder(videoTree, nullptr, tr("Video Effects (do Pierrot)"));
    auto* adjust = addFolder(videoTree, videoFx, tr("Adjust"));
    addEffectItem(adjust, tr("Brightness & Contrast"), QStringLiteral("pierrot_brightness"),
                  tr("Ajusta luminosidade (brilho) da imagem"));
    addEffectItem(adjust, tr("Contrast"), QStringLiteral("pierrot_contrast"),
                  tr("Controla diferença entre claros e escuros"));
    addEffectItem(adjust, tr("Saturation"), QStringLiteral("pierrot_saturation"),
                  tr("Intensidade das cores (0 = preto e branco)"));
    addEffectItem(adjust, tr("Color Correction (Lumetri)"), QStringLiteral("pierrot_lumetri"),
                  tr("Abre a correção de cor estilo Lumetri no clipe"));
    addEffectItem(adjust, tr("Peaky"), QStringLiteral("pierrot_peaky"),
                  tr("Look sombrio estilo Peaky Blinders: exposição baixa, "
                     "contraste, dessaturação, teal & âmbar, vinheta e grão"));

    auto* blur = addFolder(videoTree, videoFx, tr("Blur & Sharpen"));
    addEffectItem(blur, tr("Gaussian Blur"), QStringLiteral("pierrot_blur"),
                  tr("Desfoque gaussiano (box blur no preview/export)"));

    auto* channel = addFolder(videoTree, videoFx, tr("Channel"));
    addEffectItem(channel, tr("Black & White"), QStringLiteral("pierrot_grayscale"),
                  tr("Converte para escala de cinza"));

    auto* key = addFolder(videoTree, videoFx, tr("Key"));
    addEffectItem(key, tr("Chroma Key"), QStringLiteral("pierrot_chromakey"),
                  tr("Remove cor (verde por padrão) para transparência"));

    auto* stylize = addFolder(videoTree, videoFx, tr("Stylize"));
    addEffectItem(stylize, tr("Film Grain"), QStringLiteral("pierrot_filmgrain"),
                  tr("Grão de filme: ruído monocromático animado por quadro (estética de película)"));
    addEffectItem(stylize, tr("PSX"), QStringLiteral("pierrot_psx"),
                  tr("Granulado retrô: quantização de cor + dithering estilo PlayStation 1"));
    addEffectItem(stylize, tr("LAINKA (stop motion)"), QStringLiteral("pierrot_lainka"),
                  tr("Stop motion: jitter, flicker, warp, dust, scratch"));
    addEffectItem(stylize, tr("MotiOn (motion blur)"), QStringLiteral("pierrot_motion"),
                  tr("Motion blur por amostragem da imagem"));
    addEffectItem(stylize, tr("Partículas"), QStringLiteral("pierrot_particles"),
                  tr("Comportamentos estilo PSX: pó, faíscas, chuva, neve, "
                     "mosca e fragmentação da imagem (com direção)"));
    addEffectItem(stylize, tr("VHS Simulator"), QStringLiteral("pierrot_vhs"),
                  tr("Fita VHS anos80/90: tracking, dropouts, vazamento "
                     "cromático, wow&flutter, head-switch e OSD"));
    addEffectItem(stylize, tr("Game Boy"), QStringLiteral("pierrot_gb"),
                  tr("Handheld4 tons: reduz pra ~160×144 e mapeia a "
                     "luminância pra4 cores de paleta (DMG + variantes)"));
    addEffectItem(stylize, tr("Fantasma de Fósforo"), QStringLiteral("pierrot_ghost"),
                  tr("Persistência do tubo: o quadro anterior vaza nas "
                     "áreas claras — rastro que acompanha o movimento"));
    addEffectItem(stylize, tr("Interlacing480i"), QStringLiteral("pierrot_interlace"),
                  tr("Campos alternados estilo Dreamcast: metade das "
                     "linhas vem do quadro anterior — dentes de pente "
                     "em movimento"));
    addEffectItem(stylize, tr("Resolução PS1"), QStringLiteral("pierrot_lowres"),
                  tr("Baixa resolução + ampliação por vizinho mais próximo "
                     "— blocos e escadas do PS1 (160–640 px)"));

    auto* videoTr = addFolder(videoTree, nullptr, tr("Video Transitions"));
    auto* dissolve = addFolder(videoTree, videoTr, tr("Dissolve"));
    addEffectItem(dissolve, tr("Dissolve"), QStringLiteral("trans:dissolve"),
                  tr("Crossfade quando o próximo clipe se sobrepõe"));
    auto* motion = addFolder(videoTree, videoTr, tr("Motion"));
    addEffectItem(motion, tr("Zoom"), QStringLiteral("trans:zoom"),
                  tr("O próximo clipe entra ampliado e assenta em 1.0"));
    addEffectItem(motion, tr("Slide Left"), QStringLiteral("trans:slide"),
                  tr("O próximo clipe desliza da direita"));
    addEffectItem(motion, tr("Spin"), QStringLiteral("trans:spin"),
                  tr("O próximo clipe gira enquanto entra"));
    addEffectItem(motion, tr("Blur"), QStringLiteral("trans:blur"),
                  tr("Desfoca o clipe de saída durante a transição"));
    auto* wipe = addFolder(videoTree, videoTr, tr("Wipe"));
    addEffectItem(wipe, tr("Wipe Left"), QStringLiteral("trans:wipeleft"));
    addEffectItem(wipe, tr("Wipe Right"), QStringLiteral("trans:wiperight"));
    addEffectItem(wipe, tr("Wipe Up"), QStringLiteral("trans:wipeup"));
    addEffectItem(wipe, tr("Wipe Down"), QStringLiteral("trans:wipedown"));
    addEffectItem(wipe, tr("Wipe Top-Left"), QStringLiteral("trans:wipetl"));
    addEffectItem(wipe, tr("Wipe Top-Right"), QStringLiteral("trans:wipetr"));
    addEffectItem(wipe, tr("Wipe Bottom-Right"), QStringLiteral("trans:wipebr"));
    addEffectItem(wipe, tr("Wipe Bottom-Left"), QStringLiteral("trans:wipebl"));

    auto* presets = addFolder(videoTree, nullptr, tr("Presets"));
    addEffectItem(presets, tr("Fade In"), QStringLiteral("text:fadeIn"),
                  tr("Aplica fade-in no clipe selecionado"));
    addEffectItem(presets, tr("Fade Out"), QStringLiteral("text:fadeOut"),
                  tr("Aplica fade-out no clipe selecionado"));

    m_tabs->addTab(videoPane, tr("Vídeo"));

    // ── Aba Áudio: Audio Effects + Audio Transitions ────────────────────
    EffectTree* audioTree = makeTree();
    QWidget* audioPane = makePane(audioTree);

    auto* audioFx = addFolder(audioTree, nullptr, tr("Audio Effects"));
    addEffectItem(audioFx, tr("EQ Express"), QStringLiteral("pierrot_audio_eq"),
                  tr("Equalizador de 3 bandas (graves/médios/agudos)"));
    addEffectItem(audioFx, tr("Reverb EX"), QStringLiteral("pierrot_audio_reverb"),
                  tr("Reverb simples (Schroeder) no áudio do clipe"));
    addEffectItem(audioFx, tr("Reverb LS"), QStringLiteral("pierrot_audio_ls"),
                  tr("Plate própria do Pierrot: mix + tamanho da sala "
                     "(coexiste com o Reverb EX)"));
    addEffectItem(audioFx, tr("Pitch Shift"), QStringLiteral("pierrot_audio_pitch"),
                  tr("Muda o tom sem mudar a duração (±12 semitons)"));

    auto* audioTr = addFolder(audioTree, nullptr, tr("Audio Transitions"));
    addEffectItem(audioTr, tr("Constant Power"), QStringLiteral("trans:constantpower"),
                  tr("Crossfade de áudio quando há sobreposição na mesma faixa"));

    m_tabs->addTab(audioPane, tr("Áudio"));

    // ── Aba Texto: Text / Animation ─────────────────────────────────────
    EffectTree* textTree = makeTree();
    QWidget* textPane = makePane(textTree);
    auto* text = addFolder(textTree, nullptr, tr("Text / Animation"));
    addEffectItem(text, tr("Criar clipe de texto"), QStringLiteral("text:create"),
                  tr("Insere um clipe de texto no playhead"));
    addEffectItem(text, tr("Abrir editor de texto"), QStringLiteral("text:edit"),
                  tr("Abre o editor do clipe de texto selecionado"));
    addEffectItem(text, tr("Fade In (texto)"), QStringLiteral("text:fadeIn"),
                  tr("fadeIn no clipe selecionado"));
    addEffectItem(text, tr("Fade Out (texto)"), QStringLiteral("text:fadeOut"),
                  tr("fadeOut no clipe selecionado"));
    m_tabs->addTab(textPane, tr("Texto"));

    // ── Aba Plugins: frei0r + OFX ───────────────────────────────────────
    EffectTree* plugTree = makeTree();
    QWidget* plugPane = makePane(plugTree);

    auto* f0r = addFolder(plugTree, nullptr,
                          m_frei0rPlugins.isEmpty()
                              ? tr("frei0r (nenhum instalado)")
                              : tr("frei0r — plugins (%1)").arg(m_frei0rPlugins.size()));
    f0r->setToolTip(0, tr("Plugins frei0r (Kdenlive/Shotcut/MLT). Instale com o "
                          "pacote frei0r-plugins ou defina PIERROT_FREI0R_PATH."));
    if (m_frei0rPlugins.isEmpty()) {
        auto* none = new QTreeWidgetItem(f0r);
        none->setText(0, tr("(instale frei0r-plugins)"));
        none->setFlags(none->flags() & ~Qt::ItemIsSelectable);
        none->setForeground(0, QColor(120, 120, 120));
        none->setToolTip(0, tr("Debian/Ubuntu: pacote frei0r-plugins; "
                               "ou PIERROT_FREI0R_PATH=/pasta/com/.so"));
    } else {
        for (const Frei0rPluginInfo& p : m_frei0rPlugins) {
            if (!p.isFilter) continue;
            addEffectItem(f0r, p.label.isEmpty() ? p.name : p.label,
                          QStringLiteral("frei0r:") + p.name,
                          p.description.isEmpty() ? p.name : p.description,
                          QStringLiteral("frei0r"));
        }
    }

    auto* third = addFolder(plugTree, nullptr,
                            m_ofxPlugins.isEmpty()
                                ? tr("OFX (nenhum instalado)")
                                : tr("OFX — plugins de terceiros (%1)").arg(m_ofxPlugins.size()));
    third->setToolTip(0, tr("Plugins OFX (ex.: DaVinci/Resolve, Sapphire, "
                            "BorisFX) encontrados no sistema."));
    if (m_ofxPlugins.isEmpty()) {
        auto* none = new QTreeWidgetItem(third);
        none->setText(0, tr("(nenhum plugin OFX)"));
        none->setFlags(none->flags() & ~Qt::ItemIsSelectable);
        none->setForeground(0, QColor(120, 120, 120));
    } else {
        for (const OfxPluginInfo& p : m_ofxPlugins) {
            addEffectItem(third, p.name.isEmpty() ? p.id : p.name, p.id,
                          p.description.isEmpty() ? p.id : p.description,
                          QStringLiteral("ofx"));
        }
    }

    m_tabs->addTab(plugPane, tr("Plugins"));

    m_tabs->setCurrentIndex(wasTab >= 0 && wasTab < m_tabs->count() ? wasTab : 0);

    // Reaplica o filtro ativo (o rebuild recriou as árvores sem filtro).
    const QString q = m_searchBox->text().trimmed();
    if (!q.isEmpty()) filterTree(q);

    m_rebuilding = false;
}

// ── Ativação (duplo clique / Enter) ──────────────────────────────────────

void EffectsWidget::onItemActivated() {
    const int idx = m_tabs->currentIndex();
    if (idx < 0 || idx >= m_panes.size()) return;
    auto* item = m_panes[idx].tree->currentItem();
    if (!item) return;
    const QVariant v = item->data(0, Qt::UserRole);
    if (!v.isValid()) return;
    emit effectSelected(v.toString());
}

// ── Sincronia árvore ↔ grade ──────────────────────────────────────────────
// Implementação do contrato descrito no .h: clicar numa PASTA filtra a
// grade; clicar num EFEITO destaca o card sem recolher a categoria; clicar
// num card espelha a seleção na árvore. A busca (filterTree) sobrepõe a
// categoria e é reaplicada no fim do buildTree.
// Guardas: m_syncing quebra o loop árvore↔grade; m_rebuilding cobre os
// widgets velhos (deleteLater) que ainda emitem durante o rebuild.
static void collectEffectIds(QTreeWidgetItem* item, QSet<QString>& ids) {
    const QString id = item->data(0, Qt::UserRole).toString();
    if (!id.isEmpty()) ids.insert(id);
    for (int i = 0; i < item->childCount(); ++i)
        collectEffectIds(item->child(i), ids);
}

void EffectsWidget::syncPaneGrid(int t) {
    if (m_rebuilding || t < 0 || t >= m_panes.size()) return;
    auto* tree = m_panes[t].tree;
    auto* grid = m_panes[t].grid;
    if (!tree || !grid) return;

    QTreeWidgetItem* cur = tree->currentItem();
    // Pasta/seção (tem filhos) → filtra; efeito ou nada → grade inteira.
    QSet<QString> ids;
    const bool filtering = cur && cur->childCount() > 0;
    if (filtering) collectEffectIds(cur, ids);

    // Esconder itens pode mudar o currentRow da grade → guarda o loop.
    const bool was = m_syncing;
    m_syncing = true;
    for (int i = 0; i < grid->count(); ++i) {
        auto* gi = grid->item(i);
        gi->setHidden(filtering
                      && !ids.contains(gi->data(Qt::UserRole).toString()));
    }
    m_syncing = was;
}

void EffectsWidget::syncGridFromTree() {
    syncPaneGrid(m_tabs->currentIndex());
}

void EffectsWidget::onTreeSelectionChanged() {
    if (m_syncing || m_rebuilding) return;
    const int t = m_tabs->currentIndex();
    if (t < 0 || t >= m_panes.size()) return;
    auto* tree = m_panes[t].tree;
    auto* grid = m_panes[t].grid;
    if (!tree || !grid) return;

    QTreeWidgetItem* cur = tree->currentItem();
    const QString id = cur ? cur->data(0, Qt::UserRole).toString() : QString();
    const bool was = m_syncing;
    m_syncing = true;
    // Efeito clicado na árvore → destaca o card correspondente na grade.
    if (!id.isEmpty() && cur->childCount() == 0) {
        for (int i = 0; i < grid->count(); ++i)
            if (grid->item(i)->data(Qt::UserRole).toString() == id) {
                grid->setCurrentRow(i);
                break;
            }
    }
    m_syncing = was;
    syncPaneGrid(t); // pasta → filtra a grade
}

void EffectsWidget::onGridSelectionChanged() {
    if (m_syncing || m_rebuilding) return;
    const int t = m_tabs->currentIndex();
    if (t < 0 || t >= m_panes.size()) return;
    auto* tree = m_panes[t].tree;
    auto* grid = m_panes[t].grid;
    if (!tree || !grid) return;

    auto* gi = grid->currentItem();
    if (!gi) return;
    const QString id = gi->data(Qt::UserRole).toString();
    if (id.isEmpty()) return;
    QTreeWidgetItem* ti = findTreeItemById(tree->invisibleRootItem(), id);
    if (!ti) return;

    // Espelha na árvore SEM recolher a categoria (só seta a seleção).
    const bool was = m_syncing;
    m_syncing = true;
    tree->setCurrentItem(ti);
    m_syncing = was;
}

// ── Busca (filtra todas as abas; pastas ficam se algum filho casa) ───────
//
// Mostra um item se ele casa, se um descendente casa, ou se um ancestral
// casa (ex.: buscar "Blur" mostra a pasta "Blur & Sharpen" inteira).

namespace {
bool applyEffectFilter(QTreeWidgetItem* item, const QString& text, bool ancestorMatch) {
    const bool selfMatch = item->text(0).contains(text, Qt::CaseInsensitive);
    const bool passDown = ancestorMatch || selfMatch;
    bool childMatch = false;
    for (int i = 0; i < item->childCount(); ++i)
        childMatch = applyEffectFilter(item->child(i), text, passDown) || childMatch;
    item->setHidden(!(selfMatch || childMatch || ancestorMatch));
    return selfMatch || childMatch;
}

void setItemVisibleDeep(QTreeWidgetItem* item, bool visible) {
    item->setHidden(!visible);
    for (int i = 0; i < item->childCount(); ++i)
        setItemVisibleDeep(item->child(i), visible);
}
} // namespace

void EffectsWidget::onSearchChanged(const QString& text) {
    filterTree(text.trimmed());
}

void EffectsWidget::filterTree(const QString& text) {
    int firstMatchTab = -1;
    for (int t = 0; t < m_panes.size(); ++t) {
        auto* tree = m_panes[t].tree;
        bool anyVisible = false;
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            QTreeWidgetItem* top = tree->topLevelItem(i);
            if (text.isEmpty()) {
                setItemVisibleDeep(top, true);
                anyVisible = true;
            } else if (applyEffectFilter(top, text, false)) {
                anyVisible = true;
            }
        }
        // Grade (painel direito): esconde itens que não casam.
        if (auto* grid = m_panes[t].grid) {
            for (int i = 0; i < grid->count(); ++i) {
                QListWidgetItem* gi = grid->item(i);
                gi->setHidden(!text.isEmpty()
                    && !gi->text().contains(text, Qt::CaseInsensitive));
            }
        }
        if (!text.isEmpty() && anyVisible) {
            tree->expandAll();
            if (firstMatchTab < 0) firstMatchTab = t;
        }
    }
    if (!text.isEmpty() && firstMatchTab >= 0)
        m_tabs->setCurrentIndex(firstMatchTab);
}

// ── Plugins / seleção ────────────────────────────────────────────────────

void EffectsWidget::setOfxPlugins(const QVector<OfxPluginInfo>& plugins) {
    m_ofxPlugins = plugins;
    buildTree();
}

void EffectsWidget::setFrei0rPlugins(const QVector<Frei0rPluginInfo>& plugins) {
    m_frei0rPlugins = plugins;
    buildTree();
}

void EffectsWidget::setSelectedClip(Clip* clip) {
    m_currentClip = clip;
}
