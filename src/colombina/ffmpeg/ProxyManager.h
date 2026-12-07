// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

// ProxyManager — gera e gerencia versões leves das mídias (proxies) para o
// preview e thumbs. Vídeos de alta resolução (2K/4K/8K) são transcondificados
// em background para H.264 de baixo bitrate em metade da resolução; o preview
// decodifica o proxy (rápido) enquanto a exportação continua usando o ORIGINAL.
//
// Geração: pipeline GPU completo quando NVENC+scale_cuda (decode+resize+encode
// na placa; proxyHwEncode default true), fallback libx264; processo filho roda
// com prioridade baixa (proxyNice, default 15 via setpriority) para não
// sufocar a UI — mesma disciplina de fila dos editores profissionais.
//
// Local: diretório de cache do sistema (QStandardPaths::CacheLocation).
// Proxies são VÍDEO-apenas (-an); o áudio do preview sempre usa o arquivo
// original (por isso resolveVideo() só é chamado nos pontos de decode de vídeo).

#pragma once

#include <QObject>
#include <QHash>
#include <QSet>
#include <QThread>
#include <QMutex>

class ProxyWorker : public QObject {
    Q_OBJECT
public:
    void process(const QString& srcPath, const QString& proxyPath);
signals:
    void proxyReady(const QString& srcPath, const QString& proxyPath);
    void proxyFailed(const QString& srcPath);
};

class ProxyManager : public QObject {
    Q_OBJECT
public:
    static ProxyManager& instance();
    ~ProxyManager();

    // Limiar de resolução (px de largura) que dispara a geração de proxy.
    static constexpr int kThresholdWidth = 1920;

    // Limiar em uso (Configurações ▸ proxies; env PIERROT_PROXY_MIN_WIDTH
    // sobrescreve na largada). Ao baixar o limiar, os arquivos já marcados
    // como "pequenos" são reavaliados e os novos candidatos entram na fila.
    void setThresholdWidth(int px);
    int thresholdWidth() const;


    // Path a usar para DECODE DE VÍDEO de preview/thumbs: o proxy se existir
    // (e estiver habilitado), senão o original. Determinístico (mesmo src →
    // mesmo proxy), para evitar cache keys inconsistentes.
    QString resolveVideo(const QString& srcPath) const;

    // Programa a geração de proxy para `srcPath` se a mídia for grande e
    // ainda não houver proxy. Não bloqueia; roda em background.
    // A forma com (hasVideo, width) REUSA o resultado do probe que a importação
    // já fez — a variante só com path re-proba (caminho legado, use quando não
    // houver o resultado à mão).
    void probeAndQueue(const QString& srcPath);
    void probeAndQueue(const QString& srcPath, bool hasVideo, int width);

    // Desliga proxies (debug/forçar qualidade cheia no preview).
    void setEnabled(bool on) { m_enabled = on; }
    bool enabled() const { return m_enabled; }

    // Preferência do PROJETO aberto: quando FALSE, o preview decodifica o
    // original (qualidade cheia) e nada é gerado sob demanda. Precisa ser
    // re-sincronizada a cada projeto carregado/criado/trocado (MainWindow).
    // Ao voltar para TRUE, re-enfileira a geração das fontes conhecidas que
    // ainda não têm proxy (os proxies antigos continuam em cache).
    void setProjectUsesProxies(bool on);

    // Há geração em andamento (na fila ou no job ativo)? Usado pelo harness de
    // A/B para só medir depois que os proxies ficaram prontos.
    bool busy() const;

    // Diagnóstico p/ o indicador da statusBar: arquivo em geração AGORA
    // (vazio se ocioso) e nº de falhas desta sessão — a mensagem de conclusão
    // precisa distinguir "todos prontos" de "concluído com falhas".
    QString activeSource() const;
    int failedCount() const;

signals:
    void proxyReady(const QString& srcPath);
    void proxyFailed(const QString& srcPath);
    void busyChanged(bool busy);
    // Progresso da fila: quantos proxies faltam + se há job ativo. A UI usa
    // isto para mostrar "Gerando proxy: N restante(s)…" (a geração de um
    // proxy 4K leva minutos — era a maior importação sem feedback do app).
    void progressChanged(int pending, bool running);
    void startJob(const QString& srcPath, const QString& proxyPath);

public slots:
    void clear();

private slots:
    void onProxyReady(const QString& srcPath, const QString& proxyPath);
    void onProxyFailed(const QString& srcPath);

private:
    ProxyManager();
    QString proxyDir() const;
    QString proxyPathFor(const QString& srcPath) const;
    void loadState();
    void saveState() const;
    void pump();

    QThread* m_thread = nullptr;
    ProxyWorker* m_worker = nullptr;

    QSet<QString> m_pending;  // srcs na fila
    QString m_activeSrc;    // srcs atualmente em processamento
    bool m_running = false;
    bool m_enabled = true;
    // Fontes com vídeo já conhecidas (candidatas ou não) → largura conhecida
    // (0 = desconhecida). Permitem re-enfileirar sem re-probar quando a
    // preferência do projeto liga de novo.
    QHash<QString, int> m_videoSrcs;
    bool m_projectUsesProxies = true;

    // Estado persistido: src → proxy.
    QHash<QString, QString> m_map;
    // Memo de resolveVideo(): srcPath -> caminho a decodificar. Invalida em
    // todo ponto onde m_map muda (ver ProxyManager.cpp).
    mutable QHash<QString, QString> m_resolved;
    QSet<QString> m_failed; // srcs que falharam (não re-tentar por ora)
    QString m_stateFile;

    // Cache de "não é candidato" (largura abaixo do limiar).
    mutable QSet<QString> m_small;
    int m_thresholdWidth = kThresholdWidth;

    // Protege os mapas de estado, lidos de threads de workers (MediaCache).
    mutable QMutex m_mutex;
};
