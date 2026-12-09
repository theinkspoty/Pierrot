// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/timeline/TimelineWidget.h"
#include "colombina/models/Project.h"
#include "ui/dialogs/SettingsDialog.h"
#include "colombina/ffmpeg/MediaCache.h"
#include "colombina/generators.h"
#include "ui/timeline/TlLog.h"
#include "ui/core/Theme.h"

#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QStyleOptionRubberBand>
#include <QRubberBand>
#include <QStyle>
#include <QFileInfo>
#include <QtMath>
#include <QElapsedTimer>
#include <QFont>
#include <QMenu>
#include <QAction>

#include <algorithm>
#include <cmath>

#include "ui/timeline/TimelinePaintPriv.h"

// True se o clipe de VÍDEO tem algum efeito ativo (badge FX no canto).
// Espelha os campos que o Express e o dock de efeitos conseguem ligar.
static bool hasVideoFx(const Clip& c) {
    return !c.ofxFx.isEmpty() || !c.frei0rFx.isEmpty()
        || !c.fromFxTrack.isEmpty() || c.lainkaEnabled || c.motionEnabled
        || c.grayscale || c.chromaKey || c.psxEnabled || c.filmGrain
        || c.hasMask() || c.hasColorGrade()
        || std::fabs(c.brightness) > 1e-3
        || std::fabs(c.contrast - 1.0) > 1e-3
        || std::fabs(c.saturation - 1.0) > 1e-3
        || c.blur > 1e-3;
}

void TimelineWidget::drawClip(QPainter& p, const QRect& r, const Clip& c,
                              const Track& tr, int trackIndex, bool audio) {
    if (r.width() <= 0 || r.height() <= 0) return;
    // ── Fatia visível (fix do SIGABRT de zoom, 2026-12-07) ─────────────────
    // r = dur × pps é o clipe INTEIRO em pixels; num clipe longo com zoom ele
    // chega a 144.928 px (registrador 0x23620 no crash) e pagávamos por isso a
    // cada repaint: pixmap de 23 MB, onda com 145k colunas e um path de 290k
    // vértices que abortava o QRasterPaintEngine::fill. Só a fatia que cabe
    // na viewport vira pixmap/loop/path; formas e fórmula de tempo continuam
    // no retângulo cheio (coordenada lógica via translate no painter da fatia).
    const QRect clipX = p.clipBoundingRect().toAlignedRect();
    const int vx0 = qMax(r.left(), clipX.left());
    const int vx1 = qMin(r.right(), clipX.right());
    if (vx1 < vx0) return; // inteiramente fora da viewport
    const QRect win(vx0, r.top(), vx1 - vx0 + 1, r.height());
    const bool sliced = (vx0 != r.left() || vx1 != r.right());
    const bool sel = isSelected(c.id);
    const bool sel2 = !sel && isSecondarySelected(c.id);
    const bool hover = (c.id == m_hoverClipId);
    const QColor tint = trackColorAt(tr, trackIndex);
    const MediaItem* mi = m_project ? m_project->findMedia(c.mediaId) : nullptr;
    const QString path = mi ? mi->filePath : QString();
    // ── Block view (estilo Vegas — pedido2026-12-09: "fica só uns blocos
    // coloridos, isso é bem bonito"): faixa minimizada (altura <24) ou clipe
    // estreito demais (<48px) → sem miniatura ilegível; o corpo vira um
    // BLOCO na cor da faixa. Texto/gerador/3D mantêm o próprio desenho.
    const bool blockView = !audio && !c.isText && mi && !mi->isSolid
                           && !mi->isMesh && !path.isEmpty()
                           && (r.height() < 24 || r.width() < 48);
    QColor fill;
    QColor border;
    if (audio) {
        // Clipe de áudio estilo Vegas (docs/ref/vegas23): corpo no tom
        // escuro da cor da faixa (mesma tomada do fundo do waveform) e
        // seleção com a borda dourada do tema (clipBorderSelect).
        fill = audioSolidColor(tr, trackIndex, 0.275);
        border = sel ? themeColors().clipBorderSelect
                     : sel2 ? themeColors().clipBorderSecondary
                            : audioSolidColor(tr, trackIndex, 0.34);
    } else {
        // Premiere: clipe selecionado mantém a mesma cor do corpo (um pouco
        // mais clara) e ganha BORDA BRANCA — sem mudança de matiz.
        // Clipe na faixa de efeitos: corpo na cor AZUL da faixa, para diferir
        // visualmente (mas renderiza a própria mídia normalmente — o efeito da
        // faixa é copiado para os efeitos do clipe ao entrar na faixa).
        if (tr.fxTrack) {
            fill = sel ? tint.lighter(128) : tint;
            border = sel ? themeColors().clipBorderSelect
                         : sel2 ? themeColors().clipBorderSecondary
                                : tint.lighter(140);
        } else {
            // Corpo SEMPRE na cor da faixa (estilo Vegas — pedido2026-12-09:
            // "clips sem thumb ficam escuros, deveriam ser cores sólidas").
            // Com miniatura ela cobre o corpo (zero mudança visual); SEM
            // miniatura (thumb desligado, carregando ou clipe estreito) o
            // clipe vira um bloco colorido vivo — tom mais claro que o do
            // áudio (0.275) pra deixar a onda destacar, como no Vegas.
            const QColor blockC = audioSolidColor(tr, trackIndex, 0.52);
            fill = sel ? blockC.lighter(115) : blockC;
            border = sel ? themeColors().clipBorderSelect
                         : sel2 ? themeColors().clipBorderSecondary
                                : blockC.lighter(135);
        }
    }
    // Seleção usa a borda dourada do tema (Vegas); o hover só destaca
    // quem não está selecionado.
    QColor penColor = (!sel && hover) ? themeColors().accent : border;
    const qreal penW = sel ? 2.0 : hover ? 1.6 : (sel2 ? 1.5 : 1.0);
    p.setPen(QPen(penColor, penW));
    p.setBrush(fill);
    p.drawRoundedRect(r, 2, 2);

    const ClipVisKey key{c.id, r.width(), r.height(), m_clipEpoch,
                         tint.rgba(), (float)c.in, (float)c.dur,
                         sliced ? r.left() : 0, sliced ? win.left() : 0,
                         sliced ? win.width() : 0};
    QPixmap content = m_clipPix.value(key);
    if (content.isNull() || content.size() != win.size()) {
        content = QPixmap(win.size());
        content.fill(Qt::transparent);
        QPainter cp(&content);
        // Coordenada lógica = retângulo cheio do clipe: todo o desenho abaixo
        // mantém o mapeamento de tempo/formas integral (t = f(x) usa o r cheio)
        // e o dispositivo — que é a fatia — corta o que não aparece.
        cp.translate(-win.left(), -win.top());
        if (audio)
            drawAudioWaveform(cp, r, c, path, tint);
        else if (c.isText)
            drawTextClipBody(cp, r, c);
        else if (mi && mi->isMesh) {
            // Clipe 3D (.obj): corpo sólido + rótulo (sem thumbs de vídeo).
            cp.fillRect(r, QColor(50, 70, 100));
            cp.setPen(QColor(140, 180, 220));
            cp.setFont(QFont(cp.font().family(), 8, QFont::Bold));
            cp.drawText(r.adjusted(4, 4, -4, -4),
                        Qt::AlignLeft | Qt::AlignTop,
                        QStringLiteral("3D"));
        } else if (mi && mi->isSolid) {
            // Mídia gerada (gerador estilo Vegas): desenha o padrão real
            // (cor, gradiente, checkerboard ou ruído) no corpo do clipe.
            // Gerado só para a fatia visível — o tamanho cheio de um gerador
            // em clipe longo era outro O(largura) por repaint. Cor sólida (o
            // caso comum) é uniforme; gradiente/noise ancoram na fatia.
            const QImage gen = generatorFrame(*mi, win.width(), win.height());
            cp.drawImage(win, gen);
        } else if (!blockView)
            drawVideoThumbs(cp, r, c, path);
        // Alça de opacidade: sempre no Envelope; fora dele, só quando a
        // opacidade difere de 100% (feedback de estado sem ruído).
        if (!audio && (m_tool == ToolEnvelope
                       || std::fabs(c.opacity - 1.0) > 1e-4))
            drawOpacityHandle(cp, r, c);
        // Banda de velocidade removida do clip body (atrapalhava o arraste).
        // Edição de velocidade fica no dock Velocidade / menu do clipe.
        drawFadeCorners(cp, r, c);
        if (m_tool == ToolEnvelope && (m_showVolLines || !audio))
            drawEnvelope(cp, r, c, audio);
        const qint64 bytes = (qint64)content.width() * content.height()
                             * (content.depth() / 8);
        if (m_clipBytes + bytes > 96LL * 1024 * 1024) {
            m_clipPix.clear();
            m_clipBytes = 0;
        }
        m_clipBytes += bytes;
        m_clipPix.insert(key, content);
    }
    p.drawPixmap(win.topLeft(), content);

    if (m_tool != ToolEnvelope)
        drawKeyframeDiamonds(p, r, c, audio);

    QString label = c.name.isEmpty() ? tr.name : c.name;

    // ── Badges de estado (FX/MC/velocidade) ─────────────────────────────
    // Substituem os sufixos de texto no label ("· FX", "· MC 1/2" ...) que
    // poluíam o nome. Cada badge é uma caixinha compacta com sigla curta,
    // na base direita do clipe (como o "fx ..." do Vegas, ref01).
    struct Badge { QString text; QColor fg; };
    QVector<Badge> badges;
    {
        const bool fx = audio ? c.hasAudioFx() : hasVideoFx(c);
        if (fx) badges.append({QStringLiteral("FX"), QColor(255, 179, 64)});
        if (mi && mi->isMesh)
            badges.append({QStringLiteral("3D"), QColor(140, 190, 255)});
        if (c.hasMulticam()) {
            // Ângulo ativo no playhead (ou no início do clipe, se fora).
            const double rel = std::max(0.0, m_playhead - c.pos);
            const int ang = (m_playhead >= c.pos && m_playhead < c.pos + c.dur)
                                ? c.angleAt(rel) : c.angleAt(0.0);
            badges.append({QString("MC %1/%2").arg(ang + 1)
                                              .arg(c.multicamSources.size()),
                           QColor(140, 190, 255)});
        }
        if (std::fabs(c.speed - 1.0) > 1e-4)
            badges.append({QString("%1×").arg(c.speed, 0, 'g', 3),
                           QColor(160, 230, 160)});
    }

    QFont f = p.font();
    f.setPointSizeF(8.5);
    p.setFont(f);
    QFontMetrics fm(f);

    // Largura reservada p/ badges — o label elide antes de invadir.
    QFont bf = f;
    bf.setPointSizeF(7.0);
    bf.setBold(true);
    QFontMetrics bfm(bf);
    const bool drawBadges = !badges.isEmpty() && r.width() >= 56
                            && r.height() >= 18;

    // Badges desenhados da direita para a esquerda na linha `by`.
    const auto drawBadgeRow = [&](int by) {
        p.setFont(bf);
        int bx = r.right() - 4;
        const int bh = 13;
        for (int i = badges.size() - 1; i >= 0; --i) {
            const int tw = bfm.horizontalAdvance(badges[i].text);
            const int bw = tw + 8;
            bx -= bw;
            if (bx < r.left() + 4) break; // sem espaço: pula os restantes
            const QRect br(bx, by, bw, bh);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 150));
            p.drawRoundedRect(br, 3, 3);
            p.setPen(QPen(QColor(255, 255, 255, 70), 1));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(br, 3, 3);
            p.setPen(badges[i].fg);
            p.drawText(br, Qt::AlignCenter, badges[i].text);
            bx -= 2;
        }
        p.setFont(f);
    };

    // Sem barra de nome (paridade Vegas, docs/ref/vegas23 — vídeo e áudio):
    // as thumbs/waveform ocupam o clipe inteiro até a borda superior; o
    // nome aparece só no hover; os badges vão para a base direita.
    if (hover && c.id != m_hoverCornerClip && !label.isEmpty()
        && r.width() >= 44 && r.height() >= 16) {
        label = fm.elidedText(label, Qt::ElideRight, r.width() - 14);
        const int tw = fm.horizontalAdvance(label) + 10;
        const QRect nb(r.left() + 3, r.top() + 2,
                       qMin(tw, r.width() - 6), fm.height() + 3);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 145));
        p.drawRoundedRect(nb, 3, 3);
        p.setPen(QColor(0xEA, 0xEA, 0xEA));
        p.drawText(nb, Qt::AlignCenter, label);
    }
    if (drawBadges)
        drawBadgeRow(r.bottom() - 3 - 13);

    // Barra de opacidade: só com a ferramenta Envelope (fora dela é ruído
    // permanente no clipe — o Vegas só mostra envelopes quando pedidos).
    if (!audio && m_tool == ToolEnvelope) {
        QRect obar(r.left() + 5, r.top() + 4, std::max(1, r.width() - 10), 3);
        const int w = (int)(obar.width() * c.opacity);
        p.fillRect(obar, QColor(0, 0, 0, 110));
        p.fillRect(QRect(obar.x(), obar.y(), w, obar.height()), QColor(255, 255, 255, 190));
    }

    if (c.id == m_hoverCornerClip && m_hoverCornerSide != 0) {
        const int s = 17;
        QPainterPath tab;
        if (m_hoverCornerSide < 0) {
            tab.moveTo(r.left() + 1, r.top() + 1);
            tab.lineTo(r.left() + 1, r.top() + s);
            tab.lineTo(r.left() + s, r.top() + 1);
        } else {
            tab.moveTo(r.right() - 1, r.top() + 1);
            tab.lineTo(r.right() - 1, r.top() + s);
            tab.lineTo(r.right() - s, r.top() + 1);
        }
        tab.closeSubpath();
        p.setPen(QPen(QColor(255, 255, 255), 2));
        p.setBrush(QColor(255, 220, 130, 240));
        p.drawPath(tab);
    }

    // Chip de range (in–out do clipe) agora é desenhado só no hover, em
    // renderOverlays — o rodapé fica limpo fora do mouse em cima, como Vegas.
}

void TimelineWidget::drawTextClipBody(QPainter& p, const QRect& r, const Clip& c) {
    const TextStyle& st = *m_project->textStyleFor(c);
    QFont f = p.font();
    f.setPointSizeF(9.5);
    f.setBold(true);
    p.setFont(f);
    p.setPen(st.textColor);
    p.drawText(r.adjusted(5, 3, -5, -3), Qt::AlignLeft | Qt::AlignTop, tr("T"));
    f.setPointSizeF(8.5);
    f.setBold(false);
    p.setFont(f);
    p.setPen(themeColors().clipText);
    QString txt = st.text.simplified();
    if (txt.isEmpty()) txt = tr("(texto vazio)");
    const QFontMetrics fm(f);
    txt = fm.elidedText(txt, Qt::ElideRight, std::max(10, r.width() - 16));
    p.drawText(QRect(r.left() + 4, r.top() + 18, std::max(10, r.width() - 8),
                     std::max(10, r.height() - 22)),
               Qt::AlignLeft | Qt::AlignTop, txt);
}


void TimelineWidget::drawAudioWaveform(QPainter& p, const QRect& r, const Clip& c,
                                       const QString& path, const QColor& tint) {
    if (path.isEmpty() || r.width() < 2) return;
    // ── Fatia paga pelo dispositivo (fix do SIGABRT de zoom 2026-12-07) ─────
    // r é o clipe INTEIRO em pixels (dur × pps chega a 145k px); loop de
    // colunas, sort de picos e o path do fill ficam limitados ao que aparece
    // — antes o path de 290k vértices abortava o QRasterPaintEngine::fill.
    // x0/x1 (fórmula de tempo) continuam inteiros. Sem clip explícito no
    // painter (é o da fatia), mede pela borda do dispositivo em coord. lógica.
    const QRect devLog = p.worldTransform().inverted().mapRect(
        QRect(0, 0, p.device()->width(), p.device()->height()));
    const int wx0 = qMax(r.left(), devLog.left() - 2);
    const int wx1 = qMin(r.right(), devLog.right() + 2);
    if (wx1 < wx0) return;
    const QRect wr(wx0, r.top(), wx1 - wx0 + 1, r.height());
    const qreal hue = tint.hslHueF() < 0.0 ? 0.58 : tint.hslHueF();
    const qreal sat = tint.hslSaturationF() > 0.0 ? tint.hslSaturationF() : 0.7;
    // Paleta Vegas (docs/ref/vegas23): corpo no tom ESCURO da cor da faixa
    // (verde #28643c) e waveform no tom CLARO do mesmo matiz (#50c878).
    // Chapado — Vegas não usa gradiente nem sombra no corpo do evento.
    const QColor bodyC = QColor::fromHslF(hue, sat, 0.275);
    const QColor waveC = QColor::fromHslF(hue, qMin(0.95, sat + 0.10), 0.55);

    MediaCache& cache = MediaCache::instance();
    if (!cache.hasPeaks(path, c.audioStreamIndex)) {
        cache.requestPeaks(path, c.audioStreamIndex);
        p.fillRect(wr, bodyC);
        // onda provisória (placeholder enquanto carrega peaks)
        p.setPen(QPen(waveC, 1.0));
        p.drawLine(wx0, r.center().y(), wx1, r.center().y());
        return;
    }

    const FFmpegAudioPeaks& pk = cache.peaks(path, c.audioStreamIndex);
    const int bps = pk.bucketsPerSecond > 0 ? pk.bucketsPerSecond : 1;
    const int x0 = r.left();
    const int x1 = r.right();
    const double dur = c.dur;
    const int midY = r.center().y();
    const double amp = qMax(2.0, r.height() / 2.0 - 3.0);

    // Corpo chapado na cor escura da faixa. Vegas não tem gradiente nem
    // linha central: o fundo é uniforme e a onda se destaca por si.
    p.fillRect(wr, bodyC);

    if (pk.min.isEmpty()) return;

    // Agrega min/max por coluna de pixel.
    const auto colMinMax = [&](int x, float& mn, float& mx) {
        mn = 0.0f;
        mx = 0.0f;
        const double t0 = c.in + (x - x0) * dur / (double)(x1 - x0 + 1);
        const double t1 = c.in + (x + 1 - x0) * dur / (double)(x1 - x0 + 1);
        int b0 = (int)std::floor(t0 * bps);
        int b1 = (int)std::floor(t1 * bps);
        if (b0 < 0) b0 = 0;
        if (b1 >= pk.min.size()) b1 = pk.min.size() - 1;
        if (b0 > b1) return;
        for (int b = b0; b <= b1; ++b) {
            if (pk.min[b] < mn) mn = pk.min[b];
            if (pk.max[b] > mx) mx = pk.max[b];
        }
    };

    // Autogain por percentil p95 — só da fatia visível (com a antiga
    // varredura inteiros do clipe o ganho era idêntico; agora acompanha o
    // que se vê e paga O(fatia)).
    QVector<float> peaks;
    peaks.reserve(wx1 - wx0 + 1);
    for (int x = wx0; x <= wx1; ++x) {
        float mn = 0.0f, mx = 0.0f;
        colMinMax(x, mn, mx);
        peaks.append(std::max(std::fabs(mx), std::fabs(mn)));
    }
    std::sort(peaks.begin(), peaks.end());
    float gPeak = 0.0f;
    if (!peaks.isEmpty()) {
        const qsizetype idx = qMin<qsizetype>(peaks.size() - 1,
                                              (qsizetype)(peaks.size() * 0.96));
        gPeak = peaks[idx];
        if (gPeak < 1e-4f) gPeak = peaks.last();
    }
    constexpr double kMaxWaveGain = 24.0;
    const double gain = gPeak > 1e-4 ? std::min(0.98 / gPeak, kMaxWaveGain) : 1.0;

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // Silhueta da onda: envelope de cima (esq→dir) + de baixo (dir→esq)
    // num único polígono fechado. A construção anterior só tracejava o topo
    // no linePath e fechava o fill só com o bottom — o preenchimento saía
    // como diagonais/barras em vez da forma da onda.
    const int cols = wx1 - wx0 + 1;
    QVector<int> tops(cols);
    QVector<int> bots(cols);
    bool anyWave = false;
    for (int x = wx0; x <= wx1; ++x) {
        float mn = 0.0f, mx = 0.0f;
        colMinMax(x, mn, mx);
        const float absPeak = std::max(std::fabs(mx), std::fabs(mn));
        const int i = x - wx0;
        if (absPeak <= 8e-5f) {
            tops[i] = bots[i] = midY;
            continue;
        }
        const int top = qBound(r.top() + 1,
                               (int)std::lround(midY - mx * amp * gain),
                               r.bottom() - 1);
        const int bot = qBound(r.top() + 1,
                               (int)std::lround(midY - mn * amp * gain),
                               r.bottom() - 1);
        if (top > bot) {
            tops[i] = bots[i] = midY;
            continue;
        }
        tops[i] = top;
        bots[i] = bot;
        anyWave = true;
    }

    if (anyWave) {
        QPainterPath fillPath;
        fillPath.moveTo(wx0, tops[0]);
        for (int x = wx0 + 1; x <= wx1; ++x)
            fillPath.lineTo(x, tops[x - wx0]);
        for (int x = wx1; x >= wx0; --x)
            fillPath.lineTo(x, bots[x - wx0]);
        fillPath.closeSubpath();

        // Fill chapado no tom claro; o antialiasing faz a transição para o
        // corpo escuro (Vegas não desenha contorno mais claro por cima).
        p.setPen(Qt::NoPen);
        p.setBrush(waveC);
        p.drawPath(fillPath);
    }

    p.restore();
}

void TimelineWidget::drawVideoThumbs(QPainter& p, const QRect& r, const Clip& c,
                                     const QString& path) {
    if (path.isEmpty()) return;
    const int mode = SettingsDialog::thumbMode();
    if (mode == 2) return;

    MediaCache& cache = MediaCache::instance();

    const auto drawCover = [&p](const QRect& slice, const QImage& img) {
        const double scale = std::max(slice.width() / (double)img.width(),
                                      slice.height() / (double)img.height());
        const int tw = (int)std::ceil(img.width() * scale);
        const int th = (int)std::ceil(img.height() * scale);
        p.drawImage(QRect(slice.x() + (slice.width() - tw) / 2,
                          slice.y() + (slice.height() - th) / 2, tw, th),
                    img);
    };

    QPainterPath clipPath;
    clipPath.addRoundedRect(r, 3, 3);
    p.save();
    p.setClipPath(clipPath);

    if (mode == 1) {
        const int sw = std::min(96, std::max(1, r.width() / 3));
        const QRect slices[2] = {
            QRect(r.left(), r.top(), sw, r.height()),
            QRect(r.right() - sw + 1, r.top(), sw, r.height()),
        };
        const double ts[2] = { c.in, std::max(c.in, c.in + c.dur - 0.01) };
        QList<double> want;
        for (int i = 0; i < 2; ++i) {
            if (i == 1 && r.width() < sw * 2 + 2) break;
            const double k = std::round(ts[i] * 10.0) / 10.0;
            QImage img = cache.thumb(path, k);
            if (img.isNull()) {
                want.append(k);
                p.fillRect(slices[i].adjusted(1, 1, -1, -1), QColor(0, 0, 0, 70));
                continue;
            }
            drawCover(slices[i], img);
        }
        if (!want.isEmpty()) cache.requestThumbs(path, want);
        p.restore();
        return;
    }

    const int sliceW = 60;
    const int maxSlices = 30;
    const int n = std::clamp(std::max(1, r.width() / sliceW), 1, maxSlices);

    QList<double> want;
    for (int i = 0; i < n; ++i) {
        const int sliceLeft = r.left() + i * r.width() / n;
        const int sliceRight = r.left() + (i + 1) * r.width() / n;
        const int sw = sliceRight - sliceLeft;
        const QRect sliceRect(sliceLeft, r.top(), sw, r.height());

        const double t = c.in + (i + 0.5) / n * c.dur;
        const double k = std::round(t * 10.0) / 10.0;
        QImage img = cache.thumb(path, k);
        if (img.isNull()) {
            want.append(k);
            p.fillRect(sliceRect.adjusted(1, 1, -1, -1), QColor(0, 0, 0, 70));
            continue;
        }

        drawCover(sliceRect, img);
    }
    if (!want.isEmpty()) cache.requestThumbs(path, want);
    p.restore();
}

void TimelineWidget::drawEnvelope(QPainter& p, const QRect& r, const Clip& c, bool audio) {
    const double maxV = audio ? 3.0 : 1.0;
    const QVector<Keyframe>& keys = audio ? c.kfVolume : c.kfOpacity;

    QPainterPath path;
    const int steps = std::max(2, r.width() / 2);
    for (int i = 0; i <= steps; ++i) {
        const double t = (double)i / steps * c.dur;
        const double v = audio ? kfValue(c.kfVolume, c.volume, t)
                               : kfValue(c.kfOpacity, c.opacity, t);
        const double cl = std::clamp(v, 0.0, maxV) / maxV;
        const int x = r.left() + (int)std::lround((double)i / steps * r.width());
        const int y = r.bottom() - (int)std::lround(cl * (r.height() - 4.0)) - 2;
        if (i == 0) path.moveTo(x, y);
        else path.lineTo(x, y);
    }
    // Cor por propriedade (Ideia #19 — regra da cor, Referencias §4.1):
    // a linha e os pontos usam A MESMA cor dos losangos da lane
    // (drawKeyframeDiamonds) — volume e opacidade se distinguem de relance.
    const QColor envC = audio ? QColor(110, 235, 185)   // = kfVolume
                              : QColor(255, 255, 255);  // = kfOpacity
    p.setPen(QPen(envC, 1.4));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);

    for (const Keyframe& k : keys) {
        if (k.time < -1e-6 || k.time > c.dur + 1e-6) continue;
        const int x = r.left() + (int)std::lround(k.time / c.dur * r.width());
        const double cl = std::clamp(k.value, 0.0, maxV) / maxV;
        const int y = r.bottom() - (int)std::lround(cl * (r.height() - 4.0)) - 2;
        p.setPen(Qt::NoPen);
        p.setBrush(envC);
        p.drawEllipse(QPoint(x, y), 3, 3);
    }
}

void TimelineWidget::drawFadeCorners(QPainter& p, const QRect& r, const Clip& c) {
    const double dur = std::max(c.dur, kMinDur);
    const int fi = (int)std::round(std::min(c.fadeIn, dur) / dur * r.width());
    const int fo = (int)std::round(std::min(c.fadeOut, dur) / dur * r.width());
    auto drawCornerTab = [&](bool right, int len) {
        const bool active = len > 0;
        const QColor fill = active ? QColor(255, 195, 70) : QColor(255, 255, 255, 120);
        const int s = 13;
        QPainterPath tab;
        if (!right) {
            tab.moveTo(r.left() + 1, r.top() + 1);
            tab.lineTo(r.left() + 1, r.top() + s);
            tab.lineTo(r.left() + s, r.top() + 1);
        } else {
            tab.moveTo(r.right() - 1, r.top() + 1);
            tab.lineTo(r.right() - 1, r.top() + s);
            tab.lineTo(r.right() - s, r.top() + 1);
        }
        tab.closeSubpath();
        p.setPen(QPen(QColor(255, 245, 210, 190), 1));
        p.setBrush(fill);
        p.drawPath(tab);
    };
    drawCornerTab(false, fi);
    drawCornerTab(true, fo);

    QPainterPath path;
    if (fi > 0) {
        path.moveTo(r.left(), r.top());
        path.lineTo(r.left() + fi, r.top());
        path.lineTo(r.left() + fi, r.top() + fi);
        path.closeSubpath();
    }
    if (fo > 0) {
        path.moveTo(r.right(), r.top());
        path.lineTo(r.right() - fo, r.top());
        path.lineTo(r.right() - fo, r.top() + fo);
        path.closeSubpath();
    }
    if (!path.isEmpty()) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 110));
        p.drawPath(path);
    }
}

void TimelineWidget::drawOpacityHandle(QPainter& p, const QRect& r, const Clip& c) {
    if (r.width() < 16 || r.height() < 10) return;
    const bool active = c.opacity < 1.0 - 1e-4;
    const QColor col = active ? themeColors().accent : QColor(255, 255, 255, 70);

    const int lineY = r.top() + (int)std::lround((1.0 - c.opacity) * r.height());
    const int visY = qBound(r.top() + 1, lineY, r.bottom());
    if (active) {
        const int h = std::max(0, visY - r.top());
        p.fillRect(r.left(), r.top(), r.width(), h, QColor(0, 0, 0, 100));
    }
    p.setPen(QPen(active ? themeColors().accent : QColor(255, 255, 255, 80), 1));
    p.drawLine(r.left(), visY, r.right(), visY);

    const int cx = r.center().x();
    const int tw = 22;
    QPainterPath tab;
    tab.moveTo(cx - tw / 2, r.top() + 1);
    tab.lineTo(cx + tw / 2, r.top() + 1);
    tab.lineTo(cx, r.top() + 12);
    tab.closeSubpath();
    p.setPen(QPen(active ? QColor(150, 200, 255) : QColor(255, 255, 255, 130), 1));
    p.setBrush(col);
    p.drawPath(tab);

    if (active) {
        p.save();
        QFont f = p.font();
        f.setPointSizeF(7.5);
        f.setBold(true);
        p.setFont(f);
        p.setPen(QColor(140, 180, 255));
        p.drawText(r.left() + 4, r.top() + 14, QString("%1%").arg((int)llround(c.opacity * 100.0)));
        p.restore();
    }
}

void TimelineWidget::drawTransitionIndicator(QPainter& p, const QRect& r,
                                             const QString& type) {
    if (r.width() < 3 || r.height() < 3) return;

    // ── Fundo: gradiente sutil branco→transparente (estilo Premiere/Vegas).
    // Sem risquinhos diagonais — limpo e profissional.
    {
        QLinearGradient g(r.topLeft(), r.bottomRight());
        g.setColorAt(0.0, QColor(255, 255, 255, 55));
        g.setColorAt(0.5, QColor(255, 255, 255, 30));
        g.setColorAt(1.0, QColor(255, 255, 255, 55));
        p.fillRect(r, g);
    }

    // ── Borda arredondada translúcida.
    {
        p.setPen(QPen(QColor(255, 255, 255, 70), 1));
        p.setBrush(Qt::NoBrush);
        QPainterPath borderPath;
        borderPath.addRoundedRect(QRectF(r), 3.0, 3.0);
        p.drawPath(borderPath);
    }

    // ── Linha diagonal separadora (base→topo, única, limpa).
    // Clipped no retângulo da transição.
    {
        p.setClipRect(r, Qt::IntersectClip);
        p.setPen(QPen(QColor(255, 255, 255, 120), 1.5));
        p.drawLine(r.left(), r.bottom(), r.right(), r.top());
        p.setClipping(false);
    }

    // ── Label pequeno centralizado (nome da transição).
    QFont f = p.font();
    f.setPointSizeF(7.5);
    f.setBold(true);
    p.setFont(f);
    QFontMetrics fm(f);
    QString label;
    if (type == QStringLiteral("dissolve"))
        label = tr("Dissolver");
    else if (type == QStringLiteral("zoom"))
        label = tr("Zoom");
    else if (type == QStringLiteral("slide"))
        label = tr("Slide");
    else if (type == QStringLiteral("spin"))
        label = tr("Girar");
    else if (type == QStringLiteral("blur"))
        label = tr("Desfoque");
    else if (type == QStringLiteral("wipeleft"))
        label = tr("Wipe \u2190");
    else if (type == QStringLiteral("wiperight"))
        label = tr("Wipe \u2192");
    else if (type == QStringLiteral("wipeup"))
        label = tr("Wipe \u2191");
    else if (type == QStringLiteral("wipedown"))
        label = tr("Wipe \u2193");
    else if (type == QStringLiteral("wipetl"))
        label = tr("Wipe \u2196");
    else if (type == QStringLiteral("wipetr"))
        label = tr("Wipe \u2197");
    else if (type == QStringLiteral("wipebl"))
        label = tr("Wipe \u2199");
    else if (type == QStringLiteral("wipebr"))
        label = tr("Wipe \u2198");
    else
        label = tr("Transição");

    if (r.width() > fm.horizontalAdvance(label) + 10) {
        const QRect lr = fm.boundingRect(label);
        const int lw = lr.width() + 8;
        const int lh = lr.height() + 3;
        const int lx = r.left() + (r.width() - lw) / 2;
        const int ly = r.top() + (r.height() - lh) / 2;
        const QRect labelRect(lx, ly, lw, lh);

        // Fundo do label: escuro translúcido.
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 140));
        QPainterPath labelBg;
        labelBg.addRoundedRect(QRectF(labelRect), 2.0, 2.0);
        p.drawPath(labelBg);

        // Texto branco.
        p.setPen(QColor(255, 255, 255, 220));
        p.drawText(labelRect, Qt::AlignCenter, label);
    }
}

// Indicador de sobreposição em faixa de ÁUDIO: rampas de fade em X sobre a
// waveform, mostrando o crossfade em potência constante (o clipe de trás cai
// cos(π/2·p) e o da frente sobe sin(π/2·p) — os quadrados somam 1). Sem label,
// para não poluir a onda; as duas curvas cruzam no centro (X).
void TimelineWidget::drawAudioCrossfade(QPainter& p, const QRect& r) {
    if (r.width() < 3 || r.height() < 4) return;

    constexpr double kHalfPi = 1.5707963267948966; // π/2
    p.save();
    p.setClipRect(r, Qt::IntersectClip);

    // Banda de sobreposição: escurece levemente a região do crossfade para
    // destacá-la da waveform.
    p.fillRect(r, QColor(0, 0, 0, 55));

    const int n = std::max(2, r.width());
    const double h = r.height() - 1.0;
    QPainterPath outCurve; // clipe de trás: gain 1 → 0
    QPainterPath inCurve;  // clipe da frente: gain 0 → 1
    for (int i = 0; i <= n; ++i) {
        const double pr = (double)i / n;
        const int x = r.left() + (int)std::lround(pr * (r.width() - 1));
        const int yOut = r.bottom() - (int)std::lround(std::cos(kHalfPi * pr) * h);
        const int yIn = r.bottom() - (int)std::lround(std::sin(kHalfPi * pr) * h);
        if (i == 0) { outCurve.moveTo(x, yOut); inCurve.moveTo(x, yIn); }
        else { outCurve.lineTo(x, yOut); inCurve.lineTo(x, yIn); }
    }
    p.setBrush(Qt::NoBrush);
    // Sombra sutil embaixo de cada curva para leitura sobre waveform clara.
    p.setPen(QPen(QColor(0, 0, 0, 150), 2.6));
    p.drawPath(outCurve);
    p.drawPath(inCurve);
    p.setPen(QPen(QColor(255, 214, 130, 235), 1.4)); // saída (quente)
    p.drawPath(outCurve);
    p.setPen(QPen(QColor(140, 220, 255, 235), 1.4)); // entrada (fria)
    p.drawPath(inCurve);

    // Bordas verticais delimitando a sobreposição.
    p.setPen(QPen(QColor(255, 255, 255, 70), 1));
    p.drawLine(r.left(), r.top(), r.left(), r.bottom());
    p.drawLine(r.right(), r.top(), r.right(), r.bottom());
    p.restore();
}

void TimelineWidget::drawKeyframeDiamonds(QPainter& p, const QRect& r,
                                          const Clip& c, bool audio) {
    // Faixa minimizada: as lanes (base−22/−32) sairiam de cima do clipe —
    // sem losangos em clipe fino (o Vegas também não mostra).
    if (r.height() < 30) return;
    struct KfSet { const QVector<Keyframe>* keys; QColor color; QString label; };
    QVector<KfSet> sets;
    if (audio) {
        sets.append(KfSet{&c.kfVolume, QColor(110, 235, 185), tr("Volume")});
    } else {
        sets.append(KfSet{&c.kfOpacity, QColor(255, 255, 255), tr("Opacidade")});
        sets.append(KfSet{&c.kfScale, QColor(90, 200, 255), tr("Escala")});
        sets.append(KfSet{&c.kfScaleX, QColor(80, 220, 220), tr("Escala X")});
        sets.append(KfSet{&c.kfScaleY, QColor(80, 220, 220), tr("Escala Y")});
        sets.append(KfSet{&c.kfRotation, QColor(210, 150, 255), tr("Rotação")});
        sets.append(KfSet{&c.kfTx, QColor(255, 200, 90), tr("Posição X")});
        sets.append(KfSet{&c.kfTy, QColor(255, 160, 90), tr("Posição Y")});
        sets.append(KfSet{&c.kfCropL, QColor(120, 255, 140), tr("Recorte")});
        sets.append(KfSet{&c.kfCropR, QColor(120, 255, 140), tr("Recorte")});
        sets.append(KfSet{&c.kfCropT, QColor(120, 255, 140), tr("Recorte")});
        sets.append(KfSet{&c.kfCropB, QColor(120, 255, 140), tr("Recorte")});
    }
    const double dur = std::max(c.dur, kMinDur);
    int lane = 0;
    // Rótulo do nome da propriedade na lane (estilo Vegas "Brightness and
    // Contrast" — Ideia #19, última peça): só a PRIMEIRA propriedade de
    // cada row (são2 rows alternadas; sem isso2 nomes cairiam um em cima
    // do outro) e só em clipe largo o bastante pra caber sem apagar a onda.
    bool rowLabeled[2] = {false, false};
    const bool wantLabels = r.width() >= 100;
    QFont laneFont = p.font();
    laneFont.setPixelSize(ThemeFont::micro);
    for (const KfSet& s : sets) {
        if (!s.keys || s.keys->isEmpty()) continue;
        const int row = lane % 2;
        const int laneY = r.bottom() - (audio ? 20 : 22) - row * 10;
        if (wantLabels && !rowLabeled[row]) {
            QColor lc = s.color;
            lc.setAlpha(190);
            p.save();
            p.setFont(laneFont);
            p.setPen(lc);
            p.drawText(r.left() + 3, laneY + 3, s.label);
            p.restore();
            rowLabeled[row] = true;
        }
        for (const Keyframe& k : *s.keys) {
            const int x = r.left() + (int)std::lround(
                std::clamp(k.time, 0.0, dur) / dur * r.width());
            const QPolygonF dia = QPolygonF()
                << QPointF(x, laneY - 4) << QPointF(x + 4, laneY)
                << QPointF(x, laneY + 4) << QPointF(x - 4, laneY);
            p.setPen(QPen(themeColors().trackBorder, 1));
            p.setBrush(s.color);
            p.drawPolygon(dia);
        }
        ++lane;
    }
}

