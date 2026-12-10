// Pierrot — editor de vídeo
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/panels/ColorWheel.h"

#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QtGlobal>
#include <QtMath>
#include <cmath>

ColorWheel::ColorWheel(const QString& title, QWidget* parent)
    : QWidget(parent), m_title(title) {
    setMinimumSize(88, 88);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
}

void ColorWheel::setOffset(const QVector2D& o) {
    const QVector2D clamped = QVector2D(qBound(-1.0f, o.x(), 1.0f),
                                        qBound(-1.0f, o.y(), 1.0f));
    if ((clamped - m_offset).lengthSquared() < 1e-6f) return;
    m_offset = clamped;
    update();
}

void ColorWheel::setMaster(double m) {
    m = qBound(-1.0, m, 1.0);
    if (qFuzzyCompare(m, m_master)) return;
    m_master = m;
    update();
}

QPointF ColorWheel::puckPos() const {
    const QPointF c(width() * 0.5, height() * 0.5);
    const double r = qMin(width(), height()) * 0.5 - 12.0;
    return c + QPointF(m_offset.x() * r, -m_offset.y() * r); // y tela invertido
}

void ColorWheel::setFromPos(const QPointF& p) {
    const QPointF c(width() * 0.5, height() * 0.5);
    const double r = qMin(width(), height()) * 0.5 - 12.0;
    double dx = (p.x() - c.x()) / r;
    double dy = -(p.y() - c.y()) / r; // inverte p/ eixo Y lógico p/ cima
    const double len = std::sqrt(dx * dx + dy * dy);
    if (len > 1.0) { dx /= len; dy /= len; } // trava no anel
    const QVector2D no = QVector2D(float(dx), float(dy));
    if ((no - m_offset).lengthSquared() < 1e-6f) return;
    m_offset = no;
    emit offsetChanged(m_offset);
    update();
}

void ColorWheel::reset() {
    if (m_offset.isNull() && qFuzzyIsNull(m_master)) return;
    m_offset = QVector2D();
    m_master = 0.0;
    emit offsetChanged(m_offset);
    emit masterChanged(m_master);
    emit adjusted();
    update();
}

void ColorWheel::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QPointF c(width() * 0.5, height() * 0.5);
    const double outerR = qMin(width(), height()) * 0.5 - 4.0;
    const double ringW = qBound(5.0, outerR * 0.13, 8.0);
    const double innerR = outerR - ringW;

    // Anel externo arco-íris (estilo VEGAS Pro Color Grading).
    {
        QConicalGradient ringGrad(c, 0.0);
        for (int i = 0; i <= 12; ++i) {
            const double t = i / 12.0;
            QColor hc;
            hc.setHsvF(t < 1.0 ? t : 0.0, 0.92, 0.98);
            ringGrad.setColorAt(t, hc);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(ringGrad);
        p.drawEllipse(c, outerR, outerR);

        // Miolo escuro recortado dentro do anel.
        p.setBrush(QColor(24, 24, 28));
        p.drawEllipse(c, innerR, innerR);
    }

    // Borda sutil externa e interna do anel.
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(16, 16, 19), 1.2));
    p.drawEllipse(c, outerR, outerR);
    p.setPen(QPen(QColor(45, 45, 52), 1.0));
    p.drawEllipse(c, innerR, innerR);

    // Cruz central fina (estilo VEGAS).
    p.setPen(QPen(QColor(58, 58, 66), 1.0));
    p.drawLine(QPointF(c.x() - innerR + 3, c.y()), QPointF(c.x() + innerR - 3, c.y()));
    p.drawLine(QPointF(c.x(), c.y() - innerR + 3), QPointF(c.x(), c.y() + innerR - 3));

    // Linha guia sutil do centro até o puck quando deslocado.
    const QPointF pk = puckPos();
    const double len = m_offset.length();
    if (len > 0.02) {
        p.setPen(QPen(QColor(180, 180, 190, 90), 1.0));
        p.drawLine(c, pk);
    }

    // Puck branco nítido estilo VEGAS.
    p.setPen(QPen(QColor(18, 18, 22), 1.5));
    p.setBrush(QColor(238, 238, 242));
    p.drawEllipse(pk, 5.5, 5.5);

    if (m_showTitle && !m_title.isEmpty()) {
        p.setPen(QColor(210, 210, 216));
        p.setFont(QFont(QStringLiteral("Sans"), 8, QFont::Bold));
        p.drawText(QRectF(0, height() - 14, width(), 14),
                   Qt::AlignCenter, m_title);
    }
}

void ColorWheel::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton) {
        m_dragging = true;
        setFromPos(e->position());
    } else if (e->button() == Qt::RightButton) {
        reset();
    }
}

void ColorWheel::mouseMoveEvent(QMouseEvent* e) {
    if (m_dragging) setFromPos(e->position());
}

void ColorWheel::mouseReleaseEvent(QMouseEvent* e) {
    if (m_dragging && e->button() == Qt::LeftButton) {
        m_dragging = false;
        emit adjusted();
    }
}

void ColorWheel::mouseDoubleClickEvent(QMouseEvent*) {
    reset();
}
