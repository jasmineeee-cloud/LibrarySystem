#include "confirmed.h"
#include "reporttests.h"
#include "../src/services/dataservice.h"
#include "../src/services/readerservice.h"
#include "../src/services/bookservice.h"
#include "../src/ui/mainwindow.h"
#include <QApplication>
#include <QSqlQuery>
#include <QUuid>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QListWidget>
#include <QTableWidget>
#include <QDateEdit>
#include <QCheckBox>
#include <QComboBox>
#include <QtTest/QTest>

void runReportTests(const Session &admin, const Session &reader, const QString &images,
                    const std::function<void(const char *, bool)> &check) {
    Database database;
    QString error;
    if (!database.open(&error)) {
        check("report test connection", false);
        return;
    }
    DataService data(admin), readerData(reader);
    Session forged = reader;
    forged.role = "admin";
    DataService fake(forged);
    const QStringList resources = {"loanhistory",    "overdue",       "reservationhistory",
                                   "stats_overview", "stats_popular", "stats_monthly",
                                   "stats_category"};
    bool restricted = true;
    for (const auto &key : resources)
        restricted = restricted && !readerData.report(key).success && !fake.report(key).success;
    check("all reporting endpoints enforce live admin role", restricted);
    check("unknown report rejected", !data.report("bad_report").success);
    auto overviewMap = [](const TableData &table) {
        QMap<QString, qint64> values;
        for (const auto &row : table.rows)
            values[row[0].toString()] = row[1].toLongLong();
        return values;
    };
    const auto baseline = data.report("stats_overview");
    check("overview loads without fixtures", baseline.success && baseline.rows.size() == 12);
    const auto before = overviewMap(baseline);
    auto execute = [&](const QString &sql, const QList<QVariant> &values = {}) {
        QSqlQuery q(database.connection());
        q.prepare(sql);
        for (const auto &v : values)
            q.addBindValue(v);
        return q.exec();
    };
    auto scalar = [&](const QString &sql, const QVariant &value) -> qint64 {
        QSqlQuery q(database.connection());
        q.prepare(sql);
        q.addBindValue(value);
        return q.exec() && q.next() ? q.value(0).toLongLong() : -1;
    };
    const QString token =
        "QS-" + QUuid::createUuid().toString(QUuid::WithoutBraces).remove('-').left(10);
    ReaderService readers(admin);
    BookService bookService(admin);
    QVector<BookRecord> books;
    ReaderRecord person;
    person.username = token;
    person.readerNo = token;
    person.name = QString::fromUtf8("查询%_测试读者");
    person.department = "测试学院";
    person.typeId = 2;
    person.validUntil = QDate::currentDate().addYears(1);
    auto registered = readers.saveReader(person, "Reports@2026");
    check("report fixture reader created", registered.success);
    if (!registered.success)
        return;
    person.id = registered.id;
    person.userId = registered.userId;
    auto cleanup = [&]() {
        const bool guard =
            scalar("SELECT COUNT(*) FROM readers WHERE id=? AND reader_no LIKE 'QS-%'",
                   person.id) == 1;
        bool ok = guard && execute("DELETE FROM reservations WHERE reader_id=?", {person.id}) &&
                  execute("DELETE FROM loans WHERE reader_id=?", {person.id}) &&
                  execute("DELETE FROM readers WHERE id=?", {person.id}) &&
                  execute("DELETE FROM users WHERE id=?", {person.userId});
        for (const auto &book : books) {
            const bool bookGuard =
                scalar("SELECT COUNT(*) FROM books WHERE id=? AND catalog_no LIKE 'QS-%'",
                       book.id) == 1;
            ok = bookGuard && execute("DELETE FROM book_copies WHERE book_id=?", {book.id}) &&
                 execute("DELETE FROM books WHERE id=?", {book.id}) && ok;
        }
        check("report fixtures cleaned with original data preserved", ok);
    };
    QVector<QPair<int, QString>> categories;
    bookService.categories(categories, error);
    for (int i = 0; i < 2; ++i) {
        BookRecord book;
        book.catalogNo = token + QString("B%1").arg(i);
        book.title = QString::fromUtf8("查询%_O'Reilly测试") + token + QString::number(i);
        book.author = "测试作者";
        book.publisher = "测试出版社";
        book.categoryId = categories.value(0).first;
        auto created = bookService.saveBook(book);
        if (!created.success) {
            check("report book setup", false);
            cleanup();
            return;
        }
        book.id = created.id;
        books << book;
    }
    check("report copies created",
          bookService.addCopies(books[0].id, token, 1, 3, "QA-03", QDate::currentDate()).success);
    QVector<CopyRecord> copies;
    bookService.copies(books[0].id, copies, error);
    if (copies.size() != 3) {
        check("report copy count", false);
        cleanup();
        return;
    }
    bool setup =
        execute(
            "INSERT INTO loans(reader_id,copy_id,borrowed_at,due_at,returned_at) VALUES(?,?,'1901-01-31 23:59:59','1901-02-01 00:00:00','1901-02-01 23:59:59')",
            {person.id, copies[0].id}) &&
        execute(
            "INSERT INTO loans(reader_id,copy_id,borrowed_at,due_at) VALUES(?,?,'1901-03-01 23:59:59','2035-01-01 00:00:00')",
            {person.id, copies[0].id}) &&
        execute(
            "INSERT INTO loans(reader_id,copy_id,borrowed_at,due_at,returned_at) VALUES(?,?,'1901-03-02 00:00:00','1901-03-10 00:00:00','1901-03-03 12:00:00')",
            {person.id, copies[1].id}) &&
        execute(
            "INSERT INTO loans(reader_id,copy_id,borrowed_at,due_at) VALUES(?,?,DATE_SUB(NOW(),INTERVAL 2 DAY),DATE_SUB(NOW(),INTERVAL 1 HOUR))",
            {person.id, copies[2].id});
    setup =
        execute("INSERT INTO reservations(reader_id,book_id,status) VALUES(?,?,'waiting')",
                {person.id, books[0].id}) &&
        execute(
            "INSERT INTO reservations(reader_id,book_id,status,reserved_at,closed_at) VALUES(?,?,'fulfilled','1901-01-31 23:59:59','1901-02-01 01:00:00')",
            {person.id, books[0].id}) &&
        execute(
            "INSERT INTO reservations(reader_id,book_id,status,reserved_at,closed_at) VALUES(?,?,'cancelled','1901-03-01 23:59:59','1901-03-02 01:00:00')",
            {person.id, books[0].id}) &&
        execute(
            "INSERT INTO reservations(reader_id,book_id,status,reserved_at,pickup_deadline,closed_at) VALUES(?,?,'expired','1901-03-02 00:00:00','1901-03-05 00:00:00','1901-03-05 00:00:00')",
            {person.id, books[0].id}) &&
        execute(
            "INSERT INTO reservations(reader_id,book_id,status,pickup_deadline) VALUES(?,?,'notified',DATE_ADD(NOW(),INTERVAL 3 DAY))",
            {person.id, books[1].id}) &&
        setup;
    check("report historical and current fixture records created", setup);
    if (!setup) {
        cleanup();
        return;
    }
    ReportFilter filter;
    filter.readerKeyword = token;
    auto history = data.report("loanhistory", filter);
    check("complete reader history includes returned and current",
          history.success && history.rows.size() == 4 && history.headers.size() == 13);
    filter.readerKeyword = person.name;
    check("reader name query with literal wildcard characters",
          data.report("loanhistory", filter).rows.size() == 4);
    filter.readerKeyword = token;
    filter.bookKeyword = "%_O'Reilly";
    check("quoted and literal percent underscore book search",
          data.report("loanhistory", filter).rows.size() == 4);
    filter.bookKeyword = "' OR 1=1 --";
    check("report injection stays literal", data.report("loanhistory", filter).success &&
                                                data.report("loanhistory", filter).rows.isEmpty());
    filter.bookKeyword = "";
    filter.status = "current";
    check("current status includes overdue", data.report("loanhistory", filter).rows.size() == 2);
    filter.status = "returned";
    check("returned status includes complete return time",
          data.report("loanhistory", filter).rows.size() == 2 &&
              !data.report("loanhistory", filter).rows[0][8].isNull());
    filter.status = "overdue";
    auto overdue = data.report("loanhistory", filter);
    check("overdue-only history and rounded hours",
          overdue.rows.size() == 1 && overdue.rows[0][11].toInt() == 1);
    filter.status = "all";
    auto overduePage = data.report("overdue", filter);
    check("dedicated overdue report excludes returned late history",
          overduePage.success && overduePage.rows.size() == 1 &&
              overduePage.rows[0][9].toString() == QString::fromUtf8("超期未还"));
    const auto currentLoans = data.load("loans");
    bool sameOverdueDays = false;
    for (const auto &row : currentLoans.rows)
        if (row[0].toLongLong() == overduePage.rows.value(0).value(0).toLongLong())
            sameOverdueDays = row[6].toInt() == 1;
    check("current loan desk and overdue report use same day rounding",
          currentLoans.success && sameOverdueDays);
    filter.from = QDate(1901, 1, 31);
    filter.to = filter.from;
    auto day = data.report("loanhistory", filter);
    check("date filter includes final second of selected day",
          day.success && day.rows.size() == 1 && day.rows[0][11].toInt() == 1);
    filter.from = QDate(1901, 3, 1);
    filter.to = filter.from;
    day = data.report("loanhistory", filter);
    check("date filter excludes midnight next day",
          day.rows.size() == 1 && day.rows[0][7].toDateTime().date() == QDate(2035, 1, 1));
    filter.to = QDate(1901, 2, 1);
    check("reversed date range gives validation error",
          !data.report("loanhistory", filter).success);
    filter.to = QDate();
    check("half specified date range rejected", !data.report("loanhistory", filter).success);
    filter.from = QDate();
    filter.status = "invalid' OR 1=1";
    check("invalid status rejected", !data.report("loanhistory", filter).success);
    filter.status = "all";
    execute("UPDATE books SET status='withdrawn' WHERE id=?", {books[0].id});
    execute("UPDATE readers SET status='closed' WHERE id=?", {person.id});
    execute("UPDATE users SET status='disabled' WHERE id=?", {person.userId});
    check("admin history retains withdrawn books and closed readers",
          data.report("loanhistory", filter).success &&
              data.report("loanhistory", filter).rows.size() == 4);
    execute("UPDATE books SET status='active' WHERE id=?", {books[0].id});
    execute("UPDATE readers SET status='active' WHERE id=?", {person.id});
    execute("UPDATE users SET status='active' WHERE id=?", {person.userId});
    auto reservations = data.report("reservationhistory", filter);
    check("all five reservation lifecycle states retained", reservations.success &&
                                                                reservations.rows.size() == 5 &&
                                                                reservations.headers.size() == 10);
    bool statusCounts = true;
    for (const auto &status :
         QStringList{"waiting", "notified", "fulfilled", "cancelled", "expired"}) {
        filter.status = status;
        auto result = data.report("reservationhistory", filter);
        statusCounts = statusCounts && result.success && result.rows.size() == 1;
        if (status == "fulfilled" || status == "cancelled" || status == "expired")
            statusCounts = statusCounts && result.rows[0][9].isNull();
    }
    check("reservation status filters and no rank for terminal records", statusCounts);
    filter.status = "all";
    filter.from = QDate(1901, 3, 1);
    filter.to = filter.from;
    check("reservation date uses submission timestamp",
          data.report("reservationhistory", filter).rows.size() == 1);
    filter = {};
    const auto after = overviewMap(data.report("stats_overview"));
    check("overview book and copy totals reflect fixtures",
          after.value("在馆图书种类") == before.value("在馆图书种类") + 2 &&
              after.value("登记实体册") == before.value("登记实体册") + 3 &&
              after.value("可借实体册") == before.value("可借实体册") + 1);
    check("overview loans count events without multiplying copies",
          after.value("累计借阅") == before.value("累计借阅") + 4 &&
              after.value("累计归还") == before.value("累计归还") + 2 &&
              after.value("当前借阅") == before.value("当前借阅") + 2 &&
              after.value("超期未还") == before.value("超期未还") + 1);
    check("overview readers and reservations totals",
          after.value("登记读者") == before.value("登记读者") + 1 &&
              after.value("有效读者") == before.value("有效读者") + 1 &&
              after.value("有效预约") == before.value("有效预约") + 2 &&
              after.value("累计预约") == before.value("累计预约") + 5);
    filter.from = QDate(1901, 1, 31);
    filter.to = QDate(1901, 3, 3);
    auto popular = data.report("stats_popular", filter);
    check("popular title counts only loans borrowed in date range",
          popular.success && popular.rows.size() == 1 &&
              popular.rows[0][1].toString() == books[0].catalogNo &&
              popular.rows[0][4].toInt() == 3 && popular.rows[0][5].toInt() == 2 &&
              popular.rows[0][6].toInt() == 1);
    auto monthly = data.report("stats_monthly", filter);
    QMap<QString, QPair<int, int>> months;
    for (const auto &row : monthly.rows)
        months[row[0].toString()] = {row[1].toInt(), row[2].toInt()};
    check("monthly counts actual borrow and return event months",
          monthly.success && months.value("1901-01") == qMakePair(1, 0) &&
              months.value("1901-02") == qMakePair(0, 1) &&
              months.value("1901-03") == qMakePair(2, 1));
    auto category = data.report("stats_category");
    qint64 bookTotal = 0, copyTotal = 0, availableTotal = 0, loanTotal = 0;
    for (const auto &row : category.rows) {
        bookTotal += row[1].toLongLong();
        copyTotal += row[2].toLongLong();
        availableTotal += row[3].toLongLong();
        loanTotal += row[4].toLongLong();
    }
    check(
        "category inventory matches catalog without loan join duplication",
        category.success && bookTotal == after.value("在馆图书种类") &&
            availableTotal == after.value("可借实体册") &&
            copyTotal ==
                scalar("SELECT COALESCE(SUM(total_copies),0) FROM v_book_catalog WHERE status=?",
                       "active") &&
            loanTotal ==
                scalar("SELECT COALESCE(SUM(borrowed_copies),0) FROM v_book_catalog WHERE status=?",
                       "active"));
    {
        MainWindow window(admin);
        window.show();
        waitForFixtureTable(window);
        auto *nav = window.findChild<QListWidget *>("navigation");
        auto *table = window.findChild<QTableWidget *>("table");
        auto navigate = [&](const QString &key) {
            for (int i = 0; i < nav->count(); ++i)
                if (nav->item(i)->data(Qt::UserRole).toString() == key) {
                    nav->setCurrentRow(i);
                    waitForFixtureTable(window);
                    return true;
                }
            return false;
        };
        check("four admin reporting navigation pages present",
              navigate("loanhistory") && navigate("overdue") && navigate("reservationhistory") &&
                  navigate("statistics"));
        navigate("loanhistory");
        window.findChild<QLineEdit *>("reportReaderEdit")->setText(token);
        QTest::mouseClick(window.findChild<QPushButton *>("applyReportButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        check("history UI filters reader", table->rowCount() == 4 && table->columnCount() == 13);
        auto *dateCheck = window.findChild<QCheckBox *>("reportDateCheck");
        auto *from = window.findChild<QDateEdit *>("reportFromDate");
        auto *to = window.findChild<QDateEdit *>("reportToDate");
        dateCheck->setChecked(true);
        from->setDate(QDate(1901, 1, 31));
        to->setDate(QDate(1901, 1, 31));
        QTest::mouseClick(window.findChild<QPushButton *>("applyReportButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        check("history UI applies inclusive date range", table->rowCount() == 1);
        if (!images.isEmpty())
            check("history screenshot", window.grab().save(images + "/report-history.png"));
        from->setDate(QDate(1901, 2, 1));
        QTest::mouseClick(window.findChild<QPushButton *>("applyReportButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        check("invalid UI dates show error and clear stale results",
              table->rowCount() == 0 && window.findChild<QLabel *>("statusLabel")
                                            ->text()
                                            .contains(QString::fromUtf8("日期")));
        QTest::mouseClick(window.findChild<QPushButton *>("resetReportButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        check("reset removes reader and date restriction",
              window.findChild<QLineEdit *>("reportReaderEdit")->text().isEmpty() &&
                  !dateCheck->isChecked() && table->rowCount() >= 4);
        navigate("overdue");
        window.findChild<QLineEdit *>("reportReaderEdit")->setText(token);
        QTest::mouseClick(window.findChild<QPushButton *>("applyReportButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        check("overdue UI lists only one current overdue fixture",
              table->rowCount() == 1 && table->item(0, 11)->text() == "1");
        if (!images.isEmpty())
            window.grab().save(images + "/report-overdue.png");
        navigate("reservationhistory");
        window.findChild<QLineEdit *>("reportReaderEdit")->setText(token);
        auto *status = window.findChild<QComboBox *>("reportStatusCombo");
        status->setCurrentIndex(status->findData("cancelled"));
        QTest::mouseClick(window.findChild<QPushButton *>("applyReportButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        check("reservation UI status selects cancelled history",
              table->rowCount() == 1 && table->item(0, 5)->text() == QString::fromUtf8("已取消"));
        if (!images.isEmpty())
            window.grab().save(images + "/report-reservations.png");
        navigate("statistics");
        check("overview UI explains twelve metrics and disables dates",
              table->rowCount() == 12 && table->columnCount() == 3 && !dateCheck->isEnabled());
        auto *kind = window.findChild<QComboBox *>("statisticsKindCombo");
        kind->setCurrentIndex(kind->findData("stats_popular"));
        dateCheck->setChecked(true);
        from->setDate(QDate(1901, 1, 31));
        to->setDate(QDate(1901, 3, 3));
        QTest::mouseClick(window.findChild<QPushButton *>("applyReportButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        check("popular UI applies selected date range",
              table->rowCount() == 1 && table->item(0, 4)->text() == "3");
        kind->setCurrentIndex(kind->findData("stats_monthly"));
        check("monthly UI loads three event months",
              table->rowCount() == 3 && table->columnCount() == 3);
        kind->setCurrentIndex(kind->findData("stats_category"));
        check("category UI disables unsupported historical dates",
              !dateCheck->isEnabled() && table->columnCount() == 5);
        kind->setCurrentIndex(kind->findData("stats_overview"));
        if (!images.isEmpty())
            window.grab().save(images + "/report-statistics.png");
        window.close();
    }
    cleanup();
    check("report cleanup restores overview totals",
          overviewMap(data.report("stats_overview")) == before);
}
