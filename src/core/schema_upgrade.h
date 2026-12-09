#pragma once
#include <QSqlDatabase>
bool ensureSchema(QSqlDatabase db, QString &error);
