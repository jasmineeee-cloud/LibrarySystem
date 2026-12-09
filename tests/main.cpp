#include "confirmed.h"
#include <QApplication>
#include <QtTest/QTest>
#include <QSignalSpy>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QTableWidget>
#include <QListWidget>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QDir>
#include <QUuid>
#include <cstdio>
#include "../src/core/database.h"
#include "../src/core/authservice.h"
#include "../src/services/dataservice.h"
#include "../src/ui/loginwindow.h"
#include "../src/ui/mainwindow.h"
#include "../src/ui/theme.h"
#include "booktests.h"
#include "readertests.h"
#include "loantests.h"
#include "circulationtests.h"
#include "reporttests.h"
#include "managementtests.h"
#include "revisiontests.h"
#include "../src/core/connectionsettings.h"
#include "../src/ui/connectiondialog.h"
#include <QTemporaryDir>
#include <QComboBox>
#include <QPlainTextEdit>
#include <QTimer>
#include "../src/core/applog.h"
#include <QFile>
#include <QFileInfo>
#include <QDebug>
#include "../src/backup/backupservice.h"
#include "../src/backup/backupdialog.h"
#include "reliabilitytests.h"
#include "exporttests.h"
#include <QJsonDocument>
#include <QJsonObject>

int main(int argc, char **argv) {
    if (qEnvironmentVariable("LIBRARY_TEST_MODE") != "1" ||
        !qEnvironmentVariable("LIBRARY_DATABASE").startsWith("library_test_") ||
        qEnvironmentVariable("LIBRARY_DSN").isEmpty()) {
        fprintf(stderr,
                "Refusing integration tests: use scripts/test.ps1 with an isolated test server.\n");
        return 10;
    }
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    qRegisterMetaType<Session>();
    applyTheme(app);
    const QString images = app.arguments().value(1);
    if (!images.isEmpty())
        QDir().mkpath(images);
    int passed = 0, failed = 0;
    auto check = [&](const char *name, bool ok) {
        printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
        fflush(stdout);
        if (ok)
            ++passed;
        else
            ++failed;
    };
    auto snap = [&](QWidget &w, const QString &name) {
        QTest::qWait(120);
        if (!images.isEmpty())
            check(qPrintable(name), w.grab().save(images + "/" + name + ".png"));
    };
    {
        QTemporaryDir temporary;
        AppLog::initialize(temporary.path());
        qWarning().noquote() << "PWD=FakeSecret123; email=fake@example.invalid";
        AppLog::write("unsafe-input", "password=FakeSecret123");
        QFile log(AppLog::file());
        log.open(QIODevice::ReadOnly);
        auto text = log.readAll();
        log.close();
        check("diagnostic file records structured events",
              text.contains("application.start") && text.contains("qt.warning"));
        check("diagnostic does not persist passwords or personal text",
              !text.contains("FakeSecret123") && !text.contains("fake@example.invalid"));
        auto hint = AppLog::databaseFailure("test.access", "1045 access denied PWD=FakeSecret123");
        check("database error gives actionable hint and reference",
              hint.contains("ODBC") && hint.contains("DB_ACCESS") &&
                  !hint.contains("FakeSecret123"));
        check("missing DSN classified",
              AppLog::databaseFailure("test.dsn", "IM002 Data source name not found")
                  .contains("DSN_MISSING"));
        check("unreachable server classified",
              AppLog::databaseFailure("test.network", "2003 timeout").contains("DB_UNREACHABLE"));
        check("missing database classified",
              AppLog::databaseFailure("test.database", "1049 Unknown database")
                  .contains("DB_MISSING"));
        check("schema failure classified",
              AppLog::databaseFailure("test.schema", QString::fromUtf8("数据库缺少结构版本记录"))
                  .contains("DB_SCHEMA"));
        log.open(QIODevice::Append);
        log.write(QByteArray(1024 * 1024, 'x'));
        log.close();
        AppLog::write("test.rotation", "ok");
        check("diagnostic rotation bounds active log",
              QFileInfo::exists(AppLog::file() + ".1") &&
                  QFileInfo(AppLog::file()).size() < 1024 * 1024);
        AppLog::initialize(QFileInfo(images).absolutePath() + "/logs");
    }
    auto count = [&](Database &db, const QString &sql) {
        QSqlQuery q(db.connection());
        return q.exec(sql) && q.next() ? q.value(0).toInt() : -1;
    };
    {
        QTemporaryDir configDir;
        const auto oldConfig = qgetenv("LIBRARY_CONFIG_FILE");
        const auto oldDsn = qgetenv("LIBRARY_DSN");
        const auto oldDatabase = qgetenv("LIBRARY_DATABASE");
        qputenv("LIBRARY_CONFIG_FILE", (configDir.path() + "/connection.ini").toUtf8());
        qunsetenv("LIBRARY_DSN");
        qunsetenv("LIBRARY_DATABASE");
        check("fresh config not saved", !ConnectionSettings::configured());
        auto settings = ConnectionSettings::load();
        check("legacy default preserved",
              settings.dsn == "LibraryDSN" && settings.database == "library_db");
        settings.dsn = "ExampleDSN";
        settings.database = "library_test_config";
        QString configError;
        check("save valid configuration", settings.save(&configError));
        check("configuration round trip",
              ConnectionSettings::configured() && ConnectionSettings::load().dsn == "ExampleDSN" &&
                  ConnectionSettings::load().database == "library_test_config");
        settings.database = "library_db`; DROP DATABASE x";
        check("database identifier injection rejected",
              !settings.validate(&configError) && !settings.probe().isEmpty());
        settings.database = "library_test_config";
        settings.dsn = "";
        check("empty DSN rejected", !settings.validate(&configError));
        settings.dsn = "DRIVER=x;PWD=secret";
        check("credential string not persisted",
              !settings.save(&configError) && ConnectionSettings::load().dsn == "ExampleDSN");
        {
            ConnectionDialog configuration;
            check("configuration requires successful test before save",
                  !configuration.findChild<QPushButton *>("saveConnectionButton")->isEnabled());
            configuration.findChild<QLineEdit *>("connectionDatabase")->setText("bad-name;");
            QTest::mouseClick(configuration.findChild<QPushButton *>("testConnectionButton"),
                              Qt::LeftButton);
            check("invalid GUI database does not enable save",
                  !configuration.findChild<QPushButton *>("saveConnectionButton")->isEnabled());
            configuration.show();
            snap(configuration, "connection-settings");
            configuration.close();
        }
        qputenv("LIBRARY_DSN", oldDsn);
        qputenv("LIBRARY_DATABASE", oldDatabase);
        check("test environment overrides saved config",
              ConnectionSettings::load().dsn == QString::fromUtf8(oldDsn) &&
                  ConnectionSettings::load().database == QString::fromUtf8(oldDatabase));
        qputenv("LIBRARY_CONFIG_FILE", oldConfig);
        ConnectionDialog dialog;
        auto *button = dialog.findChild<QPushButton *>("saveConnectionButton");
        check("environment-controlled configuration cannot be overwritten",
              button && !button->isEnabled());
    }
    check("read-only connection probe", ConnectionSettings::load().probe().isEmpty());
    {
        auto missing = ConnectionSettings::load();
        missing.database = "library_test_nonexistent_config";
        check("missing database probe reports error", !missing.probe().isEmpty());
        missing = ConnectionSettings::load();
        missing.dsn = "LibraryDSN_not_present_for_test";
        check("missing DSN probe reports error", !missing.probe().isEmpty());
    }
    Database database;
    QString error;
    check("database connection", database.open(&error));
    if (!error.isEmpty()) {
        fprintf(stderr, "%s\n", error.toUtf8().constData());
        return 1;
    }
    const QString testAdminName =
                      "verify_" +
                      QUuid::createUuid().toString(QUuid::WithoutBraces).remove('-').left(12),
                  testAdminPassword = "VerifyTest@2026";
    QSqlQuery bootstrap(database.connection());
    bootstrap.prepare("INSERT INTO users(username,password_hash,role) VALUES(?,?,'admin')");
    bootstrap.addBindValue(testAdminName);
    bootstrap.addBindValue(AuthService::hashPassword(testAdminPassword));
    if (!bootstrap.exec())
        return 4;
    bootstrap.finish();
    const int categoryCount = count(database, "SELECT COUNT(*) FROM book_categories");
    const int bookCount = count(database, "SELECT COUNT(*) FROM books WHERE status='active'");
    const int readerCount = count(database, "SELECT COUNT(*) FROM readers");
    const int userCount = count(database, "SELECT COUNT(*) FROM users");
    const int loanCount = count(database, "SELECT COUNT(*) FROM loans");
    const int reservationsCount = count(database, "SELECT COUNT(*) FROM reservations");
    auto admin = AuthService::authenticateOn(database, testAdminName, testAdminPassword);
    if (app.arguments().contains("--revision-only")) {
        runRevisionTests(admin.session, images, check);
        QSqlQuery cleanup(database.connection());
        cleanup.prepare("DELETE FROM users WHERE username=?");
        cleanup.addBindValue(testAdminName);
        cleanup.exec();
        printf("TOTAL: %d passed, %d failed\n", passed, failed);
        return failed ? 3 : 0;
    }
    auto student = AuthService::authenticateOn(database, "student01", "Student@2026");
    auto teacher = AuthService::authenticateOn(database, "teacher01", "Teacher@2026");
    check("admin password and role", admin.success && admin.session.isAdmin());
    check("student password and reader mapping",
          student.success && !student.session.isAdmin() && student.session.readerId > 0);
    check("teacher password and reader mapping",
          teacher.success && !teacher.session.isAdmin() && teacher.session.readerId > 0);
    check("wrong password rejected",
          !AuthService::authenticateOn(database, testAdminName, "not_the_password").success);
    check("password trailing space rejected",
          !AuthService::authenticateOn(database, testAdminName, testAdminPassword + " ").success);
    check("unknown username rejected",
          !AuthService::authenticateOn(database, "no_such_account", "anything").success);
    check("SQL injection username rejected",
          !AuthService::authenticateOn(database, "admin' OR 1=1 --", "anything").success);
    check("empty username rejected",
          !AuthService::authenticateOn(database, "", "anything").success);
    check("empty password rejected", !AuthService::authenticateOn(database, "admin", "").success);
    check("malformed hash rejected",
          !AuthService::verifyPassword("anything", "pbkdf2_sha256$1$invalid$invalid"));
    {
        auto connection = database.connection();
        check("begin status rollback test", connection.transaction());
        QSqlQuery q(connection);
        check("disable account within transaction",
              q.exec("UPDATE users SET status='disabled' WHERE username='" + testAdminName + "'"));
        check("disabled account login rejected",
              !AuthService::authenticateOn(database, testAdminName, testAdminPassword).success);
        check("restore status by rollback", connection.rollback());
        check("begin expired reader rollback test", connection.transaction());
        check(
            "expire reader within transaction",
            q.exec(
                "UPDATE readers SET valid_until='2000-01-01' WHERE user_id=(SELECT id FROM users WHERE username='student01')"));
        check("expired reader login rejected",
              !AuthService::authenticateOn(database, "student01", "Student@2026").success);
        check("restore reader by rollback", connection.rollback());
    }
    {
        Database missing("LibraryDSN_not_present_for_test");
        QString message;
        check("missing DSN gives actionable error", !missing.open(&message) && !message.isEmpty());
    }
    if (!admin.success || !student.success || !teacher.success)
        return 2;
    DataService adminData(admin.session), studentData(student.session),
        teacherData(teacher.session);
    {
        auto first = adminData.load("catalog", {}, false, false, {0, 2});
        auto second = adminData.load("catalog", {}, false, false, {1, 2});
        check("catalog SQL pagination and total",
              first.success && first.rows.size() == 2 && first.totalRows == bookCount);
        check("catalog next page has different stable IDs",
              second.success && second.rows.size() == 2 && first.rows[0][0] != second.rows[0][0]);
        auto filtered =
            adminData.load("catalog", QString::fromUtf8("Qt桌面"), false, false, {0, 2});
        check("paged search count matches conditions",
              filtered.success && filtered.totalRows == 1 && filtered.rows.size() == 1);
        check("pagination rejects negative index",
              !adminData.load("catalog", {}, false, false, {-1, 20}).success);
        check("pagination rejects oversized page",
              !adminData.load("catalog", {}, false, false, {0, 201}).success);
        auto history = adminData.report("loanhistory", {}, {0, 2});
        check("loan history SQL pagination and total",
              history.success && history.rows.size() == 2 && history.totalRows == loanCount);
        auto own = studentData.load("myloans", {}, false, false, {0, 1});
        check("personal pagination retains ownership scope",
              own.success && own.rows.size() == 1 &&
                  own.totalRows == count(database, "SELECT COUNT(*) FROM loans WHERE reader_id=" +
                                                       QString::number(student.session.readerId)));
        check("pagination does not bypass reader permissions",
              !studentData.load("readers", {}, false, false, {0, 2}).success);
        check("overview resets previous pagination", adminData.overview().rows.size() == 1);
        MainWindow window(admin.session);
        window.show();
        waitForFixtureTable(window);
        auto *table = window.findChild<QTableWidget *>("table");
        auto *sizes = window.findChild<QComboBox *>("pageSizeCombo");
        sizes->addItem("测试每页2条", 2);
        sizes->setCurrentIndex(sizes->count() - 1);
        auto *next = window.findChild<QPushButton *>("nextPageButton"),
             *previous = window.findChild<QPushButton *>("previousPageButton");
        check("GUI first page boundary",
              table->rowCount() == 2 && !previous->isEnabled() && next->isEnabled());
        const QString firstId = table->item(0, 0)->text();
        next->click();
        check("GUI next page", table->rowCount() == 2 && previous->isEnabled() &&
                                   table->item(0, 0)->text() != firstId);
        table->selectRow(0);
        const auto selected = table->item(0, 0)->text();
        window.findChild<QPushButton *>("refreshButton")->click();
        check("refresh preserves current page and selection",
              table->currentRow() == 0 && table->item(0, 0)->text() == selected);
        bool details = false;
        QTimer::singleShot(80, [&]() {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (dialog) {
                auto *text = dialog->findChild<QPlainTextEdit *>("recordDetailsText");
                details = text && text->isReadOnly() && text->toPlainText().contains(selected);
                dialog->accept();
            }
        });
        QMetaObject::invokeMethod(table, "cellDoubleClicked", Qt::DirectConnection, Q_ARG(int, 0),
                                  Q_ARG(int, 0));
        check("double click opens read-only selected record", details);
        auto *search = window.findChild<QLineEdit *>("searchEdit");
        search->setText("no-record-for-ux-test");
        window.findChild<QPushButton *>("searchButton")->click();
        check("empty result clears stale rows and pagination",
              table->rowCount() == 0 && !previous->isEnabled() && !next->isEnabled() &&
                  window.findChild<QLabel *>("statusLabel")->text().contains("暂无"));
        search->clear();
        window.findChild<QPushButton *>("searchButton")->click();
        check("changed search resets to first page",
              table->rowCount() == 2 && table->item(0, 0)->text() == firstId);
        snap(window, "pagination-catalog");
        window.close();
    }
    {
        const QString path = QFileInfo(images).absolutePath() + "/recovery.librarybackup.json";
        BackupService backup(admin.session);
        check("administrator creates consistent backup", backup.backup(path).success);
        check("backup file integrity and columns verified", backup.inspect(path).success);
        BackupService denied(student.session);
        check("reader cannot create backup",
              !denied.backup(path + ".denied").success && !QFileInfo::exists(path + ".denied"));
        auto forgedSession = student.session;
        forgedSession.role = "admin";
        check("forged admin cannot inspect backup",
              !BackupService(forgedSession).inspect(path).success);
        QFile file(path);
        file.open(QIODevice::ReadOnly);
        const auto original = file.readAll();
        file.close();
        file.open(QIODevice::WriteOnly);
        file.write(original + "corrupt");
        file.close();
        check("corrupted backup rejected", !backup.inspect(path).success);
        file.open(QIODevice::WriteOnly);
        file.write(original);
        file.close();
        auto tampered = QJsonDocument::fromJson(original).object();
        auto body = tampered.value("payload").toObject();
        body["createdUtc"] = "tampered";
        tampered["payload"] = body;
        file.open(QIODevice::WriteOnly);
        file.write(QJsonDocument(tampered).toJson());
        file.close();
        check("valid JSON with changed checksum payload rejected", !backup.inspect(path).success);
        file.open(QIODevice::WriteOnly);
        file.write(original);
        file.close();
        check("current database cannot be restore target",
              !backup.restore(path, qEnvironmentVariable("LIBRARY_DATABASE")).success);
        check("restore target injection rejected",
              !backup.restore(path, "library_restore_x`; DROP DATABASE x").success);
        const auto target = "library_restore_" +
                            QUuid::createUuid().toString(QUuid::WithoutBraces).remove('-').left(12);
        const auto result =
            BackupService(confirmedRestoreFixture(admin.session, target)).restore(path, target);
        check("backup restores into new database", result.success);
        if (!result.success)
            fprintf(stderr, "Backup restore failed: %s\n", result.message.toUtf8().constData());
        check("existing restore database cannot be overwritten",
              !BackupService(confirmedRestoreFixture(admin.session, target))
                   .restore(path, target)
                   .success);
        check("restored books match source count",
              count(database, "SELECT COUNT(*) FROM `" + target + "`.books") == bookCount);
        check("restored loans match source count",
              count(database, "SELECT COUNT(*) FROM `" + target + "`.loans") == loanCount);
        check("restored database has working catalog view",
              count(database, "SELECT COUNT(*) FROM `" + target + "`.v_book_catalog") == bookCount);
        QSqlQuery hashes(database.connection());
        hashes.prepare("SELECT COUNT(*) FROM users u JOIN `" + target +
                       "`.users r ON r.id=u.id AND r.password_hash=u.password_hash");
        check("restored password hashes preserved",
              hashes.exec() && hashes.next() && hashes.value(0).toInt() == userCount);
        hashes.finish();
        bool complete = true;
        for (const auto &table :
             QStringList{"schema_info", "reader_types", "users", "readers", "book_categories",
                         "books", "book_copies", "loans", "reservations", "announcements",
                         "messages", "library_sources"}) {
            QSqlQuery fields(database.connection());
            fields.exec("SELECT * FROM `" + table + "` LIMIT 0");
            auto record = fields.record();
            QStringList equal;
            for (int col = 0; col < record.count(); ++col) {
                auto field = record.fieldName(col);
                equal << "s.`" + field + "` <=> t.`" + field + "`";
            }
            fields.finish();
            int expected = count(database, "SELECT COUNT(*) FROM `" + table + "`");
            int matched =
                count(database, "SELECT COUNT(*) FROM `" + table + "` s JOIN `" + target + "`.`" +
                                    table + "` t ON s.id=t.id WHERE " + equal.join(" AND "));
            complete = complete && matched == expected;
        }
        check(
            "all twelve restored tables preserve every field including null dates and generated values",
            complete);
        check("backup does not change source records",
              count(database, "SELECT COUNT(*) FROM books WHERE status='active'") == bookCount &&
                  count(database, "SELECT COUNT(*) FROM loans") == loanCount);
        BackupDialog dialog(admin.session);
        dialog.show();
        snap(dialog, "backup-recovery");
        dialog.close();
        if (app.arguments().contains("--backup-only")) {
            QSqlQuery cleanup(database.connection());
            cleanup.prepare("DELETE FROM users WHERE username=?");
            cleanup.addBindValue(testAdminName);
            cleanup.exec();
            printf("TOTAL: %d passed, %d failed\n", passed, failed);
            return failed ? 3 : 0;
        }
    }
    if (app.arguments().contains("--reliability-only")) {
        runReliabilityTests(admin.session, QFileInfo(images).absolutePath(), check);
        QSqlQuery cleanup(database.connection());
        cleanup.prepare("DELETE FROM users WHERE username=?");
        cleanup.addBindValue(testAdminName);
        cleanup.exec();
        printf("TOTAL: %d passed, %d failed\n", passed, failed);
        return failed ? 3 : 0;
    }
    runExportTests(admin.session, student.session, QFileInfo(images).absolutePath(), check);
    if (app.arguments().contains("--export-only")) {
        QSqlQuery cleanup(database.connection());
        cleanup.prepare("DELETE FROM users WHERE username=?");
        cleanup.addBindValue(testAdminName);
        cleanup.exec();
        printf("TOTAL: %d passed, %d failed\n", passed, failed);
        return failed ? 3 : 0;
    }
    auto catalog = adminData.load("catalog");
    check("admin catalog", catalog.success && catalog.rows.size() == bookCount);
    check("Chinese catalog headers", catalog.headers.value(0) == QString::fromUtf8("图书编号") &&
                                         catalog.headers.value(1) == QString::fromUtf8("书名"));
    check("admin reader listing",
          adminData.load("readers", {}, false, true).success &&
              adminData.load("readers", {}, false, true).rows.size() == readerCount);
    check("student cannot access reader directory", !studentData.load("readers").success);
    check("student cannot access account directory", !studentData.load("accounts").success);
    check("student cannot access all loans", !studentData.load("loans").success);
    auto mine = studentData.load("myloans");
    check(
        "student loan filtering",
        mine.success &&
            mine.rows.size() ==
                count(
                    database,
                    "SELECT COUNT(*) FROM loans l JOIN readers r ON r.id=l.reader_id JOIN users u ON u.id=r.user_id WHERE u.username='student01'"));
    QSqlQuery ownLoans(database.connection());
    ownLoans.exec(
        "SELECT l.id FROM loans l JOIN readers r ON r.id=l.reader_id JOIN users u ON u.id=r.user_id WHERE u.username='student01'");
    QList<qint64> ownIds;
    while (ownLoans.next())
        ownIds << ownLoans.value(0).toLongLong();
    bool onlyMine = true;
    for (const auto &row : mine.rows)
        onlyMine = onlyMine && ownIds.contains(row[0].toLongLong());
    check("no other reader loan IDs exposed", onlyMine);
    check("student own profile",
          studentData.load("profile").success && studentData.load("profile").rows.size() == 1 &&
              studentData.load("profile").rows[0][6].toString() == "student01");
    check("teacher own profile",
          teacherData.load("profile").success &&
              teacherData.load("profile").rows[0][6].toString() == "teacher01");
    check("Chinese catalog search",
          adminData.load("catalog", QString::fromUtf8("Qt桌面")).success &&
              adminData.load("catalog", QString::fromUtf8("Qt桌面")).rows.size() == 1);
    check("unmatched catalog search",
          adminData.load("catalog", "no-book-with-this-title-xyz").success &&
              adminData.load("catalog", "no-book-with-this-title-xyz").rows.isEmpty());
    check("search injection treated as literal",
          adminData.load("catalog", "' OR 1=1 --").success &&
              adminData.load("catalog", "' OR 1=1 --").rows.isEmpty());
    Session forged = student.session;
    forged.role = "admin";
    DataService forgedData(forged);
    check("mismatched account role rejected", !forgedData.load("accounts").success);
    auto adminSummary = adminData.overview();
    auto studentSummary = studentData.overview();
    check("admin summary", adminSummary.success && adminSummary.rows.size() == 1 &&
                               adminSummary.rows[0][0].toInt() == bookCount);
    check("reader summary", studentSummary.success && studentSummary.rows.size() == 1);
    check("Chinese summary headers",
          adminSummary.headers.value(0) == QString::fromUtf8("图书种类") &&
              studentSummary.headers.value(0) == QString::fromUtf8("我的借阅"));
    {
        LoginWindow login;
        login.show();
        auto *username = login.findChild<QLineEdit *>("usernameEdit");
        auto *password = login.findChild<QLineEdit *>("passwordEdit");
        auto *button = login.findChild<QPushButton *>("loginButton");
        auto *message = login.findChild<QLabel *>("errorLabel");
        QSignalSpy authenticated(&login, &LoginWindow::authenticated);
        snap(login, "login");
        QTest::mouseClick(button, Qt::LeftButton);
        QElapsedTimer guestTimer;
        guestTimer.start();
        while (login.isBusy() && guestTimer.elapsed() < 10000)
            QTest::qWait(20);
        check("blank credentials enter guest mode",
              authenticated.size() == 1 && authenticated[0][0].value<Session>().isGuest());
        authenticated.clear();
        login.reset();
        username->setText(testAdminName);
        password->setText("wrong");
        QTest::mouseClick(button, Qt::LeftButton);
        QElapsedTimer timer;
        timer.start();
        while (login.isBusy() && timer.elapsed() < 30000)
            QTest::qWait(20);
        check("async wrong-password login",
              !login.isBusy() && authenticated.isEmpty() &&
                  message->text().contains(QString::fromUtf8("不正确")));
        check("password cleared after failure", password->text().isEmpty());
        password->setText(testAdminPassword);
        QTest::mouseClick(button, Qt::LeftButton);
        timer.restart();
        while (login.isBusy() && timer.elapsed() < 30000)
            QTest::qWait(20);
        check("async successful login signal", !login.isBusy() && authenticated.size() == 1 &&
                                                   authenticated[0][0].value<Session>().isAdmin());
        check("password cleared after success", password->text().isEmpty());
        login.reset();
        check("login reset on logout", password->text().isEmpty() && message->text().isEmpty());
        login.close();
    }
    {
        MainWindow window(admin.session);
        window.show();
        waitForFixtureTable(window);
        auto *nav = window.findChild<QListWidget *>("navigation");
        auto *table = window.findChild<QTableWidget *>("table");
        check("admin homepage catalog", table->rowCount() == bookCount && nav->count() == 18);
        snap(window, "admin");
        bool allLoaded = true;
        for (int i = 0; i < nav->count(); ++i) {
            nav->setCurrentRow(i);
            waitForFixtureTable(window);
            allLoaded = allLoaded && table->columnCount() > 0;
        }
        check("all admin pages load", allLoaded);
        nav->setCurrentRow(0);
        waitForFixtureTable(window);
        auto *search = window.findChild<QLineEdit *>("searchEdit");
        search->setText(QString::fromUtf8("Qt桌面"));
        QTest::mouseClick(window.findChild<QPushButton *>("searchButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        check("search button updates results", table->rowCount() == 1);
        QSignalSpy logout(&window, &MainWindow::logoutRequested);
        QTest::mouseClick(window.findChild<QPushButton *>("logoutButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        check("logout button emits signal", logout.size() == 1);
        window.close();
    }
    {
        MainWindow window(student.session);
        window.show();
        waitForFixtureTable(window);
        auto *nav = window.findChild<QListWidget *>("navigation");
        auto *table = window.findChild<QTableWidget *>("table");
        check("reader homepage navigation", nav->count() == 8);
        nav->setCurrentRow(1);
        waitForFixtureTable(window);
        check("reader homepage own loans", table->rowCount() == mine.rows.size());
        snap(window, "reader");
        bool allLoaded = true;
        for (int i = 0; i < nav->count(); ++i) {
            nav->setCurrentRow(i);
            waitForFixtureTable(window);
            allLoaded = allLoaded && table->columnCount() > 0;
        }
        check("all reader pages load", allLoaded);
        window.close();
    }
    runBookTests(admin.session, student.session, images, check);
    runReaderTests(admin.session, student.session, images, check);
    runLoanTests(admin.session, student.session, images, check);
    runCirculationTests(admin.session, images, check);
    runReportTests(admin.session, student.session, images, check);
    runManagementTests(admin.session, images, check);
    runRevisionTests(admin.session, images, check);
    runReliabilityTests(admin.session, QFileInfo(images).absolutePath(), check);
    check("category records unchanged",
          count(database, "SELECT COUNT(*) FROM book_categories") == categoryCount);
    check("book records unchanged",
          count(database, "SELECT COUNT(*) FROM books WHERE status='active'") == bookCount);
    check("reader records unchanged",
          count(database, "SELECT COUNT(*) FROM readers") == readerCount);
    check("user records unchanged", count(database, "SELECT COUNT(*) FROM users") == userCount);
    check("loan records unchanged", count(database, "SELECT COUNT(*) FROM loans") == loanCount);
    check("reservation records unchanged",
          count(database, "SELECT COUNT(*) FROM reservations") == reservationsCount);
    check("test administrator restored",
          count(database, "SELECT COUNT(*) FROM users WHERE username='" + testAdminName +
                              "' AND status='active'") == 1);
    QSqlQuery cleanupAdmin(database.connection());
    cleanupAdmin.prepare("DELETE FROM users WHERE username=? AND role='admin'");
    cleanupAdmin.addBindValue(testAdminName);
    check("temporary test administrator removed",
          cleanupAdmin.exec() && cleanupAdmin.numRowsAffected() == 1);
    printf("TOTAL: %d passed, %d failed\n", passed, failed);
    return failed ? 3 : 0;
}
