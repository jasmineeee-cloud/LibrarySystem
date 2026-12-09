#pragma once
#include <QString>
namespace AppLog {
void initialize(const QString &directory = QString());
QString directory();
QString file();
void write(const QString &event, const QString &code = QString());
QString databaseFailure(const QString &event, const QString &detail);
}
