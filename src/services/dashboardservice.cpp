#include "dashboardservice.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDateTime>
DashboardData DashboardService::load() {
    DashboardData out;
    // Reuse the existing live account/reader authorization before reading a dashboard.
    DataService permission(session);
    auto overview = permission.overview();
    if (!overview.success) {
        out.error = overview.error;
        return out;
    }
    Database database;
    if (!database.open(&out.error))
        return out;
    auto db = database.connection();
    QSqlQuery q(db);
    auto run = [&](const QString &sql, const QList<QVariant> &args = QList<QVariant>{}) {
        if (!q.prepare(sql))
            return false;
        for (const auto &v : args)
            q.addBindValue(v);
        return q.exec();
    };
    if (!q.exec("SET TRANSACTION ISOLATION LEVEL REPEATABLE READ") || !db.transaction()) {
        out.error = "无法开始首页查询，请重试。";
        return out;
    }
    auto fail = [&]() {
        db.rollback();
        DashboardData result;
        result.error = "首页读取失败，请刷新重试；未显示不完整统计。";
        return result;
    };
    auto scalar = [&](const QString &sql, const QList<QVariant> &args = QList<QVariant>{}) {
        if (!run(sql, args) || !q.next())
            return QVariant();
        const auto value = q.value(0);
        q.finish();
        return value;
    };
    if (!run("SELECT NOW()") || !q.next())
        return fail();
    out.snapshot = q.value(0).toDateTime();
    q.finish();
    QString department;
    if (session.isAdmin()) {
        if (!run(
                "SELECT (SELECT COUNT(*) FROM books WHERE status='active'),(SELECT COUNT(*) FROM loans WHERE returned_at IS NULL),(SELECT COUNT(*) FROM reservations WHERE status='waiting' OR (status='notified' AND pickup_deadline>NOW())),(SELECT COUNT(*) FROM loans WHERE returned_at IS NULL AND due_at<NOW()),(SELECT COUNT(*) FROM reservations WHERE status='notified' AND pickup_deadline>NOW())") ||
            !q.next())
            return fail();
        out.metricNames = {"在馆书目", "当前借阅", "有效预约", "超期未还"};
        for (int i = 0; i < 4; ++i)
            out.metricValues << q.value(i).toString();
        out.current = q.value(1).toInt();
        out.overdue = q.value(3).toInt();
        out.pickup = q.value(4).toInt();
        q.finish();
        const auto pressure = scalar(
            "SELECT COUNT(*) FROM (SELECT r.book_id FROM reservations r JOIN books b ON b.id=r.book_id JOIN v_book_catalog v ON v.book_id=b.id WHERE b.status='active' AND v.available_copies=0 AND (r.status='waiting' OR (r.status='notified' AND r.pickup_deadline>NOW())) GROUP BY r.book_id) x");
        if (!pressure.isValid())
            return fail();
        out.pressure = pressure.toInt();
        const auto idle = scalar(
            "SELECT COUNT(*) FROM books b WHERE b.status='active' AND EXISTS(SELECT 1 FROM book_copies c WHERE c.book_id=b.id AND c.status='circulating') AND NOT EXISTS(SELECT 1 FROM loans l JOIN book_copies c ON c.id=l.copy_id WHERE c.book_id=b.id AND (l.returned_at IS NULL OR l.borrowed_at>=DATE_SUB(NOW(),INTERVAL 90 DAY))) AND NOT EXISTS(SELECT 1 FROM reservations r WHERE r.book_id=b.id AND ((r.status='waiting' OR (r.status='notified' AND r.pickup_deadline>NOW())) OR (r.reserved_at>=DATE_SUB(NOW(),INTERVAL 90 DAY) AND r.status<>'cancelled')))");
        if (!idle.isValid())
            return fail();
        out.idle = idle.toInt();
        const auto missing =
            scalar("SELECT COUNT(*) FROM books WHERE status='active' AND price IS NULL");
        if (!missing.isValid())
            return fail();
        out.missingPrices = missing.toInt();
    } else if (!session.isGuest()) {
        if (!run(
                "SELECT r.department,rt.max_loans FROM readers r JOIN reader_types rt ON rt.id=r.reader_type_id WHERE r.id=? AND r.user_id=?",
                {session.readerId, session.userId}) ||
            !q.next())
            return fail();
        department = q.value(0).toString();
        out.limit = q.value(1).toInt();
        q.finish();
        if (!run(
                "SELECT (SELECT COUNT(*) FROM loans WHERE reader_id=? AND returned_at IS NULL),(SELECT COUNT(*) FROM reservations WHERE reader_id=? AND (status='waiting' OR (status='notified' AND pickup_deadline>NOW()))),(SELECT COUNT(*) FROM loans WHERE reader_id=? AND returned_at IS NULL AND due_at>=NOW() AND due_at<=DATE_ADD(NOW(),INTERVAL 3 DAY)),(SELECT COUNT(*) FROM loans WHERE reader_id=? AND borrowed_at>=DATE_FORMAT(NOW(),'%Y-%m-01') AND borrowed_at<=NOW()),(SELECT COUNT(*) FROM loans WHERE reader_id=? AND returned_at IS NULL AND due_at<NOW()),(SELECT COUNT(*) FROM reservations WHERE reader_id=? AND status='notified' AND pickup_deadline>NOW())",
                {session.readerId, session.readerId, session.readerId, session.readerId,
                 session.readerId, session.readerId}) ||
            !q.next())
            return fail();
        out.metricNames = {"当前借阅", "有效预约", "即将到期", "本月借阅"};
        for (int i = 0; i < 4; ++i)
            out.metricValues << q.value(i).toString();
        out.current = q.value(0).toInt();
        out.nearDue = q.value(2).toInt();
        out.monthBorrow = q.value(3).toInt();
        out.overdue = q.value(4).toInt();
        out.pickup = q.value(5).toInt();
        q.finish();
    } else {
        if (!run(
                "SELECT (SELECT COUNT(*) FROM books WHERE status='active'),(SELECT COALESCE(SUM(available_copies),0) FROM v_book_catalog),(SELECT COUNT(*) FROM announcements WHERE department=''),'只读'") ||
            !q.next())
            return fail();
        out.metricNames = {"在馆书目", "闲置实体册", "公开公告", "访问模式"};
        for (int i = 0; i < 4; ++i)
            out.metricValues << q.value(i).toString();
        q.finish();
    }
    if (!session.isGuest()) {
        const QString scope = session.isAdmin() ? QString() : " AND reader_id=?";
        QList<QVariant> args;
        if (!session.isAdmin())
            args = {session.readerId, session.readerId};
        if (!run(
                "SELECT happened,event,result FROM (SELECT borrowed_at happened,'借出登记' event,'已完成' result FROM loans WHERE borrowed_at<=NOW()" +
                    scope +
                    " UNION ALL SELECT returned_at,'归还登记','已完成' FROM loans WHERE returned_at IS NOT NULL AND returned_at<=NOW()" +
                    scope + ") x ORDER BY happened DESC,event LIMIT 4",
                args))
            return fail();
        out.recent.headers = {"时间", "业务", "结果"};
        while (q.next())
            out.recent.rows << QVector<QVariant>{q.value(0), q.value(1), q.value(2)};
        if (q.lastError().isValid())
            return fail();
        q.finish();
        out.recent.success = true;
        if (session.isAdmin()) {
            if (!run(
                    "SELECT (SELECT COUNT(*) FROM loans WHERE borrowed_at>=DATE_FORMAT(NOW(),'%Y-%m-01') AND borrowed_at<=NOW()),(SELECT COUNT(*) FROM loans WHERE returned_at>=DATE_FORMAT(NOW(),'%Y-%m-01') AND returned_at<=NOW())") ||
                !q.next())
                return fail();
            out.monthBorrow = q.value(0).toInt();
            out.monthReturn = q.value(1).toInt();
            q.finish();
            if (!run(
                    "SELECT month,SUM(borrowed),SUM(returned) FROM (SELECT DATE_FORMAT(borrowed_at,'%Y-%m') month,COUNT(*) borrowed,0 returned FROM loans WHERE borrowed_at>=DATE_SUB(DATE_FORMAT(NOW(),'%Y-%m-01'),INTERVAL 5 MONTH) AND borrowed_at<=NOW() GROUP BY month UNION ALL SELECT DATE_FORMAT(returned_at,'%Y-%m'),0,COUNT(*) FROM loans WHERE returned_at>=DATE_SUB(DATE_FORMAT(NOW(),'%Y-%m-01'),INTERVAL 5 MONTH) AND returned_at<=NOW() GROUP BY DATE_FORMAT(returned_at,'%Y-%m')) x GROUP BY month ORDER BY month"))
                return fail();
            out.monthly.headers = {"月份", "借出", "归还"};
            while (q.next())
                out.monthly.rows << QVector<QVariant>{q.value(0), q.value(1), q.value(2)};
            if (q.lastError().isValid())
                return fail();
            q.finish();
            out.monthly.success = true;
        }
    }
    QString visibility = session.isAdmin()   ? QString()
                         : session.isGuest() ? " WHERE department=''"
                                             : " WHERE department='' OR department=?";
    QList<QVariant> args;
    if (!session.isGuest() && !session.isAdmin())
        args << department;
    if (!run("SELECT title,created_at FROM announcements" + visibility +
                 " ORDER BY created_at DESC,id DESC LIMIT 3",
             args))
        return fail();
    out.announcements.headers = {"公告", "时间"};
    while (q.next())
        out.announcements.rows << QVector<QVariant>{q.value(0), q.value(1)};
    if (q.lastError().isValid())
        return fail();
    q.finish();
    out.announcements.success = true;
    if (!db.commit())
        return fail();
    out.success = true;
    return out;
}
