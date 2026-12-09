#pragma once
#include "../core/database.h"
#include "dataservice.h"
#include "../core/session.h"
#include <QDateTime>
struct DashboardData {
    bool success = false;
    QString error;
    QStringList metricNames, metricValues;
    int current = 0, limit = 0, nearDue = 0, overdue = 0, pickup = 0, pressure = 0, idle = 0,
        missingPrices = 0, monthBorrow = 0, monthReturn = 0;
    TableData recent, announcements, monthly;
    QDateTime snapshot;
};
class DashboardService {
  public:
    explicit DashboardService(const Session &s) : session(s) {}
    DashboardData load();

  private:
    Session session;
};
