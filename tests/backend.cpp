#include <QCoreApplication>
#include "reliabilitytests.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QTimer>
#include <QEventLoop>
#include <QThread>
#include <QThreadPool>
#include <atomic>
#include <cstdio>
#include "../src/core/audit.h"
void runRecommendationTests();
void runDemandTests();
void runDashboardTests();
void runNavigationTests();
#include "../src/core/authservice.h"
#include "../src/services/bookservice.h"
#include "../src/services/readerservice.h"
#include "../src/services/revisionservice.h"
#include "../src/backup/backupservice.h"
#include "../src/core/asyncquery.h"
#include <QTemporaryDir>
int passed = 0, failed = 0;
void check(bool ok, const char *name) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    fflush(stdout);
    ok ? ++passed : ++failed;
}
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    app.setApplicationName("LibraryBackendTests");
    if (qEnvironmentVariable("LIBRARY_TEST_MODE") != "1" ||
        !qEnvironmentVariable("LIBRARY_DATABASE").startsWith("library_test_") ||
        (!qEnvironmentVariable("LIBRARY_DSN").contains("SERVER=127.0.0.1;PORT=") ||
         qEnvironmentVariable("LIBRARY_DSN").contains("PORT=3306;"))) {
        fprintf(
            stderr,
            "Refusing non-isolated execution. Use scripts/test-backend.ps1 with an isolated port.\n");
        return 3;
    }

    Database database;
    QString error;
    check(database.open(&error), "isolated database opens");
    if (!error.isEmpty())
        return 2;
    auto db = database.connection();
    auto sql = [&](const QString &s) {
        QSqlQuery q(db);
        bool ok = q.exec(s);
        if (!ok)
            fprintf(stderr, "SQL test setup error: %s\n", qPrintable(q.lastError().text()));
        return ok;
    };
    auto scalar = [&](const QString &s) {
        QSqlQuery q(db);
        if (!q.exec(s) || !q.next())
            return QVariant();
        return q.value(0);
    };
    Session admin;
    admin.userId = 1;
    admin.role = "admin";
    admin.username = "admin";
    Session reader;
    reader.userId = 2;
    reader.readerId = 1;
    reader.role = "reader";
    const QString password = "BackendTest-Only123!", hash = AuthService::hashPassword(password);
    QSqlQuery set(db);
    set.prepare("UPDATE users SET password_hash=? WHERE id=1");
    set.addBindValue(hash);
    check(set.exec(), "set isolated administrator password");
    set.finish();
    check(Audit::install(db, admin), "install audit as real administrator");
    check(!Audit::install(db, reader), "reader cannot install audit");
    Session forged = reader;
    forged.role = "admin";
    check(!Audit::install(db, forged), "forged role rejected");
    check(!Audit::list(reader, QDate::currentDate(), QDate::currentDate(), {}, {}).success,
          "reader cannot inspect audit");
    check(
        !Audit::list(admin, QDate::currentDate(), QDate::currentDate().addDays(-1), {}, {}).success,
        "inverted dates rejected");
    check(!Audit::append(db, admin, "invalid action", "1"), "invalid action rejected");
    check(db.transaction(), "begin audit transaction");
    check(Audit::append(db, admin, "test.rollback", "1"), "append inside transaction");
    db.rollback();
    check(scalar("SELECT COUNT(*) FROM audit_log WHERE action='test.rollback'").toInt() == 0,
          "rollback removes audit");
    BookRecord book;
    book.catalogNo = "ASYNC-AUDIT-01";
    book.title = "Backend fixture";
    book.author = "Fixture";
    book.publisher = "Fixture";
    book.categoryId = 1;
    const auto created = BookService(admin).saveBook(book);
    check(created.success, "book mutation committed");
    check(scalar("SELECT COUNT(*) FROM audit_log WHERE action='book.write' AND object_ref='" +
                 QString::number(created.id) + "'")
                  .toInt() == 1,
          "successful mutation has receipt");
    check(
        sql("CREATE TRIGGER test_reject_audit BEFORE INSERT ON audit_log FOR EACH ROW SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT='backend rejection'"),
        "inject audit write failure");
    book.catalogNo = "AUDIT-ROLLBACK";
    check(!BookService(admin).saveBook(book).success, "audit failure blocks mutation");
    check(scalar("SELECT COUNT(*) FROM books WHERE catalog_no='AUDIT-ROLLBACK'").toInt() == 0,
          "audit failure rolls back business row");
    check(sql("DROP TRIGGER test_reject_audit"), "remove failure injection");
    check(!BookService(admin).withdrawBook(created.id).success,
          "withdraw requires fresh confirmation");
    check(!ReaderService(admin).closeReader(6).success, "reader closure requires confirmation");
    check(Audit::issue(admin, "incorrect", "book.withdraw", QString::number(created.id)).isEmpty(),
          "wrong password denied");
    check(Audit::issue(forged, password, "book.withdraw", "1").isEmpty(),
          "forged administrator denied grant");
    auto grant = [&](const QString &a, const QString &o) {
        Session s = admin;
        s.confirmationToken = Audit::issue(admin, password, a, o);
        return s;
    };
    auto confirmed = grant("book.withdraw", QString::number(created.id));
    check(!confirmed.confirmationToken.isEmpty(), "correct password issues confirmation");
    check(!Audit::consume(db, confirmed, "reader.close", QString::number(created.id)),
          "confirmation bound to action");
    check(!Audit::consume(db, confirmed, "book.withdraw", QString::number(created.id)),
          "mismatched attempt consumes token");
    confirmed = grant("book.withdraw", QString::number(created.id));
    check(!Audit::consume(db, confirmed, "book.withdraw", "999999"),
          "confirmation bound to object");
    confirmed = grant("test.consume", "1");
    check(Audit::consume(db, confirmed, "test.consume", "1"), "correct confirmation accepted");
    check(!Audit::consume(db, confirmed, "test.consume", "1"), "confirmation cannot replay");
    auto older = grant("test.consume", "1");
    auto newer = grant("test.consume", "1");
    check(!Audit::consume(db, older, "test.consume", "1"),
          "new confirmation invalidates previous grant");
    check(Audit::consume(db, newer, "test.consume", "1"), "latest confirmation valid");
    confirmed = grant("test.consume", "1");
    check(sql("UPDATE users SET status='disabled' WHERE id=1"), "disable fixture administrator");
    check(!Audit::consume(db, confirmed, "test.consume", "1"),
          "disabled account invalidates confirmation");
    sql("UPDATE users SET status='active' WHERE id=1");
    confirmed = grant("test.consume", "1");
    sql("UPDATE users SET password_hash='changed' WHERE id=1");
    check(!Audit::consume(db, confirmed, "test.consume", "1"),
          "password change invalidates confirmation");
    set.prepare("UPDATE users SET password_hash=? WHERE id=1");
    set.addBindValue(hash);
    set.exec();
    set.finish();
    confirmed = grant("book.withdraw", QString::number(created.id));
    check(BookService(confirmed).withdrawBook(created.id).success, "confirmed withdrawal commits");
    check(!BookService(confirmed).withdrawBook(created.id).success,
          "protected service rejects reused confirmation");
    auto listed = Audit::list(admin, QDate::currentDate().addDays(-1),
                              QDate::currentDate().addDays(1), "book.write", "1");
    check(listed.success && listed.rows.size() == 2, "exact action and actor filter");
    check(listed.headers.size() == 6, "audit exposes metadata only");
    check(!Audit::list(admin, QDate::currentDate(), QDate::currentDate(), {}, "1 OR 1=1").success,
          "invalid actor filter rejected");
    check(!BackupService(admin).restore("missing.json", "library_restore_test").success,
          "restore requires confirmation before creating database");

    RevisionService management(admin);
    auto account = management.save("account", 0,
                                   {{"username", "backend_added_admin"},
                                    {"password", "NewBackend-123!"},
                                    {"confirmation", "NewBackend-123!"},
                                    {"status", "active"}});
    check(account.success, "create additional administrator with audit");
    QVariantMap reset = {{"username", "backend_added_admin"},
                         {"password", "ResetBackend-123!"},
                         {"confirmation", "ResetBackend-123!"},
                         {"status", "disabled"}};
    check(!management.save("account", account.id, reset).success,
          "administrator reset and disable require confirmation");
    confirmed = grant("account.protect", QString::number(account.id));
    check(RevisionService(confirmed).save("account", account.id, reset).success,
          "confirmed administrator reset and disable");
    check(!AuthService::authenticate("backend_added_admin", "ResetBackend-123!").success,
          "disabled account cannot authenticate");
    check(!management.lockOverdue(1).success, "overdue locking also requires confirmation");
    QTemporaryDir files("test-runs/backend-files-XXXXXX");
    const QString backupPath = files.path() + "/backend.json";
    check(BackupService(admin).backup(backupPath).success, "headless backup creation");
    const QString target = "library_restore_backend";
    confirmed = grant("database.restore", target);
    const auto restored = BackupService(confirmed).restore(backupPath, target);
    check(restored.success, "confirmed restore into new isolated database");
    check(scalar("SELECT COUNT(*) FROM `" + target + "`.books").toInt() ==
              scalar("SELECT COUNT(*) FROM books").toInt(),
          "restored business rows match source");
    check(scalar(
              "SELECT COUNT(*) FROM audit_log WHERE action='restore.started' AND outcome='started'")
                  .toInt() == 1,
          "restore start receipt stays in source database");
    check(
        scalar(
            "SELECT COUNT(*) FROM audit_log WHERE action='restore.completed' AND outcome='success'")
                .toInt() == 1,
        "restore completion receipt in source database");
    check(scalar("SELECT COUNT(*) FROM `" + target + "`.audit_log").toInt() == 0,
          "restore never rewinds or copies audit history");
    confirmed = grant("database.restore", target);
    check(!BackupService(confirmed).restore(backupPath, target).success,
          "existing restore target remains protected");
    check(
        scalar("SELECT COUNT(*) FROM audit_log WHERE action='restore.failed' AND outcome='failed'")
                .toInt() == 1,
        "failed restore has correct outcome");
    // Import old schema without audit: queries remain usable; covered writes fail closed.
    check(sql("RENAME TABLE audit_log TO audit_test_saved"), "simulate pre-audit database");
    book.catalogNo = "MISSING-AUDIT";
    check(!BookService(admin).saveBook(book).success, "missing audit table blocks write");
    check(scalar("SELECT COUNT(*) FROM books WHERE catalog_no='MISSING-AUDIT'").toInt() == 0,
          "missing audit table leaves no business row");
    check(sql("RENAME TABLE audit_test_saved TO audit_log"), "restore isolated audit table");
    {
        AsyncQuery queue;
        std::atomic<int> jobs{0};
        int callbacks = 0, ticks = 0, value = 0;
        QEventLoop loop;
        QTimer timer;
        timer.setInterval(10);
        QObject::connect(&timer, &QTimer::timeout, &loop, [&]() { ++ticks; });
        timer.start();
        queue.submit(
            [&]() {
                ++jobs;
                QThread::msleep(180);
                return TableData{};
            },
            [&](const TableData &) {
                ++callbacks;
                value = 1;
            });
        queue.submit(
            [&]() {
                ++jobs;
                return TableData{};
            },
            [&](const TableData &) {
                ++callbacks;
                value = 2;
            });
        queue.submit(
            [&]() {
                ++jobs;
                return TableData{};
            },
            [&](const TableData &) {
                ++callbacks;
                value = 3;
                loop.quit();
            });
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);
        loop.exec();
        check(ticks >= 5, "event loop responsive during background query");
        check(jobs == 2, "queue executes running and latest pending only");
        check(callbacks == 1 && value == 3, "stale results cannot replace latest result");
    }
    {
        AsyncQuery queue;
        int callbacks = 0;
        QEventLoop loop;
        queue.submit(
            []() {
                QThread::msleep(70);
                return TableData{};
            },
            [&](const TableData &) { ++callbacks; });
        queue.invalidate();
        QTimer::singleShot(180, &loop, &QEventLoop::quit);
        loop.exec();
        check(callbacks == 0, "navigation invalidates outstanding result");
    }
    {
        int callbacks = 0;
        QEventLoop loop;
        auto *queue = new AsyncQuery;
        queue->submit(
            []() {
                QThread::msleep(50);
                return TableData{};
            },
            [&](const TableData &) { ++callbacks; });
        delete queue;
        QTimer::singleShot(150, &loop, &QEventLoop::quit);
        loop.exec();
        check(callbacks == 0, "destroyed owner receives no callback");
    }
    {
        AsyncQuery queue;
        QEventLoop loop;
        bool recovered = false;
        queue.submit([]() -> TableData { throw 1; },
                     [&](const TableData &r) {
                         recovered = !r.success && !r.error.isEmpty();
                         loop.quit();
                     });
        QTimer::singleShot(1000, &loop, &QEventLoop::quit);
        loop.exec();
        check(recovered, "worker exception becomes query error");
    }

    {
        AsyncQuery queue;
        QEventLoop loop;
        TableData result;
        queue.submit(
            [admin]() {
                DataService service(admin);
                return service.load("catalog");
            },
            [&](const TableData &r) {
                result = r;
                loop.quit();
            });
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);
        loop.exec();
        check(result.success && !result.rows.isEmpty(),
              "database query uses worker-owned connection");
    }
    runRecommendationTests();
    runDemandTests();
    runDashboardTests();
    runNavigationTests();
    if (qEnvironmentVariable("LIBRARY_SCALE_TEST") == "1") {
        runReliabilityTests(admin, qEnvironmentVariable("LIBRARY_SCALE_OUTPUT"),
                            [](const char *name, bool ok) { check(ok, name); });
    }
    QThreadPool::globalInstance()->waitForDone();
    printf("Backend checks: %d passed, %d failed; QCoreApplication only, no pages created.\n",
           passed, failed);
    return failed ? 1 : 0;
}
