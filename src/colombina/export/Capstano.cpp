// Pierrot — editor de vídeo
// Copyright © 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "Capstano.h"

#include <QFile>
#include <QRegularExpression>
#include <QTimer>

Capstano::Capstano(QObject* parent) : QObject(parent) {
    m_proc.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_proc, &QProcess::readyReadStandardOutput, this, &Capstano::aoLer);
    connect(&m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &Capstano::aoTerminar);

    // Braço de tensão: amostra o VmRSS1x/s. É o sensor que, no FFmpeg,
    // estava ligado na buzina (warning_limit *= 10) em vez do servo.
    m_tique = new QTimer(this);
    m_tique->setInterval(1000);
    connect(m_tique, &QTimer::timeout, this, &Capstano::aoTique);
}

Capstano::~Capstano() {
    if (m_proc.state() != QProcess::NotRunning) {
        m_proc.kill();
        m_proc.waitForFinished(3000);
    }
}

void Capstano::setTetoRssKb(qint64 kb) { m_tetoKb = kb; }

bool Capstano::ocupado() const {
    return m_proc.state() != QProcess::NotRunning;
}

bool Capstano::iniciar(const Pedido& pedido) {
    if (ocupado()) {
        const QString motivo = tr("Já há uma renderização em andamento — nova ignorada.");
        m_log += motivo + QLatin1Char('\n');
        emit linha(motivo);
        return false;
    }
    m_buf.clear();
    m_log.clear();
    m_controlada = false;
    m_duracaoSeg = pedido.duracaoSeg;

    m_proc.start(pedido.binario, pedido.args);
    if (!m_proc.waitForStarted(3000)) {
        // Entra em m_log TAMBÉM: o Unificar mostra ultimoLog() quando o
        // ffmpeg não abre — sem isto a caixa sairia vazia.
        const QString motivo =
            tr("Não foi possível iniciar o ffmpeg. Instale o ffmpeg e tente novamente.")
            + QStringLiteral(" [%1]").arg(m_proc.errorString());
        m_log += motivo + QLatin1Char('\n');
        emit linha(motivo);
        return false;
    }
    m_tique->start();
    return true;
}

void Capstano::parar() {
    if (!ocupado()) return;
    m_controlada = true;
    m_proc.terminate(); // embreagem: pede saída limpa…
    QTimer::singleShot(2000, this, [this] {
        if (m_proc.state() != QProcess::NotRunning)
            m_proc.kill();              // …e se não sair, força. Sempre
    });                                // sai; nunca fica pendurado.
}

void Capstano::aoLer() {
    QByteArray bruto = m_buf;
    bruto += m_proc.readAllStandardOutput();
    m_buf.clear();

    // Guarda um eventual início de linha incompleto para a próxima leitura
    // (o ffmpeg separa o progresso com \r e as linhas normais com \n).
    const int corte = qMax(bruto.lastIndexOf('\n'), bruto.lastIndexOf('\r'));
    if (corte >= 0 && corte + 1 < bruto.size()) {
        m_buf = bruto.mid(corte + 1);
        bruto.truncate(corte + 1);
    }

    const QString texto = QString::fromUtf8(bruto);
    const QStringList partes = texto.split(QRegularExpression(QStringLiteral("[\\r\\n]")),
                                           Qt::SkipEmptyParts);
    for (const QString& ln : partes) {
        if (ln.contains(QStringLiteral("time=")) && ln.contains(QStringLiteral("frame="))) {
            emitirProgresso(ln);
            continue;
        }
        if (ln.trimmed().isEmpty()) continue;
        m_log += ln + QLatin1Char('\n');
        emit linha(ln);
    }
}

void Capstano::emitirProgresso(const QString& linha) {
    static const QRegularExpression re(
        QStringLiteral("time=(\\d+):(\\d+):(\\d+\\.?\\d*)"));
    const QRegularExpressionMatch m = re.match(linha);
    if (!m.hasMatch() || m_duracaoSeg <= 0.0) return;
    const double secs = m.captured(1).toDouble() * 3600.0
                      + m.captured(2).toDouble() * 60.0
                      + m.captured(3).toDouble();
    static const QRegularExpression rs(QStringLiteral("speed=\\s*([0-9.]+)x"));
    const QRegularExpressionMatch ms = rs.match(linha);
    const double speed = ms.hasMatch() ? ms.captured(1).toDouble() : 0.0;
    emit progresso(int(secs / m_duracaoSeg * 100.0), speed);
}

qint64 Capstano::lerRssKb() const {
    const qint64 pid = m_proc.processId();
    if (pid <= 0) return 0;
    QFile f(QStringLiteral("/proc/%1/status").arg(pid));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return 0;
    const QByteArray st = f.readAll();
    const int i = st.indexOf("VmRSS:");
    if (i < 0) return 0;
    const int fim = st.indexOf('\n', i);
    const QByteArray valor = st.mid(i + 6, (fim > i ? fim - i : st.size()) - 6).trimmed();
    return valor.toLongLong(); // já em kB
}

void Capstano::aoTique() {
    const qint64 rss = lerRssKb();
    emit tensao(rss);
    if (m_tetoKb <= 0 || rss <= m_tetoKb) return;

    // Estourou o teto: parada CONTROLADA (a regra3 do princípio 🎛️).
    // Sem isto, o OOM killer mata o processo sem aviso e sem registrar —
    // foi exatamente o que aconteceu em29 GB.
    m_controlada = true;
    m_tique->stop(); // já decidimos parar: para de amostrar e de repetir
    emit linha(tr("Memória do ffmpeg em %1 KB, teto de %2 KB — parada controlada.")
                   .arg(rss).arg(m_tetoKb));
    parar();
}

void Capstano::aoTerminar(int exitCode, QProcess::ExitStatus status) {
    m_tique->stop();
    aoLer(); // drena o que sobrou no buffer
    if (status != QProcess::NormalExit && exitCode == 0)
        exitCode = -1; // morto por sinal não é sucesso
    emit terminou(exitCode, m_controlada);
    m_controlada = false;
}
