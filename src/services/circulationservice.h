#pragma once
#include "../core/database.h"
#include "../core/session.h"
#include <QDate>
#include <QVariant>

struct CirculationResult {
    bool success = false;
    QString message;
    qint64 id = 0;
};

class CirculationService {
  public:
    explicit CirculationService(const Session &session) : m_session(session) {}
    CirculationResult renew(qint64 loanId);
    CirculationResult reserve(const QString &catalogNo);
    CirculationResult cancel(qint64 reservationId);
    // Invoked on refresh and periodically while the application is open.
    // No background server is required: deadlines are checked again on pickup.
    CirculationResult refresh();
    // Caller owns a transaction and an exclusive book row lock.
    static bool syncBookLocked(QSqlDatabase db, qint64 bookId, QString &error);
    static bool availableLocked(QSqlDatabase db, qint64 bookId, int &count, QString &error);

  private:
    bool authorize(QString &error, bool lockAdmin = false);
    bool lockReader(qint64 id, bool requireEligible, QString &error);
    bool lockBook(qint64 id, QString &error);
    CirculationResult fail(const QString &message);
    CirculationResult finish(qint64 id, const QString &message);
    Session m_session;
    Database m_database;
};
