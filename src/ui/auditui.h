#pragma once
#include "../core/session.h"
class QWidget;
namespace AuditUi {
bool confirm(Session &, const QString &, const QString &, QWidget *);
void show(const Session &, QWidget *);
}
