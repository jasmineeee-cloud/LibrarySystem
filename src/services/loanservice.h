#pragma once
#include "../core/database.h"
#include "../core/session.h"
struct LoanResult {
    bool success = false;
    QString message;
    qint64 id = 0;
};
// Circulation is performed by a librarian; readers can view their own history.
class LoanService {
  public:
    explicit LoanService(const Session &session) : m_session(session) {}
    LoanResult borrow(const QString &readerNo, const QString &barcode,
                      qint64 expectedReservation = 0);
    LoanResult pickup(qint64 reservationId, const QString &barcode);
    LoanResult selfBorrow(const QString &catalogNo);
    LoanResult returnLoan(qint64 loanId);

  private:
    bool authorize(QString &error);
    LoanResult fail(const QString &message);
    LoanResult finish(qint64 id, const QString &message);
    Session m_session;
    Database m_database;
    QString m_queryFailure;
};
