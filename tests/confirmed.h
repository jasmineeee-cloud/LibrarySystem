#pragma once
#include "../src/core/audit.h"
// Only for fixtures created by tests/main.cpp; never bypasses production verification.
inline Session confirmedFixture(const Session &admin, const QString &action, qint64 id) {
    Session s = admin;
    s.confirmationToken = Audit::issue(admin, "VerifyTest@2026", action, QString::number(id));
    return s;
}
inline Session confirmedRestoreFixture(const Session &admin, const QString &target) {
    Session s = admin;
    s.confirmationToken = Audit::issue(admin, "VerifyTest@2026", "database.restore", target);
    return s;
}

#include <QWidget>
#include <QTableWidget>
#include <QElapsedTimer>
#include <QtTest/QTest>
inline void waitForFixtureTable(QWidget &window) {
    auto *table = window.findChild<QTableWidget *>("table");
    if (!table)
        return;
    QElapsedTimer timer;
    timer.start();
    while (!table->isEnabled() && timer.elapsed() < 15000)
        QTest::qWait(10);
}
