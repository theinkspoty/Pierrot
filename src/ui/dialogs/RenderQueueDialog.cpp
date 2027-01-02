// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/dialogs/RenderQueueDialog.h"
#include "ui/dialogs/ExportDialog.h"
#include "colombina/export/ExportBake.h"
#include "ui/core/Sfx.h"
#include "colombina/CrashReporter.h"
#include "colombina/export/Capstano.h"
#include "colombina/frei0r/Frei0rPluginManager.h"

#include <QListWidget>
#include <QProgressBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QLabel>
#include <QThread>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QFileInfo>
#include <QFile>
#include <QTimer>
#include <QMessageBox>

#include <atomic>
#include <utility>

namespace {
const char* formatLabel(int fmt) {
    switch (fmt) {
    case ExportSettings::MKV: return "MKV";
    case ExportSettings::WEBM: return "WebM";
    case ExportSettings::GIF: return "GIF";
    case ExportSettings::WAV: return "WAV";
    case ExportSettings::MP3: return "MP3";
    default: return "MP4";
    }
}
} // namespace

// Worker que faz o bake (LAINKA/nativos + OFX — A2) e monta o comando
// ffmpeg (incluindo o pré-render das bandas Mesa) fora da thread da UI.
// O Projeto é recebido por cópia (snapshot) — a leitura fica isolada de
// edições simultâneas na timeline. O `progress` da build é repassado como
// signal; retorna false quando `cancel()` é chamado.
class ExportBuildWorker : public QObject {
    Q_OBJECT
public:
    ExportBuildWorker(Project project, ExportSettings settings,
                      const Frei0rPluginManager* frei0r = nullptr,
                      OfxPluginManager* ofx = nullptr)
        : m_project(std::move(project)), m_settings(std::move(settings)),
          m_frei0rManager(frei0r), m_ofxManager(ofx) {}
public slots:
    void run() {
        // ── A2: bake LAINKA/nativos + OFX antes do buildCommand ──────
        // Sem isto a fila exportava SEM os efeitos (só o ExportDialog
        // fazia o bake) — auditoria OFX, item A2.
        prerender::BakeCallbacks bakeCb;
        bakeCb.progress = [this](const QString& etapa, int cur, int total) {
            if (m_cancel.load()) return false;
            if (total > 0)
                emit progress(qMin(100, cur * 100 / total), etapa);
            return true;
        };
        bakeCb.marco = [this](prerender::BakeMarco m, int n,
                              const QString& det) {
            switch (m) {
            case prerender::BakeMarco::LainkaInicio:
                emit logLine(tr("Pré-renderizando efeitos LAINKA…"));
                break;
            case prerender::BakeMarco::LainkaFim:
                if (n > 0)
                    emit logLine(tr("LAINKA pré-renderizado: %1 clipe(s)")
                                     .arg(n));
                break;
            case prerender::BakeMarco::LainkaErro:
                emit logLine(tr("Erro na pré-renderização LAINKA: %1")
                                 .arg(det));
                emit logLine(tr("Fallback LAINKA via filtros ffmpeg: apenas "
                               "stop motion, jitter e flicker."));
                break;
            case prerender::BakeMarco::OfxInicio:
                emit logLine(tr("Pré-renderizando efeitos OFX…"));
                break;
            case prerender::BakeMarco::OfxFim:
                if (n > 0)
                    emit logLine(tr("OFX pré-renderizado: %1 clipe(s)")
                                     .arg(n));
                break;
            case prerender::BakeMarco::OfxErro:
                emit logLine(tr("Erro na pré-renderização OFX: %1")
                                 .arg(det));
                emit logLine(tr("Os efeitos OFX afetados não entram na "
                               "exportação."));
                break;
            }
        };
        const prerender::BakeResultado bakeRes =
            prerender::bakeExport(m_project, m_settings, m_ofxManager,
                                  bakeCb);
        // ANTES de ready/failed (ordem de sinais da mesma thread): o
        // diálogo guarda os caminhos pra apagar quando o job terminar.
        emit tempReady(bakeRes.tempFiles);
        if (bakeRes.aborted) {
            emit failed(tr("Pré-renderização cancelada."));
            return;
        }

        QString err;
        const QStringList args = ProjectExporter::buildCommand(
            m_project, m_settings, &err,
            [this](int pct) {
                emit progress(pct, QStringLiteral("Mesa"));
                return !m_cancel.load();
            },
            m_frei0rManager);
        if (args.isEmpty())
            emit failed(err.isEmpty() ? QStringLiteral("Falha ao montar o comando.") : err);
        else
            emit ready(args);
    }
    void cancel() { m_cancel.store(true); }
signals:
    void ready(const QStringList& args);
    void failed(const QString& err);
    void progress(int pct, const QString& etapa);
    void logLine(const QString& linha);
    // Temporários do bake (LAINKA/OFX) — limpos pelo diálogo no fim do job.
    void tempReady(const QStringList& files);
private:
    Project m_project;
    ExportSettings m_settings;
    const Frei0rPluginManager* m_frei0rManager = nullptr;
    OfxPluginManager* m_ofxManager = nullptr;
    std::atomic<bool> m_cancel{false};
};

RenderQueueDialog::RenderQueueDialog(Project* project, QWidget* parent)
    : QDialog(parent), m_project(project) {
    setWindowTitle(tr("Fila de Render"));
    setMinimumSize(600, 400);

    m_jobsList = new QListWidget(this);
    m_jobsList->setSelectionMode(QAbstractItemView::SingleSelection);

    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 100);
    m_progress->setValue(0);

    m_log = new QPlainTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setMaximumHeight(140);

    m_addBtn = new QPushButton(tr("Adicionar…"), this);
    m_rmBtn = new QPushButton(tr("Remover"), this);
    m_upBtn = new QPushButton(tr("▲"), this);
    m_dnBtn = new QPushButton(tr("▼"), this);
    m_clearBtn = new QPushButton(tr("Limpar"), this);
    m_startBtn = new QPushButton(tr("Iniciar fila"), this);
    m_cancelBtn = new QPushButton(tr("Cancelar"), this);
    m_cancelBtn->setEnabled(false);

    connect(m_addBtn, &QPushButton::clicked, this, &RenderQueueDialog::addJob);
    connect(m_rmBtn, &QPushButton::clicked, this, &RenderQueueDialog::removeSelected);
    connect(m_clearBtn, &QPushButton::clicked, this, [this]() {
        if ((m_capstano && m_capstano->ocupado()) || m_buildThread) return; // não limpa durante a execução
        m_jobs.clear();
        refreshList();
    });
    connect(m_upBtn, &QPushButton::clicked, this, [this]() { moveSelected(-1); });
    connect(m_dnBtn, &QPushButton::clicked, this, [this]() { moveSelected(1); });
    connect(m_startBtn, &QPushButton::clicked, this, &RenderQueueDialog::startQueue);
    connect(m_cancelBtn, &QPushButton::clicked, this, [this]() {
        if (m_buildWorker)
            m_buildWorker->cancel(); // abate o pré-render das Mesas
        else if (m_capstano && m_capstano->ocupado())
            m_capstano->parar();     // parada controlada do ffmpeg atual
    });

    auto* editBtns = new QHBoxLayout;
    editBtns->addWidget(m_addBtn);
    editBtns->addWidget(m_rmBtn);
    editBtns->addWidget(m_upBtn);
    editBtns->addWidget(m_dnBtn);
    editBtns->addWidget(m_clearBtn);
    editBtns->addStretch();
    editBtns->addWidget(m_cancelBtn);
    editBtns->addWidget(m_startBtn);

    auto* lay = new QVBoxLayout(this);
    lay->addWidget(new QLabel(tr("As exportações rodam em sequência (um ffmpeg por vez)."), this));
    lay->addWidget(m_jobsList, 1);
    lay->addLayout(editBtns);
    lay->addWidget(m_progress);
    lay->addWidget(m_log);
}

RenderQueueDialog::~RenderQueueDialog() {
    finishBuildThread();
    clearJobTempFiles();
    // O Capstano é filho deste objeto e é destruído DEPOIS deste corpo:
    // o dele já mata o ffmpeg (com espera, sem deixar zumbi).
}

void RenderQueueDialog::addJob() {
    ExportSettings s = ExportDialog::askSettings(m_project, this);
    if (s.outputPath.isEmpty()) return; // cancelado
    m_jobs.append(s);
    refreshList();
}

void RenderQueueDialog::refreshList() {
    m_jobsList->blockSignals(true);
    m_jobsList->clear();
    for (int i = 0; i < m_jobs.size(); ++i) {
        const ExportSettings& s = m_jobs[i];
        m_jobsList->addItem(QString("%1  ·  %2 ×%3 @ %4 fps  ·  %5")
                                .arg(QFileInfo(s.outputPath).fileName(),
                                     QString::number(s.width), QString::number(s.height),
                                     QString::number(s.fps),
                                     QString::fromLatin1(formatLabel(s.format))));
    }
    m_jobsList->blockSignals(false);
}

void RenderQueueDialog::removeSelected() {
    if ((m_capstano && m_capstano->ocupado()) || m_buildThread || m_jobs.isEmpty()) return;
    const int row = m_jobsList->currentRow();
    if (row < 0 || row >= m_jobs.size()) return;
    m_jobs.removeAt(row);
    refreshList();
}

void RenderQueueDialog::moveSelected(int dir) {
    if ((m_capstano && m_capstano->ocupado()) || m_buildThread || m_jobs.isEmpty()) return;
    const int row = m_jobsList->currentRow();
    const int to = row + dir;
    if (row < 0 || to < 0 || to >= m_jobs.size()) return;
    m_jobs.swapItemsAt(row, to);
    refreshList();
    m_jobsList->setCurrentRow(to);
}

void RenderQueueDialog::startQueue() {
    if ((m_capstano && m_capstano->ocupado()) || m_buildThread || m_jobs.isEmpty()) return;
    setBusy(true);
    m_current = -1;
    m_progress->setValue(0);
    m_log->clear();
    startNextJob();
}

void RenderQueueDialog::finishBuildThread() {
    if (!m_buildThread) return;
    m_buildThread->quit();
    m_buildThread->wait();
    m_buildThread = nullptr;
    m_buildWorker = nullptr; // deletado via deleteLater quando o thread acaba
}

void RenderQueueDialog::onCommandBuilt(const QStringList& args) {
    finishBuildThread();
    m_progress->setFormat(QString()); // volta ao formato padrão (tempo do ffmpeg)
    m_total = m_projectSnap.duration();
    // Capstano: dono único do ffmpeg. Criado uma vez e reutilizado —
    // um processo por vez, que é o que a fila exige.
    if (!m_capstano) {
        m_capstano = new Capstano(this);
        connect(m_capstano, &Capstano::linha, this, &RenderQueueDialog::log);
        connect(m_capstano, &Capstano::progresso, this,
                [this](int pct, double) { m_progress->setValue(pct); });
        connect(m_capstano, &Capstano::terminou, this,
                &RenderQueueDialog::onJobFinished);
    }
    Capstano::Pedido pedido;
    pedido.args = args;
    pedido.duracaoSeg = m_total;
    if (!m_capstano->iniciar(pedido)) {
        startNextJob(); // iniciar() já registrou o motivo via `linha`
        return;
    }
}

void RenderQueueDialog::onBuildFailed(const QString& err) {
    finishBuildThread();
    clearJobTempFiles();
    log(tr("  Erro: %1").arg(err));
    QTimer::singleShot(0, this, [this]() { startNextJob(); });
}

void RenderQueueDialog::startNextJob() {
    ++m_current;
    if (m_current >= m_jobs.size()) {
        setBusy(false);
        m_progress->setValue(100);
        log(tr("Fila concluída: %1 exportação(ões) finalizada(s).").arg(m_jobs.size()));
        QMessageBox::information(this, tr("Fila de Render"),
                                 tr("Todas as exportações foram concluídas."));
        return;
    }
    const ExportSettings& s = m_jobs[m_current];
    m_progress->setValue(0);
    log(tr("▶ [%1/%2] %3")
            .arg(m_current + 1).arg(m_jobs.size())
            .arg(QFileInfo(s.outputPath).fileName()));

    // Snapshot do projeto para o worker: o pré-render das bandas Mesa é caro
    // em CPU e roda fora da UI; a cópia evita corrida com edições na timeline.
    m_projectSnap = *m_project;
    m_buildThread = new CrashReporter::TrackedThread("export-build", this);
    m_buildWorker = new ExportBuildWorker(m_projectSnap, s, m_frei0rManager,
                                          m_ofxManager);
    m_buildWorker->moveToThread(m_buildThread);
    connect(m_buildThread, &QThread::started, m_buildWorker, &ExportBuildWorker::run);
    connect(m_buildWorker, &ExportBuildWorker::ready,
            this, &RenderQueueDialog::onCommandBuilt);
    connect(m_buildWorker, &ExportBuildWorker::failed,
            this, &RenderQueueDialog::onBuildFailed);
    // Etapa no formato da barra: "Mesa %p%" no build, "LAINKA %p%" e
    // "OFX %p%" durante o bake (A2).
    connect(m_buildWorker, &ExportBuildWorker::progress, this,
            [this](int pct, const QString& etapa) {
                m_progress->setFormat(etapa + QStringLiteral(" %p%"));
                m_progress->setValue(pct);
            });
    connect(m_buildWorker, &ExportBuildWorker::logLine, this,
            &RenderQueueDialog::log);
    connect(m_buildWorker, &ExportBuildWorker::tempReady, this,
            [this](const QStringList& files) { m_jobTempFiles = files; });
    connect(m_buildThread, &QThread::finished, m_buildWorker, &QObject::deleteLater);
    connect(m_buildThread, &QThread::finished, m_buildThread, &QObject::deleteLater);
    m_buildThread->start();
}

// O parse de progresso e o filtro das linhas de status vivem no Capstano
// (dono único do ffmpeg) — aqui só recebemos o fim do job.
void RenderQueueDialog::onJobFinished(int exitCode, bool controlada) {
    clearJobTempFiles(); // .mov do bake: job acabou, pode sair
    if (exitCode == 0) {
        log(tr("  ✓ Concluído."));
        Sfx::playExportDone();
    } else if (controlada) {
        log(tr("  ✗ Interrompido por limite de memória."));
        Sfx::playError();
    } else {
        log(tr("  ✗ Falhou (código %1).").arg(exitCode));
        Sfx::playError();
    }
    QTimer::singleShot(0, this, [this]() { startNextJob(); });
}

void RenderQueueDialog::setBusy(bool busy) {
    m_startBtn->setEnabled(!busy);
    m_addBtn->setEnabled(!busy);
    m_rmBtn->setEnabled(!busy);
    m_clearBtn->setEnabled(!busy);
    m_cancelBtn->setEnabled(busy);
    if (busy) m_jobsList->setEnabled(false);
    else m_jobsList->setEnabled(true);
}

void RenderQueueDialog::log(const QString& line) {
    m_log->appendPlainText(line);
}

// .mov temporários do bake do job atual (LAINKA/OFX) — idem ao
// deleteTempFiles do ExportDialog: sucesso, falha ou fecho da janela.
void RenderQueueDialog::clearJobTempFiles() {
    for (const QString& f : std::as_const(m_jobTempFiles))
        QFile::remove(f);
    m_jobTempFiles.clear();
}

#include "ui/dialogs/RenderQueueDialog.moc"
