#include "reliabilitytests.h"
#include "../src/core/database.h"
#include "../src/core/authservice.h"
#include "../src/services/loanservice.h"
#include "../src/services/circulationservice.h"
#include "../src/services/dataservice.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QSysInfo>
#include <QThread>
#include <QDateTime>
#include <QDir>
#include <QUuid>
#include <future>
#include <algorithm>

void runReliabilityTests(const Session &admin, const QString &output,
                         const std::function<void(const char *, bool)> &check) {
    Database database;
    QString error;
    if (!database.open(&error)) {
        check("reliability database", false);
        return;
    }
    auto db = database.connection();
    const auto prefix =
        "PR-" + QUuid::createUuid().toString(QUuid::WithoutBraces).remove('-').left(8);
    auto exec = [&](const QString &sql, const QList<QVariant> &args = QList<QVariant>{}) {
        QSqlQuery q(db);
        q.prepare(sql);
        for (const auto &a : args)
            q.addBindValue(a);
        return q.exec();
    };
    auto number = [&](const QString &sql) {
        QSqlQuery q(db);
        return q.exec(sql) && q.next() ? q.value(0).toLongLong() : qint64(-1);
    };
    auto cleanup = [&]() {
        exec("DROP TRIGGER IF EXISTS `" + prefix + "-fault`");
        exec(
            "DELETE FROM reservations WHERE reader_id IN(SELECT id FROM readers WHERE reader_no LIKE ?)",
            {prefix + "%"});
        exec("DELETE FROM loans WHERE reader_id IN(SELECT id FROM readers WHERE reader_no LIKE ?)",
             {prefix + "%"});
        exec(
            "DELETE FROM book_copies WHERE book_id IN(SELECT id FROM books WHERE catalog_no LIKE ?)",
            {prefix + "%"});
        exec("DELETE FROM books WHERE catalog_no LIKE ?", {prefix + "%"});
        exec("DELETE FROM readers WHERE reader_no LIKE ?", {prefix + "%"});
        exec("DELETE FROM users WHERE username LIKE ?", {prefix + "%"});
        exec("DELETE FROM reader_types WHERE name=?", {prefix});
    };
    bool ready = exec(
        "INSERT INTO reader_types(id,name,max_loans,loan_days,max_renewals,renewal_days,max_reservations) SELECT COALESCE(MAX(id),0)+1,?,1,30,1,15,3 FROM reader_types",
        {prefix});
    const auto type = number("SELECT MAX(id) FROM reader_types");
    QList<qint64> readers;
    QList<Session> sessions;
    const auto hash = AuthService::hashPassword("TestOnly@2026");
    for (int i = 0; i < 3 && ready; ++i) {
        auto name = prefix + QString::number(i);
        ready = exec("INSERT INTO users(username,password_hash,role) VALUES(?,?,'reader')",
                     {name, hash});
        auto user = number("SELECT LAST_INSERT_ID()");
        ready =
            ready &&
            exec(
                "INSERT INTO readers(user_id,reader_no,name,reader_type_id,department,valid_until) VALUES(?,?,?,?,?,DATE_ADD(CURRENT_DATE,INTERVAL 1 YEAR))",
                {user, name, name, type, "性能测试学院"});
        auto reader = number("SELECT LAST_INSERT_ID()");
        readers << reader;
        sessions << Session{user, reader, name, "reader", name};
    }
    for (int i = 0; i < 3 && ready; ++i) {
        ready = exec(
            "INSERT INTO books(catalog_no,title,author,publisher,category_id) VALUES(?,?,?,?,1)",
            {prefix + "-B" + QString::number(i), "并发演示图书", "演示作者", "演示出版社"});
        auto id = number("SELECT LAST_INSERT_ID()");
        ready =
            ready &&
            exec(
                "INSERT INTO book_copies(book_id,barcode,shelf_location,acquired_on) VALUES(?,?,?,CURRENT_DATE)",
                {id, prefix + "-C" + QString::number(i), "测试架"});
    }
    check("reliability fixtures created", ready);
    if (!ready) {
        cleanup();
        return;
    }
    auto reset = [&]() {
        return exec("DELETE FROM reservations WHERE reader_id IN(?,?,?)",
                    {readers[0], readers[1], readers[2]}) &&
               exec("DELETE FROM loans WHERE reader_id IN(?,?,?)",
                    {readers[0], readers[1], readers[2]});
    };
    auto race = [&](std::function<LoanResult()> a, std::function<LoanResult()> b) {
        std::promise<void> start;
        auto gate = start.get_future().share();
        auto fa = std::async(std::launch::async, [=]() {
            gate.wait();
            return a();
        });
        auto fb = std::async(std::launch::async, [=]() {
            gate.wait();
            return b();
        });
        start.set_value();
        return qMakePair(fa.get(), fb.get());
    };
    for (int round = 0; round < 5; ++round) {
        reset();
        auto results =
            race([=]() { return LoanService(admin).borrow(sessions[0].username, prefix + "-C0"); },
                 [=]() { return LoanService(admin).borrow(sessions[1].username, prefix + "-C0"); });
        check("same copy race exactly one successful loan",
              int(results.first.success) + int(results.second.success) == 1 &&
                  number("SELECT COUNT(*) FROM loans WHERE reader_id IN(" +
                         QString::number(readers[0]) + "," + QString::number(readers[1]) +
                         ") AND returned_at IS NULL") == 1);
        reset();
        results =
            race([=]() { return LoanService(admin).borrow(sessions[0].username, prefix + "-C0"); },
                 [=]() { return LoanService(admin).borrow(sessions[0].username, prefix + "-C1"); });
        check("last quota race never exceeds reader limit",
              int(results.first.success) + int(results.second.success) == 1 &&
                  number("SELECT COUNT(*) FROM loans WHERE reader_id=" +
                         QString::number(readers[0]) + " AND returned_at IS NULL") == 1);
        const auto loan = results.first.success ? results.first.id : results.second.id;
        results = race([=]() { return LoanService(admin).returnLoan(loan); },
                       [=]() { return LoanService(admin).returnLoan(loan); });
        check("duplicate concurrent return succeeds only once",
              int(results.first.success) + int(results.second.success) == 1);
    }
    reset();
    const auto copy = number("SELECT id FROM book_copies WHERE barcode='" + prefix + "-C0'");
    const auto book = number("SELECT book_id FROM book_copies WHERE id=" + QString::number(copy));
    auto reservation = [&]() {
        exec(
            "INSERT INTO reservations(reader_id,book_id,status,pickup_deadline) VALUES(?,?,'notified',DATE_ADD(NOW(),INTERVAL 3 DAY))",
            {readers[0], book});
        return number("SELECT LAST_INSERT_ID()");
    };
    auto reservationId = reservation();
    auto pickup = race([=]() { return LoanService(admin).pickup(reservationId, prefix + "-C0"); },
                       [=]() { return LoanService(admin).pickup(reservationId, prefix + "-C0"); });
    check("concurrent pickup creates exactly one loan",
          int(pickup.first.success) + int(pickup.second.success) == 1 &&
              number("SELECT COUNT(*) FROM loans WHERE copy_id=" + QString::number(copy)) == 1);
    reset();
    auto initial = LoanService(admin).borrow(sessions[0].username, prefix + "-C0");
    auto renewalRace = race(
        [=]() {
            auto r = CirculationService(sessions[0]).renew(initial.id);
            return LoanResult{r.success, r.message, r.id};
        },
        [=]() {
            auto r = CirculationService(sessions[1]).reserve(prefix + "-B0");
            return LoanResult{r.success, r.message, r.id};
        });
    check("renew versus reservation serializes with consistent renewal count",
          initial.success && renewalRace.second.success &&
              number("SELECT renewal_count FROM loans WHERE id=" + QString::number(initial.id)) ==
                  int(renewalRace.first.success));
    reset();
    reservationId = reservation();
    bool trigger = exec(
        "CREATE TRIGGER `" + prefix +
        "-fault` BEFORE UPDATE ON reservations FOR EACH ROW SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT='test fault'");
    auto fault = LoanService(admin).pickup(reservationId, prefix + "-C0");
    exec("DROP TRIGGER IF EXISTS `" + prefix + "-fault`");
    check("injected failure rolls back loan and reservation together",
          trigger && !fault.success &&
              number("SELECT COUNT(*) FROM loans WHERE copy_id=" + QString::number(copy)) == 0 &&
              number("SELECT COUNT(*) FROM reservations WHERE id=" +
                     QString::number(reservationId) + " AND status='notified'") == 1);
    reset();
    reset();
    Database blocker;
    QString blockerError;
    bool blocked = blocker.open(&blockerError) && blocker.connection().transaction();
    QSqlQuery lock(blocker.connection());
    blocked = blocked &&
              lock.exec("SELECT id FROM books WHERE catalog_no='" + prefix + "-B0' FOR UPDATE") &&
              lock.next();
    lock.finish();
    auto waiting = std::async(std::launch::async, [=]() {
        return LoanService(admin).borrow(sessions[0].username, prefix + "-C0");
    });
    auto timedOut = waiting.get();
    blocker.connection().rollback();
    check("lock timeout gives actionable busy hint without partial loan",
          blocked && !timedOut.success && timedOut.message.contains("DB_BUSY") &&
              number("SELECT COUNT(*) FROM loans WHERE copy_id=" + QString::number(copy)) == 0);
    // Bulk synthetic data: only the isolated test database is ever used by this runner.
    exec("SET SESSION cte_max_recursion_depth=11000");
    ready = exec(
        "INSERT INTO books(catalog_no,title,author,publisher,category_id) WITH RECURSIVE n AS(SELECT 1 i UNION ALL SELECT i+1 FROM n WHERE i<10000) SELECT CONCAT(?,i),CONCAT('性能图书',i),'测试作者','测试出版社',1 FROM n",
        {prefix + "-P"});
    ready =
        ready &&
        exec(
            "INSERT INTO book_copies(book_id,barcode,shelf_location,acquired_on) SELECT id,CONCAT(catalog_no,'C'),'测试架',CURRENT_DATE FROM books WHERE catalog_no LIKE ?",
            {prefix + "-P%"});
    ready =
        ready &&
        exec(
            "INSERT INTO loans(reader_id,copy_id,borrowed_at,due_at,returned_at) SELECT ?,c.id,DATE_SUB(NOW(),INTERVAL 10 DAY),DATE_ADD(NOW(),INTERVAL 20 DAY),NOW() FROM book_copies c JOIN books b ON b.id=c.book_id WHERE b.catalog_no LIKE ?",
            {readers[2], prefix + "-P%"});
    ready =
        ready &&
        exec(
            "INSERT INTO loans(reader_id,copy_id,borrowed_at,due_at,returned_at) SELECT ?,?,DATE_SUB(NOW(),INTERVAL 10 DAY),DATE_ADD(NOW(),INTERVAL 20 DAY),NOW() FROM books WHERE catalog_no LIKE ?",
            {readers[2], copy, prefix + "-P%"});
    check("performance fixture has 10000 books and 20000 history rows", ready);
    if (!ready) {
        cleanup();
        return;
    }
    QJsonObject metrics{{"timestamp_utc", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                        {"os", QSysInfo::prettyProductName()},
                        {"architecture", QSysInfo::currentCpuArchitecture()},
                        {"logical_processors", QThread::idealThreadCount()},
                        {"qt", qVersion()},
                        {"warmup_per_query", 1},
                        {"timing", "warm sequential queries, not a production SLA"}};
    auto measure = [&](const QString &label, std::function<bool()> operation) {
        operation();
        QList<qint64> samples;
        bool success = true;
        for (int i = 0; i < 20; ++i) {
            QElapsedTimer timer;
            timer.start();
            success = operation() && success;
            samples << timer.nsecsElapsed() / 1000;
        }
        std::sort(samples.begin(), samples.end());
        qint64 sum = 0;
        for (auto n : samples)
            sum += n;
        metrics[label] = QJsonObject{{"samples", 20},
                                     {"mean_us", double(sum) / 20},
                                     {"median_us", double(samples[10])},
                                     {"max_us", double(samples.last())},
                                     {"success", success}};
        check(qPrintable(label), success);
        return double(sum) / 20;
    };
    DataService data(admin);
    auto capped = data.exportData("catalog", {}, false, false, {});
    check("all matching export rejects over 5000 rows without partial data",
          !capped.success && capped.rows.isEmpty() && capped.error.contains("5000"));
    measure("catalog_page_10000_books", [&]() {
        auto result = data.load("catalog", {}, false, false, {0, 20});
        return result.success && result.rows.size() == 20 && result.totalRows >= 10000;
    });
    measure("catalog_keyword_search", [&]() {
        auto result = data.load("catalog", "性能图书999", false, false, {0, 20});
        return result.success && !result.rows.isEmpty();
    });
    measure("loan_history_20000_rows", [&]() {
        auto result = data.report("loanhistory", {}, {0, 20});
        return result.success && result.rows.size() == 20;
    });
    measure("statistics_overview", [&]() { return data.report("stats_overview").success; });
    const QString activeSql = "SELECT id FROM loans WHERE copy_id=" + QString::number(copy) +
                              " AND returned_at IS NULL FOR UPDATE";
    auto lookup = [&]() {
        QSqlQuery q(db);
        if (!q.exec(activeSql))
            return false;
        while (q.next()) {
        }
        return true;
    };
    auto plan = [&]() {
        QJsonArray result;
        QSqlQuery q(db);
        if (q.exec("EXPLAIN " + activeSql))
            while (q.next())
                result.append(QJsonObject{{"table", q.value(2).toString()},
                                          {"possible_keys", q.value(5).toString()},
                                          {"key", q.value(6).toString()},
                                          {"rows", q.value(9).toString()}});
        return result;
    };
    metrics["plan_before"] = plan();
    auto before = measure("active_copy_lookup_before", lookup);
    bool indexed = exec("CREATE INDEX idx_loans_copy_returned ON loans(copy_id,returned_at)");
    check("candidate composite index created in isolated database", indexed);
    metrics["plan_after"] = plan();
    auto after = measure("active_copy_lookup_after", lookup);
    metrics["index_speedup"] = after > 0 ? before / after : 0;
    measure("active_copy_existing_unique_index", [&]() {
        QSqlQuery q(db);
        if (!q.exec("SELECT id FROM loans WHERE active_copy_id=" + QString::number(copy) +
                    " FOR UPDATE"))
            return false;
        while (q.next()) {
        }
        return true;
    });
    exec("DROP INDEX idx_loans_copy_returned ON loans");
    metrics["books_added"] = 10000;
    metrics["history_rows_added"] = 20000;
    metrics["database_engine"] = "MySQL 8.0.18, local isolated instance";
    QDir().mkpath(output);
    QFile report(output + "/performance.json");
    if (report.open(QIODevice::WriteOnly)) {
        report.write(QJsonDocument(metrics).toJson(QJsonDocument::Indented));
        report.close();
    }
    check("performance report written", QFile::exists(output + "/performance.json"));
    cleanup();
    check("reliability synthetic records removed",
          number("SELECT COUNT(*) FROM books WHERE catalog_no LIKE '" + prefix + "%'") == 0);
}
