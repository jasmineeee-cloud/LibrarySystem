#pragma once
#include "../services/dataservice.h"
class QPrinter;
namespace ReportExport {
QString display(const QVariant &value);
QString csv(const TableData &data, const QString &title, const QString &conditions,
            const QString &scope);
QString html(const TableData &data, const QString &title, const QString &conditions,
             const QString &scope);
bool saveCsv(const QString &path, const TableData &data, const QString &title,
             const QString &conditions, const QString &scope, QString &error);
bool savePdf(const QString &path, const TableData &data, const QString &title,
             const QString &conditions, const QString &scope, QString &error);
void print(QPrinter *printer, const TableData &data, const QString &title,
           const QString &conditions, const QString &scope);
}
