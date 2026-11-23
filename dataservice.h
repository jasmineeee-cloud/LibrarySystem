#pragma once
#include "database.h"
#include "session.h"
#include <QVariant>
#include <QVector>
#include <QDate>

struct ReportFilter {
    QString readerKeyword,bookKeyword,status;
    QDate from,to; // Both invalid = all dates; otherwise both endpoints are inclusive.
};

struct TableData {
    bool success=false;
    QString error;
    QStringList headers;
    QVector<QVector<QVariant>> rows;
};
class DataService {
public:
    explicit DataService(const Session &session) : m_session(session) {}
    TableData load(const QString &resource,const QString &search=QString(),bool includeWithdrawn=false,bool includeClosed=false);
    TableData overview();
    TableData report(const QString &resource,const ReportFilter &filter={});
private:
    bool authorize(QString &error);
    TableData query(const QString &sql,const QList<QVariant> &values={});
    Session m_session;
    QString m_resource;
    Database m_database;
};
