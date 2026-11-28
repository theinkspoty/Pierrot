// Pierrot — editor de vídeo
// Copyright (C) 2026 theinkspoty
// SPDX-License-Identifier: GPL-3.0-or-later
// Licenciado sob a GNU GPL v3 ou superior. Veja LICENSE.
//
// Testes do avaliador único de transições (Transition.h). O card da dock, o
// preview e o export chamam `evaluate()`; estes testes travam o contrato de
// alpha linear, transforms com easing, duração efetiva e defaults 0.8.

#include <QtTest>

#include "colombina/render/Transition.h"

class TestTransitions : public QObject {
    Q_OBJECT

private slots:
    void defaultSpecEasingAndDefaults();
    void effectiveDurationClamps();
    void dissolveAlphaIsLinear();
    void blurAffectsOutgoingClip();
    void zoomStartsEnlarged();
    void spinStartsRotated();
    void slideDirections();
    void legacyWipes();
    void easingAppliesOnlyToTransforms();
    void blurFractionClamps();
    void unknownTypeFallsBackToDissolve();
    void easingExprIsWellFormed();
};

void TestTransitions::defaultSpecEasingAndDefaults() {
    const TransitionSpec dissolve = transition::defaultSpec(QStringLiteral("dissolve"));
    QCOMPARE(dissolve.easing, int(transition::EaseLinear));
    QCOMPARE(dissolve.direction, int(transition::DirLeft));
    QVERIFY(qAbs(dissolve.intensity - 0.5) < 1e-9);
    QVERIFY(dissolve.isActive());

    for (const char* type : {"zoom", "spin", "slide"}) {
        const TransitionSpec s = transition::defaultSpec(QString::fromLatin1(type));
        QCOMPARE(s.easing, int(transition::EaseSmooth));
    }
    QCOMPARE(transition::defaultSpec(QStringLiteral("blur")).easing,
             int(transition::EaseLinear));
    QCOMPARE(transition::defaultSpec(QStringLiteral("wipeleft")).easing,
             int(transition::EaseLinear));

    // Direções fora da faixa são normalizadas.
    QCOMPARE(transition::defaultSpec(QStringLiteral("slide"), 9).direction,
             int(transition::DirDown));
    QCOMPARE(transition::defaultSpec(QStringLiteral("slide"), -3).direction,
             int(transition::DirLeft));

    // Tipo vazio = dissolve implícito quando há sobreposição.
    QVERIFY(!TransitionSpec().isActive());
}

void TestTransitions::effectiveDurationClamps() {
    TransitionSpec s = transition::defaultSpec(QStringLiteral("dissolve"));
    QCOMPARE(transition::effectiveDuration(s, 0.0), 0.0);
    QCOMPARE(transition::effectiveDuration(s, 1.5), 1.5); // 0 = sobreposição toda
    s.duration = 0.75;
    QCOMPARE(transition::effectiveDuration(s, 1.5), 0.75);
    s.duration = 3.0; // maior que a sobreposição: limita a ela
    QCOMPARE(transition::effectiveDuration(s, 1.5), 1.5);
}

void TestTransitions::dissolveAlphaIsLinear() {
    TransitionSpec s = transition::defaultSpec(QStringLiteral("dissolve"));
    for (double p : {0.0, 0.25, 0.5, 1.0}) {
        const transition::State st = transition::evaluate(s, p);
        QVERIFY(qAbs(st.aFront - p) < 1e-9);
        QCOMPARE(st.aBack, 1.0);
        QCOMPARE(st.sFront, 1.0);
        QCOMPARE(st.blurBack, 0.0);
    }
}

void TestTransitions::blurAffectsOutgoingClip() {
    TransitionSpec s = transition::defaultSpec(QStringLiteral("blur"));
    const transition::State st = transition::evaluate(s, 0.25);
    QVERIFY(qAbs(st.aFront - 0.25) < 1e-9);
    QVERIFY(qAbs(st.blurBack - transition::blurFraction(0.5)) < 1e-9);
    // A frente entra nítida.
    QCOMPARE(st.blurFront, 0.0);
    // O desfoque é fixo na janela (não rampa com o progresso).
    const transition::State end = transition::evaluate(s, 0.9);
    QVERIFY(qAbs(end.blurBack - st.blurBack) < 1e-9);
}

void TestTransitions::zoomStartsEnlarged() {
    TransitionSpec s = transition::defaultSpec(QStringLiteral("zoom"));
    const transition::State start = transition::evaluate(s, 0.0);
    QVERIFY(qAbs(start.sFront - 1.3) < 1e-9); // +0.6 * 0.5
    QVERIFY(qAbs(start.aFront) < 1e-9);
    const transition::State mid = transition::evaluate(s, 0.5);
    // Easing smooth em 0.5 = 0.5; escala cai para 1 + 0.3 * 0.5.
    QVERIFY(qAbs(mid.sFront - 1.15) < 1e-9);
    const transition::State end = transition::evaluate(s, 1.0);
    QVERIFY(qAbs(end.sFront - 1.0) < 1e-9);
    QVERIFY(qAbs(end.aFront - 1.0) < 1e-9);
}

void TestTransitions::spinStartsRotated() {
    TransitionSpec s = transition::defaultSpec(QStringLiteral("spin"));
    const transition::State start = transition::evaluate(s, 0.0);
    QVERIFY(qAbs(start.rotFront - 90.0) < 1e-9); // 180 * 0.5
    QVERIFY(qAbs(start.sFront - 1.075) < 1e-9);
    const transition::State end = transition::evaluate(s, 1.0);
    QVERIFY(qAbs(end.rotFront) < 1e-9);
    QVERIFY(qAbs(end.sFront - 1.0) < 1e-9);
}

void TestTransitions::slideDirections() {
    // No início a frente está fora do quadro; no fim, centrada.
    struct Case { int dir; double dx; double dy; };
    const Case cases[] = {
        {transition::DirLeft, 1.0, 0.0},
        {transition::DirRight, -1.0, 0.0},
        {transition::DirUp, 0.0, 1.0},
        {transition::DirDown, 0.0, -1.0},
    };
    for (const Case& c : cases) {
        TransitionSpec s = transition::defaultSpec(QStringLiteral("slide"), c.dir);
        const transition::State start = transition::evaluate(s, 0.0);
        QVERIFY(qAbs(start.dxFront - c.dx) < 1e-9);
        QVERIFY(qAbs(start.dyFront - c.dy) < 1e-9);
        // Sem alpha: a frente cobre o quadro ao chegar.
        QCOMPARE(start.aFront, 1.0);
        const transition::State end = transition::evaluate(s, 1.0);
        QVERIFY(qAbs(end.dxFront) < 1e-9);
        QVERIFY(qAbs(end.dyFront) < 1e-9);
    }
}

void TestTransitions::legacyWipes() {
    struct Case { const char* type; double dx; double dy; };
    const Case cases[] = {
        {"wipeleft", 1.0, 0.0},
        {"wiperight", -1.0, 0.0},
        {"wipeup", 0.0, 1.0},
        {"wipedown", 0.0, -1.0},
        {"wipetl", 1.0, 1.0},
        {"wipetr", -1.0, 1.0},
        {"wipebr", -1.0, -1.0},
        {"wipebl", 1.0, -1.0},
    };
    for (const Case& c : cases) {
        const TransitionSpec s = transition::defaultSpec(QString::fromLatin1(c.type));
        const transition::State start = transition::evaluate(s, 0.0);
        QVERIFY(qAbs(start.dxFront - c.dx) < 1e-9);
        QVERIFY(qAbs(start.dyFront - c.dy) < 1e-9);
        QCOMPARE(start.aFront, 1.0);
        const transition::State end = transition::evaluate(s, 1.0);
        QVERIFY(qAbs(end.dxFront) < 1e-9);
        QVERIFY(qAbs(end.dyFront) < 1e-9);
    }
}

void TestTransitions::easingAppliesOnlyToTransforms() {
    // Alpha continua linear mesmo quando o spec pede easing suave (o `fade` do
    // ffmpeg é linear). Para zoom/spin, só a escala/rotação sentem a curva.
    TransitionSpec zoom = transition::defaultSpec(QStringLiteral("zoom"));
    const transition::State z = transition::evaluate(zoom, 0.25);
    QVERIFY(qAbs(z.aFront - 0.25) < 1e-9);
    const double e = transition::eased(0.25, transition::EaseSmooth);
    QVERIFY(qAbs(z.sFront - (1.0 + 0.3 * (1.0 - e))) < 1e-9);

    // Ease-in/out existem e batem nos extremos.
    QCOMPARE(transition::eased(0.0, transition::EaseIn), 0.0);
    QCOMPARE(transition::eased(1.0, transition::EaseIn), 1.0);
    QCOMPARE(transition::eased(0.0, transition::EaseOut), 0.0);
    QCOMPARE(transition::eased(1.0, transition::EaseOut), 1.0);
    QVERIFY(transition::eased(0.25, transition::EaseIn)
            < transition::eased(0.25, transition::EaseLinear));
    QVERIFY(transition::eased(0.25, transition::EaseOut)
            > transition::eased(0.25, transition::EaseLinear));
}

void TestTransitions::blurFractionClamps() {
    QCOMPARE(transition::blurFraction(-1.0), 0.0);
    QCOMPARE(transition::blurFraction(0.0), 0.0);
    QVERIFY(qAbs(transition::blurFraction(0.5) - 0.009) < 1e-9);
    QVERIFY(qAbs(transition::blurFraction(2.0) - 0.018) < 1e-9);
}

void TestTransitions::unknownTypeFallsBackToDissolve() {
    TransitionSpec s;
    s.type = QStringLiteral("from-a-newer-version");
    const transition::State st = transition::evaluate(s, 0.4);
    QVERIFY(qAbs(st.aFront - 0.4) < 1e-9);
    QCOMPARE(st.sFront, 1.0);
    QCOMPARE(st.blurBack, 0.0);
}

void TestTransitions::easingExprIsWellFormed() {
    // A expressão precisa ser não-vazia e conter a variável de progresso.
    for (int e = 0; e <= 3; ++e) {
        const QString expr = transition::easingExpr(QStringLiteral("t"), e);
        QVERIFY(!expr.isEmpty());
        QVERIFY(expr.contains(QStringLiteral("t")));
    }
    // Smooth easing produz uma expressão diferente da linear.
    QVERIFY(transition::easingExpr(QStringLiteral("p"), transition::EaseSmooth)
            != transition::easingExpr(QStringLiteral("p"), transition::EaseLinear));
}

QTEST_APPLESS_MAIN(TestTransitions)
#include "tst_transitions.moc"
