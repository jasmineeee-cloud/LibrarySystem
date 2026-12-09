#pragma once
#include "../core/session.h"
#include <QVector>
struct NavigationEntry {
    QString title, key;
};
struct NavigationGroup {
    QString title;
    QVector<NavigationEntry> entries;
};
QVector<NavigationGroup> navigationGroups(const Session &, const QVector<NavigationEntry> &);
