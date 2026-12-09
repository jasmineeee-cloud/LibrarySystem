#pragma once
#include "session.h"
#include "../services/dataservice.h"
#include <QSqlDatabase>
namespace Audit {
bool install(QSqlDatabase, const Session &);
bool append(QSqlDatabase, const Session &, const QString &, const QString &,
            const QString &outcome = QStringLiteral("success"));
TableData list(const Session &, QDate, QDate, const QString &, const QString &);
QString issue(const Session &, const QString &, const QString &, const QString &);
bool consume(QSqlDatabase, const Session &, const QString &, const QString &);
}
