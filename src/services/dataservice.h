#pragma once
#include "../core/database.h"
#include "../core/session.h"
#include <QVariant>
#include <QVector>
#include <QDate>

struct ReportFilter {
    QString readerKeyword, bookKeyword, status;
    QDate from, to; // Both invalid = all dates; otherwise both endpoints are inclusive.
};

struct PageRequest {
    int index = 0;
    int size = 0;
}; // size 0 preserves the unpaged API.
struct TableData {
    TableData() = default;
    TableData(bool ok, QString message, QStringList columns, QVector<QVector<QVariant>> records,
              int total = 0)
        : success(ok), error(std::move(message)), headers(std::move(columns)),
          rows(std::move(records)), totalRows(total) {}
    bool success = false;
    QString error;
    QStringList headers;
    QVector<QVector<QVariant>> rows;
    int totalRows = 0;
    QStringList metricHeaders;
    QVector<QVariant> metricValues;
    QString queueWarning;
};
class DataService {
  public:
    explicit DataService(const Session &session) : m_session(session) {}
    TableData load(const QString &resource, const QString &search = QString(),
                   bool includeWithdrawn = false, bool includeClosed = false,
                   PageRequest page = {});
    TableData overview();
    TableData report(const QString &resource, const ReportFilter &filter = {},
                     PageRequest page = {});
    TableData exportData(const QString &resource, const QString &search, bool withdrawn,
                         bool closed, const ReportFilter &filter, PageRequest page = {});

  private:
    bool authorize(QString &error);
    TableData query(const QString &sql, const QList<QVariant> &values = {});
    Session m_session;
    QString m_resource;
    PageRequest m_page;
    bool m_exporting = false;
    Database m_database;
};
