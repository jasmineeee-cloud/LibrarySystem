#pragma once
#include "dataservice.h"
#include <QVariantMap>
struct RevisionResult {
    bool success = false;
    QString message;
    qint64 id = 0;
};
class RevisionService {
  public:
    explicit RevisionService(const Session &session) : m_session(session) {}
    TableData list(const QString &kind);
    QVariantMap form(const QString &kind, qint64 id, QString &error);
    RevisionResult save(const QString &kind, qint64 id, const QVariantMap &values);
    RevisionResult remove(const QString &kind, qint64 id);
    RevisionResult remind(qint64 loanId);
    RevisionResult publishDepartment(const QString &department);
    RevisionResult lockOverdue(qint64 loanId);
    RevisionResult markRead(qint64 id);
    TableData advancedCatalog(const QVariantMap &filter);
    bool authorize(QString &error, bool admin = false);

  private:
    TableData query(const QString &sql, const QStringList &headers,
                    const QList<QVariant> &args = {});
    RevisionResult fail(const QString &error);
    Session m_session;
    Database m_database;
};
