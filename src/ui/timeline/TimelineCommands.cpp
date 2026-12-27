// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.

#include "ui/timeline/TimelineCommands.h"
#include "ui/timeline/TimelineWidget.h"
#include <algorithm>
#include <cmath>

// ── Funções auxiliares internas ────────────────────────────────────────

// Verifica se a faixa está travada.
static bool trackLocked(const TimelineWidget* tl, const Clip* c) {
    // Delega para o método público (ou acessa via friend)
    // Por simplicidade, acessamos o projeto diretamente.
    if (!tl || !c || !tl->project()) return true;
    const Project* p = tl->project();
    for (const Track& t : p->videoTracks)
        for (const Clip& x : t.clips)
            if (&x == c) return t.locked;
    for (const Track& t : p->audioTracks)
        for (const Clip& x : t.clips)
            if (&x == c) return t.locked;
    return true;
}

// Encontra clipe por ID.
static Clip* findClipById(TimelineWidget* tl, const QString& id) {
    if (!tl || !tl->project()) return nullptr;
    Project* p = tl->project();
    for (Track& t : p->videoTracks)
        for (Clip& c : t.clips)
            if (c.id == id) return &c;
    for (Track& t : p->audioTracks)
        for (Clip& c : t.clips)
            if (c.id == id) return &c;
    return nullptr;
}

// Retorna a faixa que contém o clipe.
static Track* trackOf(TimelineWidget* tl, Clip* c) {
    if (!tl || !tl->project() || !c) return nullptr;
    Project* p = tl->project();
    for (Track& t : p->videoTracks)
        for (Clip& x : t.clips)
            if (&x == c) return &t;
    for (Track& t : p->audioTracks)
        for (Clip& x : t.clips)
            if (&x == c) return &t;
    return nullptr;
}

// Retorna todos os membros do mesmo grupo.
static QVector<Clip*> groupMembers(TimelineWidget* tl, const QString& gid) {
    QVector<Clip*> out;
    if (gid.isEmpty() || !tl || !tl->project()) return out;
    Project* p = tl->project();
    for (Track& t : p->videoTracks)
        for (Clip& c : t.clips)
            if (c.groupId == gid) out.append(&c);
    for (Track& t : p->audioTracks)
        for (Clip& c : t.clips)
            if (c.groupId == gid) out.append(&c);
    return out;
}

// Expande IDs para incluir todos os membros dos grupos.
static QStringList expandToGroups(TimelineWidget* tl, const QStringList& ids) {
    QStringList out = ids;
    for (const QString& id : ids) {
        Clip* c = findClipById(tl, id);
        if (!c || c->groupId.isEmpty()) continue;
        for (Clip* m : groupMembers(tl, c->groupId))
            if (!out.contains(m->id)) out.append(m->id);
    }
    return out;
}

// Remove clipes por IDs (sem ripple).
static void doRemoveClipsByIds(TimelineWidget* tl, const QStringList& ids) {
    if (!tl || !tl->project()) return;
    Project* p = tl->project();
    auto remove = [&](QVector<Clip>& clips) {
        clips.erase(
            std::remove_if(clips.begin(), clips.end(),
                           [&ids](const Clip& c) { return ids.contains(c.id); }),
            clips.end());
    };
    for (Track& t : p->videoTracks) remove(t.clips);
    for (Track& t : p->audioTracks) remove(t.clips);
}

// Ripple delete com sync: remove `sel` e fecha o vão APENAS nas faixas onde
// algo foi removido. O ripple antigo deslocava TODAS as faixas (vídeo+áudio),
// então apagar um clipe independente puxava faixas sem relação — o usuário
// via a "faixa de baixo" ser arrastada sem motivo.
// Faixas do MESMO grupo (par AV) continuam juntas: se o grupo foi expandido,
// ambos os lados têm clipes em `sel` e ambos são deslocados.
static void rippleDeleteSelected(TimelineWidget* tl, const QStringList& sel) {
    if (!tl || !tl->project()) return;
    Project* p = tl->project();

    // Coleta os intervalos removidos POR FAIXA (não global).
    struct TrackRipple {
        QVector<QPair<double, double>> removed; // intervalos removidos nesta faixa
        bool anyRemoved = false;
    };
    auto scanTrack = [&](const QVector<Clip>& clips) {
        TrackRipple tr;
        for (const Clip& c : clips)
            if (sel.contains(c.id)) {
                tr.removed.append(qMakePair(c.pos, c.pos + c.dur));
                tr.anyRemoved = true;
            }
        // Merge dos intervalos da faixa.
        std::sort(tr.removed.begin(), tr.removed.end());
        QVector<QPair<double, double>> merged;
        for (const auto& iv : tr.removed) {
            if (merged.isEmpty() || iv.first > merged.last().second + 1e-6)
                merged.append(iv);
            else
                merged.last().second = std::max(merged.last().second, iv.second);
        }
        tr.removed = merged;
        return tr;
    };

    // Faixas de vídeo: scan e aplica por faixa.
    for (Track& t : p->videoTracks) {
        TrackRipple tr = scanTrack(t.clips);
        if (!tr.anyRemoved) continue; // nada removido nesta faixa → não mexe
        t.clips.erase(std::remove_if(t.clips.begin(), t.clips.end(),
                                     [&sel](const Clip& c) { return sel.contains(c.id); }),
                      t.clips.end());
        for (Clip& c : t.clips) {
            double shift = 0.0;
            for (const auto& iv : tr.removed)
                if (c.pos >= iv.second - 1e-6)
                    shift += iv.second - iv.first;
            if (shift > 0.0) c.pos = std::max(0.0, c.pos - shift);
        }
    }
    // Faixas de áudio: idem.
    for (Track& t : p->audioTracks) {
        TrackRipple tr = scanTrack(t.clips);
        if (!tr.anyRemoved) continue;
        t.clips.erase(std::remove_if(t.clips.begin(), t.clips.end(),
                                     [&sel](const Clip& c) { return sel.contains(c.id); }),
                      t.clips.end());
        for (Clip& c : t.clips) {
            double shift = 0.0;
            for (const auto& iv : tr.removed)
                if (c.pos >= iv.second - 1e-6)
                    shift += iv.second - iv.first;
            if (shift > 0.0) c.pos = std::max(0.0, c.pos - shift);
        }
    }
}

// ── Corte ──────────────────────────────────────────────────────────────

void TimelineCommands::splitClipAt(TimelineWidget* tl, Clip* c, double t) {
    QStringList newIds;
    splitClipAt(tl, c, t, &newIds);
}

void TimelineCommands::splitClipAt(TimelineWidget* tl, Clip* c, double t,
                                   QStringList* newIds) {
    if (!c || !tl || !tl->project()) return;

    // Coleta IDs dos membros do grupo (evita invalidação de ponteiros).
    QStringList ids;
    if (!c->groupId.isEmpty()) {
        for (Clip* m : groupMembers(tl, c->groupId))
            ids.append(m->id);
    } else {
        ids.append(c->id);
    }

    const bool grouped = ids.size() > 1;
    const QString fg = grouped ? newId() : QString();
    const QString bg = grouped ? newId() : QString();

    for (const QString& id : ids) {
        Clip* cc = findClipById(tl, id);
        if (!cc) continue;
        if (t <= cc->pos + 1e-6 || t >= cc->pos + cc->dur - 1e-6) {
            if (grouped) cc->groupId = newId();
            continue;
        }

        // Cópia do clipe (metade da frente).
        Clip b = *cc;
        b.id = newId();
        b.pos = t;
        b.in = cc->in + (t - cc->pos);
        b.dur = cc->dur - (t - cc->pos);

        // Ajusta o original.
        cc->dur = t - cc->pos;
        cc->groupId = fg;
        b.groupId = bg;

        if (newIds) newIds->append(b.id);

        Track* tr = trackOf(tl, cc);
        if (tr) {
            int idx = -1;
            for (int i = 0; i < tr->clips.size(); ++i)
                if (tr->clips[i].id == cc->id) { idx = i; break; }
            if (idx >= 0) tr->clips.insert(idx + 1, b);
        }
    }
}

void TimelineCommands::cutAtPlayhead(TimelineWidget* tl) {
    if (!tl || !tl->project()) return;
    emit tl->editStart();

    const QStringList sel = tl->selectedIds();
    const bool hasSel = !sel.isEmpty();

    QHash<QString, QString> units;
    QStringList newClipIds;
    auto consider = [&](const Clip& c) {
        if (trackLocked(tl, &c)) return;
        // Se há seleção, corta apenas clipes selecionados.
        if (hasSel && !sel.contains(c.id)) return;
        if (tl->playhead() > c.pos + 1e-6 && tl->playhead() < c.pos + c.dur - 1e-6) {
            const QString key = c.groupId.isEmpty() ? c.id : c.groupId;
            if (!units.contains(key)) units.insert(key, c.id);
        }
    };
    for (const Track& t : tl->project()->videoTracks)
        for (const Clip& c : t.clips) consider(c);
    for (const Track& t : tl->project()->audioTracks)
        for (const Clip& c : t.clips) consider(c);

    for (const QString& rep : units.values()) {
        Clip* cc = findClipById(tl, rep);
        if (cc) splitClipAt(tl, cc, tl->playhead(), &newClipIds);
    }
    tl->setSecondarySelection(newClipIds);
    tl->updateScrollRanges();
    tl->update();
    emit tl->modified();
}

void TimelineCommands::cutAndDelete(TimelineWidget* tl, bool ripple) {
    if (!tl || !tl->project()) return;
    emit tl->editStart();

    const QStringList sel = tl->selectedIds();
    const bool hasSel = !sel.isEmpty();

    QHash<QString, QString> units;
    QStringList newClipIds;
    auto consider = [&](const Clip& c) {
        if (trackLocked(tl, &c)) return;
        if (hasSel && !sel.contains(c.id)) return;
        if (tl->playhead() > c.pos + 1e-6 && tl->playhead() < c.pos + c.dur - 1e-6) {
            const QString key = c.groupId.isEmpty() ? c.id : c.groupId;
            if (!units.contains(key)) units.insert(key, c.id);
        }
    };
    for (const Track& t : tl->project()->videoTracks)
        for (const Clip& c : t.clips) consider(c);
    for (const Track& t : tl->project()->audioTracks)
        for (const Clip& c : t.clips) consider(c);

    // 1) Corta — coleta IDs dos clipes da direita.
    for (const QString& rep : units.values()) {
        Clip* cc = findClipById(tl, rep);
        if (cc) splitClipAt(tl, cc, tl->playhead(), &newClipIds);
    }

    // 2) Remove os clipes da direita (com grupos expandidos).
    QStringList toRemove = expandToGroups(tl, newClipIds);
    if (ripple) {
        rippleDeleteSelected(tl, toRemove);
    } else {
        doRemoveClipsByIds(tl, toRemove);
    }

    tl->clearSelection();
    tl->updateScrollRanges();
    tl->update();
    emit tl->modified();
}

void TimelineCommands::razorSplitAt(TimelineWidget* tl, double t) {
    if (!tl || !tl->project()) return;

    QStringList toSplit;
    auto consider = [&](const Clip& c) {
        if (t > c.pos + 1e-6 && t < c.pos + c.dur - 1e-6)
            toSplit.append(c.id);
    };
    for (Track& tr : tl->project()->videoTracks)
        for (const Clip& c : tr.clips) consider(c);
    for (Track& tr : tl->project()->audioTracks)
        for (const Clip& c : tr.clips) consider(c);

    // Sem alvo: não empurra undo nem emite modified().
    if (toSplit.isEmpty()) return;

    emit tl->undoLabel(QObject::tr("Dividir clipes"));
    emit tl->editStart();

    QStringList handled;
    for (const QString& id : toSplit) {
        Clip* cc = findClipById(tl, id);
        if (!cc) continue;
        const QString key = cc->groupId.isEmpty() ? cc->id : cc->groupId;
        if (handled.contains(key)) continue;
        handled.append(key);
        splitClipAt(tl, cc, t);
    }
    tl->updateScrollRanges();
    tl->update();
    emit tl->modified();
}

// ── Exclusão ───────────────────────────────────────────────────────────

void TimelineCommands::deleteSelected(TimelineWidget* tl) {
    if (!tl || !tl->project() || tl->selectedIds().isEmpty()) return;
    emit tl->editStart();

    QStringList sel;
    for (const QString& id : expandToGroups(tl, tl->selectedIds())) {
        Clip* c = findClipById(tl, id);
        if (c && !trackLocked(tl, c)) sel.append(id);
    }
    if (sel.isEmpty()) return;

    rippleDeleteSelected(tl, sel);

    tl->clearSelection();
    tl->invalidateScene();
    tl->updateScrollRanges();
    emit tl->modified();
    // Docks (Pivot/Velocity) podem segurar o id do clipe apagado — o paint
    // revalida por id; aqui só garante repaint imediato.
    tl->update();
}

void TimelineCommands::deleteSelectedLeaveGap(TimelineWidget* tl) {
    if (!tl || !tl->project() || tl->selectedIds().isEmpty()) return;
    emit tl->editStart();

    QStringList sel;
    for (const QString& id : expandToGroups(tl, tl->selectedIds())) {
        Clip* c = findClipById(tl, id);
        if (c && !trackLocked(tl, c)) sel.append(id);
    }
    if (sel.isEmpty()) return;

    doRemoveClipsByIds(tl, sel);
    tl->clearSelection();
    tl->updateScrollRanges();
    tl->update();
    emit tl->modified();
}

void TimelineCommands::deleteLoopRipple(TimelineWidget* tl) {
    if (!tl || !tl->project()) return;
    const double loopIn = tl->loopIn();
    const double loopOut = tl->loopOut();
    if (loopOut <= loopIn) return;

    emit tl->editStart();
    const double width = loopOut - loopIn;

    auto editTrack = [&](QVector<Clip>& clips) {
        QVector<Clip> result;
        for (Clip& c : clips) {
            if (trackLocked(tl, &c)) { result.append(c); continue; }
            const double cEnd = c.pos + c.dur;
            if (loopIn <= c.pos && cEnd <= loopOut) continue;
            if (c.pos < loopIn && cEnd > loopOut) {
                c.dur -= width;
                result.append(c);
            } else if (c.pos < loopIn && cEnd > loopIn) {
                c.dur = loopIn - c.pos;
                result.append(c);
            } else if (c.pos < loopOut && cEnd > loopOut) {
                const double shift = loopOut - c.pos;
                c.pos = loopOut;
                c.in += shift;
                c.dur = cEnd - loopOut;
                result.append(c);
            } else if (c.pos >= loopOut) {
                c.pos = std::max(0.0, c.pos - width);
                result.append(c);
            } else {
                result.append(c);
            }
        }
        clips = result;
    };

    for (Track& t : tl->project()->videoTracks) editTrack(t.clips);
    for (Track& t : tl->project()->audioTracks) editTrack(t.clips);

    tl->clearSelection();
    tl->updateScrollRanges();
    tl->update();
    emit tl->modified();
}

void TimelineCommands::deleteLoopLeaveGap(TimelineWidget* tl) {
    if (!tl || !tl->project()) return;
    const double loopIn = tl->loopIn();
    const double loopOut = tl->loopOut();
    if (loopOut <= loopIn) return;

    emit tl->editStart();

    auto editTrack = [&](QVector<Clip>& clips) {
        QVector<Clip> result;
        for (Clip& c : clips) {
            if (trackLocked(tl, &c)) { result.append(c); continue; }
            const double cEnd = c.pos + c.dur;
            if (loopIn <= c.pos && cEnd <= loopOut) continue;
            if (c.pos < loopIn && cEnd > loopOut) c.dur -= (loopOut - loopIn);
            else if (c.pos < loopIn && cEnd > loopIn) c.dur = loopIn - c.pos;
            else if (c.pos < loopOut && cEnd > loopOut) {
                const double shift = loopOut - c.pos;
                c.pos = loopOut;
                c.in += shift;
                c.dur = cEnd - loopOut;
            }
            result.append(c);
        }
        clips = result;
    };

    for (Track& t : tl->project()->videoTracks) editTrack(t.clips);
    for (Track& t : tl->project()->audioTracks) editTrack(t.clips);

    tl->clearSelection();
    tl->updateScrollRanges();
    tl->update();
    emit tl->modified();
}

// D/F: mexe só no clipe IMEDIATAMENTE adjacente à agulha em cada faixa —
// não varre a timeline inteira (o bug antigo apagava todos os clipes antes/
// depois da agulha em todas as faixas).
//   D: se a agulha está DENTRO de um clipe, encurta a esquerda até a agulha;
//      senão remove o clipe que termina mais perto dela (o anterior).
//   F: espelho — encurta a direita, ou remove o próximo.
// Coleta a mudança PRIMEIRO — só emite undoLabel/editStart/modified se há
// o que mudar (D/F no vazio não suja o histórico nem marca o projeto).
void TimelineCommands::deleteClipBeforePlayhead(TimelineWidget* tl) {
    if (!tl || !tl->project()) return;
    const double t = tl->playhead();
    constexpr double eps = 1e-6;
    QStringList toRemove;
    struct Trim {
        Clip* c;
        double dur;
    };
    QVector<Trim> trims;
    auto consider = [&](Track& tr) {
        Clip* crossing = nullptr;
        Clip* prev = nullptr;
        double prevEnd = -1.0;
        for (Clip& c : tr.clips) {
            if (trackLocked(tl, &c)) continue;
            if (c.pos < t - eps && c.pos + c.dur > t + eps) {
                crossing = &c; // agulha dentro do clipe
            } else if (c.pos + c.dur <= t + eps) {
                // Termina em ou antes da agulha: fica só o mais próximo.
                const double end = c.pos + c.dur;
                if (end > prevEnd + eps) {
                    prevEnd = end;
                    prev = &c;
                }
            }
        }
        if (crossing) {
            const double newDur = t - crossing->pos;
            if (newDur <= eps)
                toRemove.append(crossing->id); // resto nulo → some
            else if (std::fabs(newDur - crossing->dur) > eps)
                trims.append({crossing, newDur});
        } else if (prev) {
            toRemove.append(prev->id);
        }
    };
    for (Track& tr : tl->project()->videoTracks) consider(tr);
    for (Track& tr : tl->project()->audioTracks) consider(tr);

    toRemove = expandToGroups(tl, toRemove);
    if (toRemove.isEmpty() && trims.isEmpty()) return;

    emit tl->undoLabel(QObject::tr("Excluir clipe anterior"));
    emit tl->editStart();
    for (const Trim& tm : trims)
        if (!toRemove.contains(tm.c->id)) tm.c->dur = tm.dur;
    if (!toRemove.isEmpty()) doRemoveClipsByIds(tl, toRemove);
    tl->updateScrollRanges();
    tl->update();
    emit tl->modified();
}

void TimelineCommands::deleteClipAfterPlayhead(TimelineWidget* tl) {
    if (!tl || !tl->project()) return;
    const double t = tl->playhead();
    constexpr double eps = 1e-6;
    QStringList toRemove;
    struct Trim {
        Clip* c;
        double pos;
        double in;
        double dur;
    };
    QVector<Trim> trims;
    auto consider = [&](Track& tr) {
        Clip* crossing = nullptr;
        Clip* next = nullptr;
        for (Clip& c : tr.clips) {
            if (trackLocked(tl, &c)) continue;
            if (c.pos < t - eps && c.pos + c.dur > t + eps) {
                crossing = &c; // agulha dentro do clipe
            } else if (c.pos >= t - eps) {
                // Começa em ou depois da agulha: fica só o mais próximo.
                if (!next || c.pos < next->pos - eps) next = &c;
            }
        }
        if (crossing) {
            const double shift = t - crossing->pos;
            if (crossing->dur - shift <= eps)
                toRemove.append(crossing->id); // resto nulo → some
            else
                trims.append({crossing, t, crossing->in + shift,
                              crossing->dur - shift});
        } else if (next) {
            toRemove.append(next->id);
        }
    };
    for (Track& tr : tl->project()->videoTracks) consider(tr);
    for (Track& tr : tl->project()->audioTracks) consider(tr);

    toRemove = expandToGroups(tl, toRemove);
    if (toRemove.isEmpty() && trims.isEmpty()) return;

    emit tl->undoLabel(QObject::tr("Excluir clipe posterior"));
    emit tl->editStart();
    for (const Trim& tm : trims) {
        if (toRemove.contains(tm.c->id)) continue;
        tm.c->pos = tm.pos;
        tm.c->in = tm.in;
        tm.c->dur = tm.dur;
    }
    if (!toRemove.isEmpty()) doRemoveClipsByIds(tl, toRemove);
    tl->updateScrollRanges();
    tl->update();
    emit tl->modified();
}

// ── Ripple Edit ────────────────────────────────────────────────────────
// Sync AV: o trim vale para o par vinculado (grupo) e o deslocamento dos
// subsequentes vale em TODAS as faixas — o ripple antigo mexia só na faixa
// do clipe, então o áudio (par ou clipes seguintes em outra faixa) ficava
// para trás e o AV dessincronizava.

void TimelineCommands::rippleTrimLeft(TimelineWidget* tl, Clip* c, double newIn) {
    if (!c || !tl || !tl->project()) return;

    const double delta = newIn - c->in;
    if (std::fabs(delta) < 1e-6) return;

    // Par vinculado (mesma fonte/posição) recebe o mesmo ajuste — mesmas
    // operações do clipe principal, para o AV permanecer exatamente em sync.
    if (!c->groupId.isEmpty())
        for (Clip* m : groupMembers(tl, c->groupId))
            if (m && m->id != c->id) {
                m->in += delta;
                m->pos += delta;
                m->dur -= delta;
            }

    c->in = std::max(0.0, newIn);
    c->dur -= delta;
    c->pos += delta;

    // Subsequentes (em qualquer faixa) são puxados junto.
    const double end = c->pos + c->dur;
    auto shift = [&](Track& tr) {
        for (Clip& other : tr.clips) {
            if (other.id == c->id) continue;
            if (!c->groupId.isEmpty() && other.groupId == c->groupId) continue;
            if (other.pos >= end - 1e-6) other.pos -= delta;
        }
    };
    for (Track& t : tl->project()->videoTracks) shift(t);
    for (Track& t : tl->project()->audioTracks) shift(t);
}

void TimelineCommands::rippleTrimRight(TimelineWidget* tl, Clip* c, double newDur) {
    if (!c || !tl || !tl->project()) return;

    const double delta = newDur - c->dur;
    if (std::fabs(delta) < 1e-6) return;

    const double oldEnd = c->pos + c->dur;

    // Par vinculado acompanha a duração (mesma fonte, mesmo in).
    if (!c->groupId.isEmpty())
        for (Clip* m : groupMembers(tl, c->groupId))
            if (m && m->id != c->id)
                m->dur = std::max(kMinDur, m->dur + delta);

    c->dur = std::max(kMinDur, newDur);

    auto shift = [&](Track& tr) {
        for (Clip& other : tr.clips) {
            if (other.id == c->id) continue;
            if (!c->groupId.isEmpty() && other.groupId == c->groupId) continue;
            if (other.pos >= oldEnd - 1e-6) other.pos += delta;
        }
    };
    for (Track& t : tl->project()->videoTracks) shift(t);
    for (Track& t : tl->project()->audioTracks) shift(t);
}

// ── Rolling Edit ───────────────────────────────────────────────────────

void TimelineCommands::rollingEdit(TimelineWidget* tl, Clip* clipA, Clip* clipB, double delta) {
    if (!clipA || !clipB) return;

    const double newDurA = std::max(kMinDur, clipA->dur + delta);
    const double newDurB = std::max(kMinDur, clipB->dur - delta);

    clipA->dur = newDurA;
    clipB->in += (clipB->dur - newDurB);
    clipB->dur = newDurB;
    clipB->pos = clipA->pos + clipA->dur;
}

// ── Slip Edit ──────────────────────────────────────────────────────────

void TimelineCommands::slipEdit(TimelineWidget* tl, Clip* c, double newIn) {
    if (!c || !tl || !tl->project()) return;

    const MediaItem* m = tl->project()->findMedia(c->mediaId);
    const double maxDur = m ? m->duration : (c->in + c->dur);
    const double maxIn = std::max(0.0, maxDur - c->dur);
    c->in = std::min(std::max(0.0, newIn), maxIn);
}

// ── Slide Edit ─────────────────────────────────────────────────────────

void TimelineCommands::slideEdit(TimelineWidget* tl, Clip* c, double origPos,
                                  double origDurPrev, double origDurNext,
                                  double origPosNext, double delta) {
    if (!c) return;

    c->pos = std::max(0.0, origPos + delta);

    // Ajusta clipe anterior (estender/encurtar).
    // Nota: caller deve passar info do clipe anterior se necessário.

    // Ajusta clipe seguinte.
    if (origDurNext > 0) {
        // Caller ajusta o próximo clipe.
    }
}

// ── Rate Stretch ───────────────────────────────────────────────────────

void TimelineCommands::rateStretch(TimelineWidget* tl, Clip* c, double origDur, double origSpeed, double newSpeed) {
    if (!c) return;
    c->speed = qBound(0.1, newSpeed, 8.0); // P4: alinha com atempoChain/preview (0.1..8)
    c->dur = origDur * (origSpeed / c->speed);
}

// ── Utilitários ────────────────────────────────────────────────────────

bool TimelineCommands::moveClipToTrack(TimelineWidget* tl, const QString& id, int row, bool audio) {
    if (!tl || !tl->project()) return false;
    Project* p = tl->project();

    Track& dst = audio ? p->audioTracks[row] : p->videoTracks[row];
    if (dst.locked) return false;

    Clip* c = findClipById(tl, id);
    if (!c) return false;

    // Remove da faixa atual.
    auto removeFrom = [&](Track& t) {
        for (auto it = t.clips.begin(); it != t.clips.end(); ++it)
            if (it->id == id) { t.clips.erase(it); return true; }
        return false;
    };

    bool removed = removeFrom(dst);
    if (!removed) {
        for (Track& t : p->videoTracks)
            if (removeFrom(t)) { removed = true; break; }
        if (!removed)
            for (Track& t : p->audioTracks)
                if (removeFrom(t)) { removed = true; break; }
        if (!removed) return false;
    }

    // Insere na nova faixa.
    auto it = dst.clips.begin();
    while (it != dst.clips.end() && it->pos <= c->pos) ++it;
    dst.clips.insert(it, *c);
    return true;
}

void TimelineCommands::removeClipsByIds(TimelineWidget* tl, const QStringList& ids) {
    doRemoveClipsByIds(tl, ids);
}

void TimelineCommands::nudgeSelected(TimelineWidget* tl, int dir) {
    if (!tl || !tl->project()) return;
    const double step = dir * (1.0 / tl->project()->fps);
    for (const QString& id : tl->selectedIds()) {
        Clip* c = findClipById(tl, id);
        if (c && !trackLocked(tl, c))
            c->pos = std::max(0.0, c->pos + step);
    }
    tl->update();
    emit tl->modified();
}
