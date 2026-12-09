#pragma once
#include "../core/database.h"
#include "../services/dataservice.h"
#include "../core/session.h"
#include <QDateTime>

struct DemandParameters {
    int windowDays = 90, horizonDays = 30, maxPerTitle = 20;
    qint64 budgetCents = 1000000;
};
struct DemandRow {
    qint64 id = 0;
    QString code, title, category, advice;
    int circulating = 0, available = 0, borrowed = 0, overdue = 0, queue = 0, staleQueue = 0;
    int loans = 0, borrowers = 0, requests = 0, cancelled = 0, returnedSamples = 0;
    double averageDays = 0;
    qint64 priceCents = -1;
    int projectedDemand = 0, wanted = 0, allocated = 0, priority = 0;
    bool idle = false;
};
struct DemandReport {
    bool success = false;
    QString error, summary;
    QDateTime snapshot;
    QVector<DemandRow> rows;
    qint64 costCents = 0;
    int unknownPrices = 0;
};
struct AlternativeBook {
    QString code, title, category, reason;
    int available = 0, score = 0;
};
struct QueueInsight {
    bool success = false;
    QString error, code, title, state, estimate, assumptions;
    qint64 bookId = 0, reservationId = 0;
    QDateTime snapshot;
    int circulating = 0, available = 0, queue = 0, staleQueue = 0, position = 0, overdue = 0,
        samples = 0;
    int lowDays = -1, highDays = -1;
    bool canReserve = false, canCancel = false;
    QVector<AlternativeBook> alternatives;
};
class DemandService {
  public:
    explicit DemandService(const Session &s) : m_session(s) {}
    DemandReport analyze(const DemandParameters &parameters = {});
    QueueInsight queue(const QString &catalogNo);
    QString authorizeExport();
    static DemandReport plan(QVector<DemandRow> rows, const DemandParameters &);
    static TableData table(const DemandReport &report);

  private:
    bool authorize(QString &error, bool admin = false);
    Session m_session;
    Database m_database;
};
