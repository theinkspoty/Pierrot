// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

// Testes do AudioMixer — costura/de-click no caminho REAL de readData
// (P1 do Relatorio-Estalos-Preview.md: idx negativo no fade-out).
//
// PCM plantado à mão no AudioConformCache (mesmo truque do
// tst_audio_conform): nenhum arquivo real, nenhum FFmpeg rodando.

#include <QtTest>

#include "colombina/ffmpeg/AudioConformCache.h"
#include "ui/audio/AudioMixer.h"

using Chunk = AudioConformCache::Chunk;

namespace {

// Caminho único por teste: o cache é singleton com registo persistente.
int g_seq = 0;
QString uniquePath(const char* tag) {
    return QStringLiteral("/nonexistent/tst_audiomixer_%1_%2.wav")
        .arg(QString::fromLatin1(tag))
        .arg(++g_seq);
}

// Enche [start, start+frames) com base+frame (alto o bastante p/ o fallback
// do de-click: |first| > 8192).
void plant(Chunk* c, qint64 start, qint64 frames, int16_t base) {
    const qint64 need = (start + frames) * AudioConformCache::kChannels;
    if (c->pcm.size() < need) c->pcm.resize((int)need, 0);
    for (qint64 f = start; f < start + frames; ++f) {
        c->pcm[(int)(f * AudioConformCache::kChannels)] = (int16_t)(base + f);
        c->pcm[(int)(f * AudioConformCache::kChannels) + 1] =
            (int16_t)(base + f);
    }
    c->filled.append({start, start + frames});
}

AudioMixer::SourceInfo mkSource(const QString& key, const QString& path,
                                double pos) {
    AudioMixer::SourceInfo s;
    s.key = key;
    s.path = path;
    s.audioStream = 0;
    s.mediaPos = 0.0;
    s.mediaStart = 0.0;
    s.clipPos = pos;
    s.clipDur = 1.0;
    s.speed = 1.0;
    s.vol = 1.0;
    s.pan = 0.0;
    s.trackIndex = 0;
    s.isAudioTrack = true;
    return s;
}

} // namespace

class TestAudioMixer : public QObject {
    Q_OBJECT

private slots:
    void deClickFadeOutNeverWritesBeforeBuffer();
    void playStartAtZeroFadeIn();
    void speedPathNeverSkipsMedia();
};

// P1 (Relatorio-Estalos-Preview.md): o fade-out do de-click usava n=64 sem
// limitar por i0 → idx = (i0-1-k)*2 NEGATIVO quando a costura cai nos
// primeiros64 frames do chunk = escrita antes do buffer (corrupção de heap);
// E a curva era invertida (+cos): mantinha a amostra colada na costura em
// ~97% e zerava a distante (por isso o estalo aparecia com o de-click ligado).
//
// Cenário: clipe A (arquivo X) + clipe B começando na amostra10 do chunk1
// (arquivo diferente — senão o dedupe geométrico do preview descarta a cópia
// por design). Um "chunk de aquecimento" posiciona o playhead em256: assim A
// já está CONTINUANDO no chunk medido (sem fade-in de t=0 — coberto pelo
// teste playStartAtZeroFadeIn) e a costura de B fica em i0=10. B nasce alto
// (25000) sem antecessor no tail → fallback |first| > 8192 → crossfade.
// Com a correção o fade-out usa nf = min(n, i0) =10 e zera a amostra9; com
// o bug ela ficaria ~94% (curva cheia de64) E o idx iria até −106.
void TestAudioMixer::deClickFadeOutNeverWritesBeforeBuffer() {
    auto& cache = AudioConformCache::instance();
    const QString pathA = uniquePath("a");
    const QString pathB = uniquePath("b");
    plant(cache.get(pathA, 0).get(), 0, 600, 20000); // lê [256,512) no chunk1
    plant(cache.get(pathB, 0).get(), 0, 300, 25000);

    AudioMixer mixer;
    const double kFrame = 1.0 / AudioConformCache::kSampleRate;
    const auto sa = mkSource(QStringLiteral("a1"), pathA, 0.0);
    // B começa10 frames DEPOIS do início do chunk1 (256+10).
    const auto sb =
        mkSource(QStringLiteral("b1"), pathB, (256 + 10) * kFrame);
    mixer.updateSources({sa, sb}, true);

    constexpr int kFrames = 256;
    QVector<int16_t> out(kFrames * AudioConformCache::kChannels, 0);
    const qint64 want = out.size() * (qint64)sizeof(int16_t);
    // Chunk de aquecimento (pos =0..255): só para ancorar m_outFrame em256.
    QCOMPARE(mixer.readData(reinterpret_cast<char*>(out.data()), want), want);
    out.fill(0);
    const qint64 got =
        mixer.readData(reinterpret_cast<char*>(out.data()), want);
    QCOMPARE(got, want);

    // Última amostra ANTES da costura: o fade-out (nf=10) zera nela.
    // (Com o bug: curva de64 → ~94% de 20009 ≈ 18800 → este assert falha.)
    QVERIFY2(qAbs((int)out[9 * 2]) <= 50,
             qPrintable(QStringLiteral("amostra9 não zerada (fade-out com curva "
                                       "errada/idx): %1")
                            .arg(out[9 * 2])));
    // Primeira amostra: curva começa ~0.975 → quase cheia.
    QVERIFY2(qAbs((int)out[0 * 2]) >= 18000,
             qPrintable(QStringLiteral("amostra0 estranha: %1").arg(out[0 * 2])));
    // Ainda na costura: A (20000+) continua somando + B com fade-in quase0.
    QVERIFY2(qAbs((int)out[10 * 2]) >= 19000,
             qPrintable(QStringLiteral("frame10 sem A+B: %1").arg(out[10 * 2])));
}

// P2 (Relatorio-Estalos-Preview.md): em t=0 o headSeam era bloqueado pelo
// `srcOutStart > 0` → começo de play SEM fade-in = estalo no play (o sintoma
// do play rápido). Com o fix o primeiro frame nasce com a curva de fade-in
// (~0) e está cheio ao fim das64 amostras (1,3 ms).
void TestAudioMixer::playStartAtZeroFadeIn() {
    auto& cache = AudioConformCache::instance();
    const QString path = uniquePath("z");
    plant(cache.get(path, 0).get(), 0, 300, 20000);

    AudioMixer mixer;
    const auto s = mkSource(QStringLiteral("z1"), path, 0.0);
    mixer.updateSources({s}, true);

    constexpr int kFrames = 256;
    QVector<int16_t> out(kFrames * AudioConformCache::kChannels, 0);
    const qint64 want = out.size() * (qint64)sizeof(int16_t);
    QCOMPARE(mixer.readData(reinterpret_cast<char*>(out.data()), want), want);

    // Sem o fix: out[0] saía CHEIO (20000) — degrau direto do silêncio.
    QVERIFY2(qAbs((int)out[0]) <= 500,
             qPrintable(QStringLiteral("play em t=0 sem fade-in: %1")
                            .arg(out[0])));
    // Ao fim do fade (64 amostras) o sinal está cheio.
    QVERIFY2(qAbs((int)out[63 * 2]) >= 18000,
             qPrintable(QStringLiteral("fade-in não completou: %1")
                            .arg(out[63 * 2])));
}

// P1 (auditoria de speed — engasgo em slow/fast motion): o ramo speed≠1
// IGNORAVA o retorno do conform e avançava readFrame inteiro → a mídia
// entre "avail" e o pedido era pulada PERMANENTEMENTE (silêncio no meio +
// trecho perdido, nunca retentado). Contrato corrigido = mesmo do caminho
// speed==1: espera, não avança sobre o vazio (conteúdo atrasado, nunca
// pulado).
//
// Cenário: speed=2, conform "frio" com só150 frames plantados; chunk0
// (256 de saída) precisa de512 de mídia → só150 chegam. Com o fix o
// ponteiro para em150; depois de plantar o resto, o chunk1 começa no
// mídia150 (valor≈20150). Com o bug o ponteiro ia p/512 → chunk1 começaria
// em512 (≈20512) e [150,512) jamais tocaria.
void TestAudioMixer::speedPathNeverSkipsMedia() {
    auto& cache = AudioConformCache::instance();
    const QString path = uniquePath("sp");
    Chunk* ch = cache.get(path, 0).get();
    plant(ch, 0, 150, 20000); // conform frio: só150 frames disponíveis

    AudioMixer mixer;
    auto s = mkSource(QStringLiteral("s1"), path, 0.0);
    s.speed = 2.0;
    s.clipDur = 4.0; //2 chunks de saída cabem na janela
    mixer.updateSources({s}, true);

    constexpr int kFrames = 256;
    QVector<int16_t> out(kFrames * AudioConformCache::kChannels, 0);
    const qint64 want = out.size() * (qint64)sizeof(int16_t);
    // Chunk0: pede512 de mídia, recebe150.
    QCOMPARE(mixer.readData(reinterpret_cast<char*>(out.data()), want), want);

    // "Worker chegou": o resto da mídia agora existe.
    plant(ch, 150, 2000, 20000);

    out.fill(0);
    QCOMPARE(mixer.readData(reinterpret_cast<char*>(out.data()), want), want);

    // Fix: chunk1 parte da mídia150 → p[0] = 20150.
    // Bug: chunk1 partiria da mídia512 → p[0] = 20512 (miudinho perdido).
    const int v = qAbs((int)out[0]);
    QVERIFY2(v >= 20100 && v <= 20250,
             qPrintable(QStringLiteral("chunk1 = valor %1 (esperado ≈20150 = "
                                       "mídia150; bug = 20512 = mídia512)")
                            .arg(v)));
}

QTEST_APPLESS_MAIN(TestAudioMixer)
#include "tst_audiomixer.moc"
