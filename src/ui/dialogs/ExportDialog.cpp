// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/dialogs/ExportDialog.h"
#include "ui/dialogs/SettingsDialog.h"
#include "ui/core/Theme.h"
#include "colombina/export/LainkaRenderer.h"
#include "colombina/export/OfxExportRenderer.h"
#include "colombina/export/Capstano.h"
#include "colombina/export/Segmentos.h"
#include "colombina/ofx/OfxPluginManager.h"
#include "colombina/ofx/OfxHost.h"
#include "colombina/frei0r/Frei0rPluginManager.h"

#include <QLineEdit>
#include <QComboBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QGroupBox>
#include <QProgressBar>
#include <QPlainTextEdit>
#include <QDir>
#include <QPushButton>
#include <QLabel>
#include <QFileDialog>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QRegularExpression>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QMessageBox>
#include <QHash>
#include <QStandardPaths>
#include <QCryptographicHash>
#include <QVariantAnimation>
#include <QEasingCurve>
#include <QLocale>

// N de clipes sobrepostos por segmento — §9 do Relatorio-Segmentacao-Plano:
// K=20 medido a 30 fps em tempo real @1080p. A PROFUNDIDADE da cadeia (não
// o relógio) é o custo do render, por isso corta por contagem.
namespace {
constexpr int kMaxClipesPorSegmento = 20;
} // namespace

ExportDialog::ExportDialog(Project* project, QWidget* parent, Mode mode)
    : QDialog(parent), m_project(project), m_mode(mode) {
    setWindowTitle(mode == Configure ? tr("Configurar exportação")
                                     : tr("Exportar vídeo"));
    setMinimumWidth(620);

    // Estilo no padrão do editor (cores sólidas, caixas estilo Premiere).
    setStyleSheet(dialogStyleSheet());

    m_outEdit = new QLineEdit(this);
    m_outEdit->setPlaceholderText(tr("Caminho do arquivo de saída…"));
    auto* browseBtn = new QPushButton(tr("…"), this);
    browseBtn->setFixedWidth(36);
    connect(browseBtn, &QPushButton::clicked, this, &ExportDialog::browseOutput);

    // Pré-preenche o caminho de saída com a pasta padrão de render (quando
    // ativada nas Configurações), usando o nome do projeto como arquivo.
    if (SettingsDialog::exportDefaultDirEnabled()) {
        const QString dir = SettingsDialog::exportDefaultDir();
        if (!dir.isEmpty() && QDir(dir).exists()) {
            QString base = m_project->name.trimmed();
            base.replace(QRegularExpression(QStringLiteral(
                             "[\\\\/:*?\"<>|]")), QStringLiteral("_"));
            if (base.isEmpty()) base = QStringLiteral("export");
            m_outEdit->setText(QDir(dir).filePath(base + QStringLiteral(".mp4")));
        }
    }

    m_resCombo = new QComboBox(this);
    m_resCombo->addItem(tr("Fonte (%1x%2)").arg(project->width).arg(project->height), "source");
    m_resCombo->addItem("3840x2160 (4K)", "3840x2160");
    m_resCombo->addItem("1920x1080 (Full HD)", "1920x1080");
    m_resCombo->addItem("1280x720 (HD)", "1280x720");

    m_fpsCombo = new QComboBox(this);
    for (int f : {24, 25, 30, 50, 60})
        m_fpsCombo->addItem(QString("%1 fps").arg(f), f);
    const int fpsIdx = m_fpsCombo->findData(project->fps);
    if (fpsIdx >= 0) m_fpsCombo->setCurrentIndex(fpsIdx);

    m_formatCombo = new QComboBox(this);
    m_formatCombo->addItem("MP4 (H.264 + AAC)", (int)ExportSettings::MP4);
    m_formatCombo->addItem("MKV (H.264 + AAC)", (int)ExportSettings::MKV);
    m_formatCombo->addItem("WebM (VP9 + Opus)", (int)ExportSettings::WEBM);
    m_formatCombo->addItem("GIF (animação)", (int)ExportSettings::GIF);
    m_formatCombo->addItem(tr("WAV (só áudio, PCM)"), (int)ExportSettings::WAV);
    m_formatCombo->addItem(tr("MP3 (só áudio)"), (int)ExportSettings::MP3);

    m_crfSpin = new QSpinBox(this);
    m_crfSpin->setRange(0, 51);
    m_crfSpin->setValue(18);
    m_crfSpin->setToolTip(tr("CRF (Constant Rate Factor): 0 = sem perda, 51 = pior qualidade.\nValores típicos: 18 (bom), 23 (padrão), 28 (rápido)."));

    m_vbitrateSpin = new QSpinBox(this);
    m_vbitrateSpin->setRange(0, 100000);
    m_vbitrateSpin->setValue(0);
    m_vbitrateSpin->setSuffix(tr(" kbps"));
    m_vbitrateSpin->setSpecialValueText(tr("Auto (CRF)"));
    m_vbitrateSpin->setToolTip(tr("Bitrate de vídeo em kbps.\n0 = usar CRF (recomendado), >0 = bitrate fixo."));

    m_abitrateSpin = new QSpinBox(this);
    m_abitrateSpin->setRange(32, 640);
    m_abitrateSpin->setValue(192);
    m_abitrateSpin->setSingleStep(32);
    m_abitrateSpin->setSuffix(tr(" kbps"));
    m_abitrateSpin->setToolTip(tr("Bitrate do áudio em kbps.\nTípicos: 128k (WebM), 192k (MP4/MKV)."));

    m_transparentCheck = new QCheckBox(tr("Fundo transparente"), this);
    m_transparentCheck->setToolTip(tr("GIF: deixa transparente tudo o que não tem clipe\n"
                                      "por cima (o fundo preto vira alfa 0)."));

    // GIF não tem áudio nem CRF/bitrate. WAV/MP3 são só áudio (sem vídeo/CRF).
    const auto fmtChanged = [this]() {
        const auto fmt = (ExportSettings::Format)m_formatCombo->currentData().toInt();
        const bool gif = fmt == ExportSettings::GIF;
        const bool audioOnly = fmt == ExportSettings::WAV || fmt == ExportSettings::MP3;
        m_crfSpin->setEnabled(!gif && !audioOnly);
        m_vbitrateSpin->setEnabled(!gif && !audioOnly);
        m_abitrateSpin->setEnabled(!gif && (audioOnly ? fmt == ExportSettings::MP3 : true));
        // Fundo transparente só faz sentido para GIF (com alpha).
        m_transparentCheck->setEnabled(gif);
        // Resolução/fps não influenciam export de só áudio.
        m_resCombo->setEnabled(!audioOnly);
        m_fpsCombo->setEnabled(!audioOnly);
    };
    connect(m_formatCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, fmtChanged);
    m_formatCombo->setCurrentIndex(0);
    fmtChanged();

    auto* outRow = new QHBoxLayout;
    outRow->setContentsMargins(0, 0, 0, 0);
    outRow->setSpacing(6);
    outRow->addWidget(m_outEdit, 1);
    outRow->addWidget(browseBtn);

    auto* outForm = new QFormLayout;
    outForm->setContentsMargins(12, 18, 12, 12);
    outForm->setSpacing(8);
    outForm->addRow(tr("Arquivo:"), outRow);
    outForm->addRow(tr("Formato:"), m_formatCombo);
    auto* outBox = new QGroupBox(tr("Saída"), this);
    outBox->setLayout(outForm);

    auto* vidForm = new QFormLayout;
    vidForm->setContentsMargins(12, 18, 12, 12);
    vidForm->setSpacing(8);
    vidForm->addRow(tr("Resolução:"), m_resCombo);
    vidForm->addRow(tr("Quadros/s:"), m_fpsCombo);
    auto* vidBox = new QGroupBox(tr("Vídeo"), this);
    vidBox->setLayout(vidForm);

    auto* qualForm = new QFormLayout;
    qualForm->setContentsMargins(12, 18, 12, 12);
    qualForm->setSpacing(8);
    qualForm->addRow(tr("Qualidade (CRF):"), m_crfSpin);
    qualForm->addRow(tr("Bitrate vídeo:"), m_vbitrateSpin);
    qualForm->addRow(tr("Bitrate áudio:"), m_abitrateSpin);
    qualForm->addRow(tr("Transparência:"), m_transparentCheck);
    auto* qualBox = new QGroupBox(tr("Codificação"), this);
    qualBox->setLayout(qualForm);

    auto* midRow = new QHBoxLayout;
    midRow->setSpacing(10);
    midRow->addWidget(vidBox, 1);
    midRow->addWidget(qualBox, 1);

    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 100);
    m_progress->setValue(0);

    // Barra "viva": o ffmpeg reporta ~1×/s e os saltos direto no value
    // fazem a barra tremer — interpolamos até o alvo (OutCubic,320 ms),
    // que é o detalhe que o usuário fica olhando durante o render.
    m_animBarra = new QVariantAnimation(this);
    m_animBarra->setDuration(320);
    m_animBarra->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_animBarra, &QVariantAnimation::valueChanged, this,
            [this](const QVariant& v) { m_progress->setValue(v.toInt()); });

    m_logEdit = new QPlainTextEdit(this);
    m_logEdit->setReadOnly(true);
    m_logEdit->setMinimumHeight(120);

    m_startBtn = new QPushButton(mode == Configure ? tr("Adicionar à fila")
                                                   : tr("Exportar"), this);
    m_startBtn->setProperty("primary", true);
    auto* cancelBtn = new QPushButton(mode == Configure ? tr("Cancelar")
                                                        : tr("Fechar"), this);
    connect(cancelBtn, &QPushButton::clicked, this, &ExportDialog::requestCancel);
    if (mode == Configure) {
        // Em modo de configuração não renderiza: apenas aceita (a fila de
        // render lê as configurações escolhidas).
        connect(m_startBtn, &QPushButton::clicked, this, &QDialog::accept);
        m_progress->hide();
        m_logEdit->hide();
    } else {
        connect(m_startBtn, &QPushButton::clicked, this, &ExportDialog::startExport);
    }

    // Copia todo o log para a área de transferência (útil para reportar erros).
    auto* copyBtn = new QPushButton(tr("Copiar tudo"), this);
    copyBtn->setToolTip(tr("Copiar todo o log para a área de transferência"));
    connect(copyBtn, &QPushButton::clicked, this, [this]() {
        QApplication::clipboard()->setText(m_logEdit->toPlainText());
    });
    if (mode == Configure) copyBtn->hide();

    auto* btnRow = new QHBoxLayout;
    btnRow->setSpacing(8);
    btnRow->addWidget(copyBtn);
    btnRow->addStretch();
    btnRow->addWidget(cancelBtn);
    btnRow->addWidget(m_startBtn);

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(14, 12, 14, 12);
    lay->setSpacing(10);
    lay->addWidget(outBox);
    lay->addLayout(midRow);
    lay->addWidget(m_progress);
    lay->addWidget(m_logEdit, 1);
    lay->addLayout(btnRow);
}

ExportDialog::~ExportDialog() {
    OfxHostImpl::setAbort(true);
    deleteTempFiles();
    // O Capstano (filho) é destruído depois deste corpo e mata o ffmpeg
    // no próprio destrutor — aqui só registramos que foi cancelamento.
    if (m_capstano && m_capstano->ocupado())
        log(tr("Exportação cancelada pelo encerramento da janela."));
}

void ExportDialog::requestCancel() {
    if (m_mode == Configure) { reject(); return; }
    if (!m_capstano || !m_capstano->ocupado()) {
        OfxHostImpl::setAbort(true);
        reject();
        return;
    }
    const QMessageBox::StandardButton ans = QMessageBox::question(
        this, tr("Cancelar render?"),
        tr("A renderização está em andamento. Deseja cancelar?"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ans == QMessageBox::Yes) {
        m_cancelando = true; // terminou() vai chegar depois: não abre caixa de erro
        m_capstano->parar(); // parada controlada (TERM → KILL)
        deleteTempFiles();
        m_startBtn->setEnabled(true);
        m_rotuloSeg.clear();
        m_velAtual = 0.0;
        atualizarTextoBarra();
        definirProgresso(0, true);
        log(tr("Renderização cancelada pelo usuário."));
        reject();
    }
}

void ExportDialog::browseOutput() {
    QString filter = tr("MP4 (*.mp4)");
    QString ext = "mp4";
    const ExportSettings::Format fmt = (ExportSettings::Format)m_formatCombo->currentData().toInt();
    if (fmt == ExportSettings::MKV) { filter = tr("MKV (*.mkv)"); ext = "mkv"; }
    if (fmt == ExportSettings::WEBM) { filter = tr("WebM (*.webm)"); ext = "webm"; }
    if (fmt == ExportSettings::GIF) { filter = tr("GIF (*.gif)"); ext = "gif"; }
    if (fmt == ExportSettings::WAV) { filter = tr("WAV (*.wav)"); ext = "wav"; }
    if (fmt == ExportSettings::MP3) { filter = tr("MP3 (*.mp3)"); ext = "mp3"; }

    // Abre na pasta padrão de render se o usuário ativou essa opção.
    QString startDir = QDir::homePath();
    if (SettingsDialog::exportDefaultDirEnabled()) {
        const QString d = SettingsDialog::exportDefaultDir();
        if (!d.isEmpty() && QDir(d).exists()) startDir = d;
    }

    const bool audioOnly = fmt == ExportSettings::WAV || fmt == ExportSettings::MP3;
    QString f = QFileDialog::getSaveFileName(
        this, audioOnly ? tr("Salvar áudio") : tr("Salvar vídeo"),
        startDir + "/export." + ext, filter);
    if (f.isEmpty()) return;
    if (!f.endsWith("." + ext)) f += "." + ext;
    m_outEdit->setText(f);
}

ExportSettings ExportDialog::currentSettings() const {
    ExportSettings s;
    s.outputPath = m_outEdit->text().trimmed();
    const QString res = m_resCombo->currentData().toString();
    if (res == "source") {
        s.width = m_project->width;
        s.height = m_project->height;
    } else {
        const QStringList parts = res.split('x');
        s.width = parts.value(0).toInt();
        s.height = parts.value(1).toInt();
    }
    s.fps = m_fpsCombo->currentData().toInt();
    s.format = (ExportSettings::Format)m_formatCombo->currentData().toInt();
    s.crf = m_crfSpin->value();
    s.videoBitrateKbps = m_vbitrateSpin->value();
    s.audioBitrateKbps = m_abitrateSpin->value();
    s.transparentBackground = m_transparentCheck->isChecked();
    return s;
}

ExportSettings ExportDialog::askSettings(Project* project, QWidget* parent) {
    ExportDialog dlg(project, parent, Configure);
    ExportSettings s;
    if (dlg.exec() == QDialog::Accepted)
        s = dlg.currentSettings();
    return s;
}

void ExportDialog::startExport() {
    if (m_mode == Configure) return;
    if (m_capstano && m_capstano->ocupado()) {
        log(tr("Já há uma exportação em andamento."));
        return;
    }

    const ExportSettings s = currentSettings();
    if (s.outputPath.isEmpty()) { log(tr("Informe o caminho de saída.")); return; }

    // Log da renderização criado/limpo ANTES do pré-render: com o clear() lá
    // embaixo, as mensagens de LAINKA/OFX (inclusive erros de pré-render) eram
    // apagadas da caixa de texto e nunca gravadas no arquivo (m_logFile ainda
    // não existia) — o usuário via só o comando ffmpeg sem nenhuma pista.
    m_logEdit->clear();
    m_rotuloSeg.clear(); // texto da barra volta ao "cru" antes de tudo
    m_velAtual = 0.0;
    atualizarTextoBarra();
    // Zera já: entre o fim do pré-render e o primeiro time= do ffmpeg há
    // minutos de bake (Mesa/texto) com a barra parada — sem este reset
    // ela herdaria o100% da exportação anterior.
    definirProgresso(0, true);
    m_logFile = QFileInfo(s.outputPath).dir().filePath(
        QStringLiteral("pierrot-render-%1.log")
            .arg(QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")));
    log(tr("Log da renderização: %1").arg(m_logFile));

    // Trabalha numa CÓPIA do projeto: pré-renderização substitui mediaId dos
    // clipes e cria MediaItems temporários, mas o projeto vivo nunca é tocado.
    // Um crash ou o fechamento da janela durante o export não corrompe o
    // projeto aberto no editor.
    Project work = *m_project;
    m_tempFiles.clear();

    // ── Pré-renderização LAINKA ────────────────────────────────────────
    // Antes de montar o comando ffmpeg, renderiza clipes com LAINKA
    // frame-a-frame para garantir consistência preview↔export.
    // Export de só áudio (WAV/MP3) não precisa — pula o pré-render de vídeo.
    QHash<QString, QString> lainkaRenders; // clipId → arquivo temporário
    if (!s.audioOnly()) {
        bool hasLainka = false;
        for (const Track& t : work.videoTracks)
            for (const Clip& c : t.clips)
                if (c.lainkaEnabled) { hasLainka = true; break; }
        if (hasLainka) {
            log(tr("Pré-renderizando efeitos LAINKA…"));
            m_progress->setRange(0, 0); // indeterminado durante pré-render
            QApplication::processEvents();

            QString lainkaError;
            lainkaRenders = LainkaRenderer::renderAll(work, s.fps,
                [this](int cur, int total) -> bool {
                    if (total > 0)
                        log(tr("LAINKA: frame %1/%2").arg(cur + 1).arg(total));
                    QApplication::processEvents();
                    return true; // sempre prossegue (cancelamento via janela)
                }, &lainkaError);

            m_progress->setRange(0, 100);

            if (!lainkaError.isEmpty()) {
                log(tr("Erro na pré-renderização LAINKA: %1").arg(lainkaError));
                // Continua mesmo assim — o clip afetado (e os demais sem
                // arquivo) sai pelos filtros ffmpeg, que só cobrem stop motion,
                // jitter e flicker: warp, pó, arranhões, onion skin, posterize
                // e gate ficam de fora.
                log(tr("Fallback LAINKA via filtros ffmpeg: apenas stop motion, "
                       "jitter e flicker."));
            }

            if (!lainkaRenders.isEmpty()) {
                log(tr("LAINKA pré-renderizado: %1 clipe(s)").arg(lainkaRenders.size()));

                // Substitui temporariamente os mediaId dos clipes pré-renderizados
                // na cópia (o projeto vivo fica intocado).
                for (Track& t : work.videoTracks)
                    for (Clip& c : t.clips)
                        if (lainkaRenders.contains(c.id)) {
                            // Cria um MediaItem temporário para o arquivo pré-renderizado.
                            const QString tmpPath = lainkaRenders[c.id];
                            MediaItem mi;
                            mi.id = newId();
                            mi.filePath = tmpPath;
                            mi.name = c.name.isEmpty()
                                ? QString("LAINKA_%1").arg(c.id.left(8))
                                : c.name;
                            mi.hasVideo = true;
                            mi.width = work.width;
                            mi.height = work.height;
                            work.media.append(mi);
                            c.mediaId = mi.id;
                            // Desabilita LAINKA no clip para que buildCommand()
                            // NÃO aplique os filtros ffmpeg LAINKA novamente
                            // (o efeito já está baked no arquivo pré-renderizado).
                            c.lainkaEnabled = false;
                            // L6: o bake do TEXTO já contém os glifos
                            // renderizados — sem isText, o buildCommand usa o
                            // caminho de mídia (que lê o .mov pré-renderizado).
                            c.isText = false;
                            // O estilo também precisa morrer aqui: se ele
                            // sobreviver, o bloco de "texto anexado à mídia"
                            // do buildCommand desenha o texto OUTRA VEZ por
                            // cima do bake — réplica visível atrás da fonte
                            // no render (o preview não cai nisso → paridade,
                            // relato do dono em14/12).
                            c.text = TextStyle{};
                            c.textResourceId.clear();
                            // O arquivo pré-renderizado começa do frame correto.
                            c.in = 0.0;
                            m_tempFiles.append(tmpPath);
                        }
            }
        }
    }

    // ── Pré-renderização OFX ─────────────────────────────────────────────
    // Renderiza clipes com efeitos OFX frame-a-frame para garantir
    // consistência preview↔export. Só áudio: pula.
    QHash<QString, QString> ofxRenders; // clipId → arquivo temporário
    if (m_ofxManager && !s.audioOnly()) {
        bool hasOfx = false;
        for (const Track& t : work.videoTracks)
            for (const Clip& c : t.clips)
                if (!c.ofxFx.isEmpty()) {
                    for (const OfxPluginInstance& fx : c.ofxFx)
                        if (fx.enabled) { hasOfx = true; break; }
                    if (hasOfx) break;
                }
        if (hasOfx) {
            log(tr("Pré-renderizando efeitos OFX…"));
            m_progress->setRange(0, 0);
            QApplication::processEvents();
            OfxHostImpl::setAbort(false);

            QString ofxError;
            ofxRenders = OfxExportRenderer::renderAll(work, s.fps, m_ofxManager,
                [this](int cur, int total) -> bool {
                    if (total > 0)
                        log(tr("OFX: frame %1/%2").arg(cur + 1).arg(total));
                    QApplication::processEvents();
                    return !OfxHostImpl::abortRequested();
                }, &ofxError);

            m_progress->setRange(0, 100);

            if (!ofxError.isEmpty()) {
                log(tr("Erro na pré-renderização OFX: %1").arg(ofxError));
                log(tr("Os efeitos OFX afetados não entram na exportação."));
            }

            if (!ofxRenders.isEmpty()) {
                log(tr("OFX pré-renderizado: %1 clipe(s)").arg(ofxRenders.size()));

                // Substitui temporariamente os mediaId dos clipes pré-renderizados.
                for (Track& t : work.videoTracks)
                    for (Clip& c : t.clips)
                        if (ofxRenders.contains(c.id)) {
                            const QString tmpPath = ofxRenders[c.id];
                            MediaItem mi;
                            mi.id = newId();
                            mi.filePath = tmpPath;
                            mi.name = c.name.isEmpty()
                                ? QString("OFX_%1").arg(c.id.left(8))
                                : c.name;
                            mi.hasVideo = true;
                            mi.width = work.width;
                            mi.height = work.height;
                            work.media.append(mi);
                            c.mediaId = mi.id;
                            // Remove efeitos OFX do clipe (já baked no pré-renderizado).
                            c.ofxFx.clear();
                            // L6: o bake do TEXTO já contém os glifos — sem
                            // isText o buildCommand lê o .mov pré-renderizado.
                            c.isText = false;
                            // Mesmo motivo do bloco LAINKA: sem limpar o
                            // estilo, o texto sairia desenhado em cima do bake
                            // (réplica atrás da fonte só no render).
                            c.text = TextStyle{};
                            c.textResourceId.clear();
                            c.in = 0.0;
                            m_tempFiles.append(tmpPath);
                        }
            }
        }
    }

    // Capstano: dono ÚNICO do ffmpeg. Criado uma vez e reutilizado —
    // substitui o QProcess que antes nascia aqui a cada exportação.
    if (!m_capstano) {
        m_capstano = new Capstano(this);
        connect(m_capstano, &Capstano::linha, this, &ExportDialog::log);
        connect(m_capstano, &Capstano::progresso, this,
                [this](int pct, double speed) {
                    m_velAtual = speed;
                    atualizarTextoBarra();
                    definirProgresso(pct); // suave (interpola até pct)
                });
        connect(m_capstano, &Capstano::terminou, this, &ExportDialog::onFinished);
    }

    // ── Segmentação (S3/F3) ────────────────────────────────────────────
    // Só para VÍDEO com concat seguro: áudio puro não tem cadeia de
    // overlay (nada a dividir) e GIF não concatena com -c copy. Uma
    // janela só = caminho único de antes, intacto.
    m_janelas.clear();
    m_segAtual = -1;
    m_concatenando = false;
    const bool segmentavel = !s.audioOnly() && s.format != ExportSettings::GIF;
    if (segmentavel)
        m_janelas = segmentos::cortarPorContagem(work, kMaxClipesPorSegmento);

    if (m_janelas.size() > 1) {
        m_work = work;
        m_settings = s;
        if (!prepararDirSegmentos(s)) {
            log(tr("Erro: não foi possível criar a pasta de segmentos em %1.")
                    .arg(m_dirSegmentos));
            deleteTempFiles();
            return;
        }
        m_segAtual = 0;
        m_startBtn->setEnabled(false);
        log(tr("Exportação dividida em %1 segmentos — cadeia de no máximo "
               "%2 clipes por segmento.")
                .arg(m_janelas.size())
                .arg(kMaxClipesPorSegmento));
        iniciarProximoSegmento();
        return;
    }

    // ── Caminho único (inalterado) ─────────────────────────────────────
    QString err;
    const QStringList args = ProjectExporter::buildCommand(work, s, &err,
                                                           nullptr, m_frei0rManager);
    if (args.isEmpty() && err.isEmpty())
        err = tr("Falha ao montar o comando de exportação.");
    if (!err.isEmpty()) { log(tr("Erro: %1").arg(err)); deleteTempFiles(); return; }

    m_total = work.duration();
    definirProgresso(0, true);

    log(tr("ffmpeg %1").arg(args.join(' ')));
    Capstano::Pedido pedido;
    pedido.args = args;
    pedido.duracaoSeg = m_total;
    if (!m_capstano->iniciar(pedido)) {
        // iniciar() já emite `linha` com o motivo; aqui só limpa o que
        // o pré-render criou (comportamento idêntico ao anterior).
        deleteTempFiles();
        return;
    }
    m_startBtn->setEnabled(false);
    log(tr("Exportando…"));
}

// O parse de progresso e o filtro das linhas de status vivem no Capstano
// (dono único do ffmpeg) — antes estava escrito AQUI e de novo na
// RenderQueueDialog::onReadyRead, idêntico nos dois.
void ExportDialog::onFinished(int exitCode, bool controlada) {
    if (m_cancelando) {
        m_cancelando = false;
        m_segAtual = -1;      // segmentos já gravados ficam (retomada §9)
        m_concatenando = false;
        return; // cancelamento já tratado em requestCancel()
    }

    // ── Fim do concat ──────────────────────────────────────────────────
    if (m_concatenando) {
        m_concatenando = false;
        m_startBtn->setEnabled(true);
        if (exitCode == 0) {
            limparSegmentos(); // a cópia final já tem tudo: cache some
            definirProgresso(100, true);
            log(tr("Exportação concluída com sucesso."));
            QMessageBox::information(this, tr("Exportar"),
                                     tr("Vídeo exportado com sucesso."));
        } else {
            log(tr("Falha ao concatenar os segmentos (código %1). Eles foram "
                   "mantidos — exportar de novo retoma de onde parou.")
                    .arg(exitCode));
            QMessageBox::warning(this, tr("Exportar"),
                                 tr("Falha na concatenação. Veja o log acima."));
        }
        return;
    }

    // ── Fim de um segmento ─────────────────────────────────────────────
    if (m_segAtual >= 0) {
        const int idx = m_segAtual;
        if (exitCode != 0) {
            abortaSegmentos(controlada
                                ? tr("Segmento %1/%2 interrompido por limite de "
                                     "memória.")
                                      .arg(idx + 1).arg(m_janelas.size())
                                : tr("Segmento %1/%2 falhou (código %3).")
                                      .arg(idx + 1).arg(m_janelas.size())
                                      .arg(exitCode));
            return;
        }
        // Gravação ATÔMICA .part → final: existir o arquivo final é a
        // prova de que o segmento terminou (é o que a retomada consulta).
        const QString parte = caminhoSegmento(idx, true);
        const QString final = caminhoSegmento(idx, false);
        QFile::remove(final);
        if (!QFile::rename(parte, final)) {
            abortaSegmentos(tr("Não foi possível gravar o segmento %1 (%2).")
                                .arg(idx + 1).arg(final));
            return;
        }
        log(tr("Segmento %1/%2 concluído.")
                .arg(idx + 1).arg(m_janelas.size()));
        definirProgresso(100); // enche suave antes do próximo resetar
        ++m_segAtual;
        iniciarProximoSegmento(); // pula os prontos ou segue pro concat
        return;
    }

    // ── Caminho único (inalterado) ─────────────────────────────────────
    deleteTempFiles();
    m_startBtn->setEnabled(true);
    if (exitCode == 0) {
        definirProgresso(100);
        log(tr("Exportação concluída com sucesso."));
        QMessageBox::information(this, tr("Exportar"),
                                 tr("Vídeo exportado com sucesso."));
    } else {
        log(controlada
                ? tr("Exportação interrompida por limite de memória (código %1).")
                      .arg(exitCode)
                : tr("Exportação falhou (código %1).").arg(exitCode));
        QMessageBox::warning(this, tr("Exportar"),
                             tr("Falha na exportação. Veja o log acima."));
    }
}

// Barra de progresso: o ffmpeg reporta ~1×/s e aplicar o salto direto no
// value faz a barra "pular" — interpolamos até o alvo (320 ms, OutCubic)
// para a craw ser contínua. Os resets de fronteira (segmento novo, fim,
// falha) são diretos, de propósito: o corte limpo é a informação do estado.
void ExportDialog::definirProgresso(int pct, bool direto) {
    if (!m_animBarra || direto || pct == m_progress->value()) {
        if (m_animBarra) m_animBarra->stop();
        m_progress->setValue(pct);
        return;
    }
    m_animBarra->stop();
    m_animBarra->setStartValue(m_progress->value());
    m_animBarra->setEndValue(pct);
    m_animBarra->start();
}

// Texto da barra: contexto (segmento/concat) + % + velocidade do encode.
// "Segmento 2/5 • 42% • 1,3×" — o usuário lê o estado sem olhar o log.
void ExportDialog::atualizarTextoBarra() {
    QString t;
    if (!m_rotuloSeg.isEmpty()) t += m_rotuloSeg + QStringLiteral("  •  ");
    t += QStringLiteral("%p%");
    if (m_velAtual > 0.0)
        t += QStringLiteral("  •  ")
           + QLocale().toString(m_velAtual, 'f', 1) + QStringLiteral("×");
    m_progress->setFormat(t);
}

// ── Execução por segmentos (S3/F3) ────────────────────────────────────────
// O work/settings pré-renderizados (LAINKA/OFX) vêm do startExport e são
// reutilizados por todos os segmentos — os bakes só morrem no fim.

QString ExportDialog::caminhoSegmento(int i, bool parte) const {
    const QString ext = QFileInfo(m_settings.outputPath).suffix();
    return QDir(m_dirSegmentos).filePath(
        QStringLiteral("seg-%1%2.%3")
            .arg(i, 3, 10, QLatin1Char('0'))
            .arg(parte ? QStringLiteral(".part") : QString())
            .arg(ext));
}

bool ExportDialog::segmentoPronto(int i) const {
    const QFileInfo fi(caminhoSegmento(i, false));
    return fi.exists() && fi.size() > 0;
}

bool ExportDialog::prepararDirSegmentos(const ExportSettings& s) {
    // Pasta por EMPREENDIMENTO: saída + duração + nº de clipes + dimensões
    // + fps + formato — projeto ou settings diferentes nunca reusam
    // segmentos de outra tentativa (evita servir mídia velha na retomada).
    QCryptographicHash h(QCryptographicHash::Md5);
    h.addData(s.outputPath.toUtf8());
    h.addData(QByteArray::number(m_work.duration()));
    int clips = 0;
    for (const Track& t : m_work.videoTracks) clips += t.clips.size();
    for (const Track& t : m_work.audioTracks) clips += t.clips.size();
    h.addData(QByteArray::number(clips));
    h.addData(QByteArray::number(s.width));
    h.addData(QByteArray::number(s.height));
    h.addData(QByteArray::number(s.fps));
    h.addData(QByteArray::number((int)s.format));
    const QString fp = QString::fromLatin1(h.result().toHex().left(12));

    QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty()) base = QDir::homePath() + QStringLiteral("/.cache/Pierrot");
    m_dirSegmentos = QDir(base).filePath(QStringLiteral("segments/") + fp);
    return QDir().mkpath(m_dirSegmentos);
}

void ExportDialog::iniciarProximoSegmento() {
    // Retomada (§9): segmento já gravado é pulado. A gravação é atômica
    // (.part → final), então existir o final = terminado.
    while (m_segAtual < m_janelas.size() && segmentoPronto(m_segAtual)) {
        log(tr("Segmento %1/%2 já gravado — pulado.")
                .arg(m_segAtual + 1).arg(m_janelas.size()));
        ++m_segAtual;
    }
    if (m_segAtual >= m_janelas.size()) {
        concatenar();
        return;
    }

    const int idx = m_segAtual;
    const segmentos::Janela w = m_janelas[idx];
    QFile::remove(caminhoSegmento(idx, true)); // resto de crash anterior

    // Rótulo e reset ANTES do buildCommand: o bake do Mesa deste segmento
    // pode demorar minutos — o usuário precisa ver em qual segmento está
    // (a barra fica em0% com "Segmento i/M" até o ffmpeg reportar time=).
    m_total = w.t1 - w.t0; // barra de progresso vale p/ este segmento
    m_rotuloSeg = tr("Segmento %1/%2").arg(idx + 1).arg(m_janelas.size());
    m_velAtual = 0.0;
    atualizarTextoBarra();
    definirProgresso(0, true); // reset limpo na fronteira do segmento
    log(tr("Segmento %1/%2 (%3 s → %4 s)")
            .arg(idx + 1).arg(m_janelas.size())
            .arg(w.t0, 0, 'f', 2).arg(w.t1, 0, 'f', 2));

    // A janela vira projeto novo — janelar() do F2. O buildCommand não
    // muda: ele deriva gates/trans/delay/bandas do próprio Project.
    const Project sub = segmentos::janelar(m_work, w.t0, w.t1);
    ExportSettings s = m_settings;
    s.outputPath = caminhoSegmento(idx, true);

    QString err;
    const QStringList args = ProjectExporter::buildCommand(sub, s, &err,
                                                           nullptr, m_frei0rManager);
    if (args.isEmpty() && err.isEmpty())
        err = tr("Falha ao montar o comando do segmento.");
    if (!err.isEmpty()) {
        abortaSegmentos(tr("Erro no segmento %1/%2: %3")
                            .arg(idx + 1).arg(m_janelas.size()).arg(err));
        return;
    }

    log(tr("ffmpeg %1").arg(args.join(' ')));
    Capstano::Pedido pedido;
    pedido.args = args;
    pedido.duracaoSeg = m_total;
    if (!m_capstano->iniciar(pedido)) {
        abortaSegmentos(tr("Não foi possível iniciar o ffmpeg no segmento %1.")
                            .arg(idx + 1));
        return;
    }
}

void ExportDialog::concatenar() {
    // Lista com NOMES RELATIVOS: resolvem contra a própria lista.txt
    // (mesma pasta) — sem caminho absoluto, sem escape de aspas.
    const QString lista = QDir(m_dirSegmentos).filePath(QStringLiteral("lista.txt"));
    QFile f(lista);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        abortaSegmentos(tr("Não foi possível criar a lista de segmentos (%1).")
                            .arg(lista));
        return;
    }
    const QString ext = QFileInfo(m_settings.outputPath).suffix();
    for (int i = 0; i < m_janelas.size(); ++i)
        f.write(QStringLiteral("file 'seg-%1.%2'\n")
                    .arg(i, 3, 10, QLatin1Char('0')).arg(ext).toUtf8());
    f.close();

    log(tr("Concatenando %1 segmentos…").arg(m_janelas.size()));
    m_rotuloSeg = tr("Concatenando…");
    m_velAtual = 0.0;
    atualizarTextoBarra();
    const QStringList args = {
        QStringLiteral("-y"),          QStringLiteral("-hide_banner"),
        QStringLiteral("-loglevel"),   QStringLiteral("info"),
        QStringLiteral("-f"),          QStringLiteral("concat"),
        QStringLiteral("-safe"),       QStringLiteral("0"),
        QStringLiteral("-i"),          lista,
        QStringLiteral("-c"),          QStringLiteral("copy"),
        m_settings.outputPath};
    log(tr("ffmpeg %1").arg(args.join(' ')));
    m_concatenando = true;
    Capstano::Pedido pedido;
    pedido.args = args;
    pedido.duracaoSeg = 0.0; // concat é rápido: sem barra
    if (!m_capstano->iniciar(pedido)) {
        m_concatenando = false;
        m_startBtn->setEnabled(true);
        return; // iniciar() já logou o motivo via `linha`
    }
}

void ExportDialog::abortaSegmentos(const QString& motivo) {
    // Os SEGMENTOS ficam (§9: não perder horas de render) — só os bakes
    // e PNGs vão embora. A nova tentativa reentra pela retomada.
    deleteTempFiles();
    m_segAtual = -1;
    m_startBtn->setEnabled(true);
    m_rotuloSeg.clear();
    m_velAtual = 0.0;
    atualizarTextoBarra();
    definirProgresso(0, true);
    log(motivo);
    log(tr("Segmentos já gravados foram mantidos — exportar de novo "
           "retoma de onde parou."));
    QMessageBox::warning(this, tr("Exportar"), motivo);
}

void ExportDialog::limparSegmentos() {
    if (m_dirSegmentos.isEmpty()) return;
    const QDir d(m_dirSegmentos);
    for (const QFileInfo& fi : d.entryInfoList(QDir::Files))
        QFile::remove(fi.absoluteFilePath());
    QDir().rmdir(m_dirSegmentos); // só some se esvaziou
    m_dirSegmentos.clear();
}

void ExportDialog::log(const QString& line) {
    m_logEdit->appendPlainText(line);
    if (!m_logFile.isEmpty()) {
        QFile f(m_logFile);
        if (f.open(QIODevice::Append | QIODevice::Text)) {
            f.write(line.toUtf8());
            f.write("\n");
        }
    }
}

void ExportDialog::deleteTempFiles() {
    // Remove os arquivos temporários de pré-renderiação (LAINKA/OFX). No
    // sucesso, na falha, no cancelamento e no fecho da janela — nunca
    // deixamos lixo no temp nem criamos media fantasma no projeto vivo.
    for (const QString& path : m_tempFiles)
        QFile::remove(path);
    m_tempFiles.clear();

    // Limpa PNGs temporários de exportações anteriores (texto, geradores,
    // Mesa, velocity) que teriam sido reescritos ou ficariam órfãos.
    const QDir tmp(QDir::tempPath());
    for (const QFileInfo& fi : tmp.entryInfoList(
             {QStringLiteral("pierrot-text-*.png"), QStringLiteral("pierrot-gen-*.png"),
              QStringLiteral("pierrot-mesa-*.png"), QStringLiteral("pierrot-vel-*.png")},
             QDir::Files))
        QFile::remove(fi.absoluteFilePath());
}
