#pragma once
#include "../services/dashboardservice.h"
#include <QWidget>
#include <QFutureWatcher>
#include <functional>
class QLabel;
class QVBoxLayout;
class QGridLayout;
class QTableWidget;
class DashboardChart;
class DashboardWidget : public QWidget {
  public:
    DashboardWidget(const Session &, std::function<void(const QString &)>,
                    QWidget *parent = nullptr);
    void refresh();
    void invalidate();

  private:
    void start();
    void render(const DashboardData &);
    Session session;
    std::function<void(const QString &)> action;
    QFutureWatcher<DashboardData> *watcher;
    quint64 generation = 0, runningGeneration = 0;
    bool active = false, pending = false, running = false;
    QVector<QLabel *> values, names;
    QLabel *status, *noticeOne, *noticeTwo, *quota, *pressure, *missing, *monthBorrow, *monthReturn,
        *idle;
    QTableWidget *recent;
    QVBoxLayout *announcements;
    DashboardChart *chart;
};
