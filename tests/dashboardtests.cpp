#include "../src/services/dashboardservice.h"
#include <QSqlQuery>
#include <QSqlError>
extern void check(bool, const char *);
void runDashboardTests() {
    Database database;
    QString error;
    check(database.open(&error), "dashboard isolated database opens");
    auto db = database.connection();
    auto scalar = [&](const QString &s) {
        QSqlQuery q(db);
        if (!q.exec(s) || !q.next())
            return QVariant();
        return q.value(0);
    };
    Session admin;
    admin.userId = 1;
    admin.role = "admin";
    Session reader;
    reader.userId = 2;
    reader.readerId = 1;
    reader.role = "reader";
    Session guest;
    guest.role = "guest";
    const auto audits = scalar("SELECT COUNT(*) FROM audit_log").toLongLong();
    auto a = DashboardService(admin).load();
    check(a.success && a.metricValues.size() == 4 && a.snapshot.isValid(),
          "administrator dashboard has live four metrics and snapshot");
    check(a.metricValues.value(0).toInt() ==
              scalar("SELECT COUNT(*) FROM books WHERE status='active'").toInt(),
          "dashboard book metric matches real database");
    check(a.current == scalar("SELECT COUNT(*) FROM loans WHERE returned_at IS NULL").toInt(),
          "dashboard outstanding loans count is exact");
    check(
        a.overdue ==
            scalar("SELECT COUNT(*) FROM loans WHERE returned_at IS NULL AND due_at<NOW()").toInt(),
        "dashboard overdue count is exact");
    check(a.recent.rows.size() <= 4 && a.monthly.rows.size() <= 6,
          "dashboard recent and monthly results bounded");
    auto r = DashboardService(reader).load();
    check(r.success &&
              r.current ==
                  scalar("SELECT COUNT(*) FROM loans WHERE reader_id=1 AND returned_at IS NULL")
                      .toInt(),
          "reader dashboard uses own loans only");
    check(r.monthly.rows.isEmpty() && r.pressure == 0,
          "reader dashboard does not disclose administrative analytics");
    auto g = DashboardService(guest).load();
    check(g.success && g.recent.rows.isEmpty() && g.limit == 0 && g.metricValues.value(3) == "Ö»¶Á",
          "guest dashboard exposes public aggregates only");
    Session forged = reader;
    forged.readerId = 2;
    check(!DashboardService(forged).load().success, "dashboard rejects forged reader ownership");
    forged = reader;
    forged.role = "admin";
    check(!DashboardService(forged).load().success, "dashboard rejects forged administrator role");
    QSqlQuery q(db);
    q.exec(
        "INSERT INTO announcements(title,body,department) VALUES('Dashboard public fixture','Test',''),('Dashboard private fixture','Test','unrelated-private-department')");
    r = DashboardService(reader).load();
    g = DashboardService(guest).load();
    bool readerPrivate = false, guestPrivate = false;
    for (const auto &row : r.announcements.rows)
        readerPrivate |= row[0].toString() == "Dashboard private fixture";
    for (const auto &row : g.announcements.rows)
        guestPrivate |= row[0].toString() == "Dashboard private fixture";
    check(!readerPrivate && !guestPrivate,
          "dashboard preserves announcement department boundaries");
    check(scalar("SELECT COUNT(*) FROM audit_log").toLongLong() == audits,
          "dashboard queries do not write audit or business data");
    q.exec("UPDATE users SET status='disabled' WHERE id=2");
    check(!DashboardService(reader).load().success, "dashboard refuses disabled accounts");
    q.exec("UPDATE users SET status='active' WHERE id=2");
}
