#include "confirmed.h"
#include "circulationtests.h"
#include "../src/services/circulationservice.h"
#include "../src/services/loanservice.h"
#include "../src/ui/loandialog.h"
#include "../src/services/readerservice.h"
#include "../src/services/bookservice.h"
#include "../src/services/dataservice.h"
#include "../src/ui/mainwindow.h"
#include <QApplication>
#include <QSqlQuery>
#include <QUuid>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QListWidget>
#include <QTableWidget>
#include <QtTest/QTest>
#include <QTimer>
#include <QMessageBox>
#include <future>

void runCirculationTests(const Session &admin, const QString &images,
                         const std::function<void(const char *, bool)> &check) {
    Database database;
    QString error;
    if (!database.open(&error)) {
        check("workflow database connection", false);
        return;
    }
    const QString token =
        "QC-" + QUuid::createUuid().toString(QUuid::WithoutBraces).remove('-').left(10);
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
    auto state = [&](qint64 id) {
        QSqlQuery q(database.connection());
        q.prepare("SELECT status FROM reservations WHERE id=?");
        q.addBindValue(id);
        return q.exec() && q.next() ? q.value(0).toString() : QString();
    };
    QVector<ReaderRecord> people;
    QVector<Session> sessions;
    QVector<BookRecord> books;
    ReaderService readers(admin);
    BookService bookService(admin);
    LoanService loans(admin);
    CirculationService manager(admin);
    auto cleanup = [&]() {
        bool ok = true;
        for (const auto &r : people) {
            const bool guard =
                scalar("SELECT COUNT(*) FROM users WHERE id=? AND username LIKE 'QC-%'",
                       r.userId) == 1;
            ok = guard && execute("DELETE FROM reservations WHERE reader_id=?", {r.id}) &&
                 execute("DELETE FROM loans WHERE reader_id=?", {r.id}) &&
                 execute("DELETE FROM readers WHERE id=?", {r.id}) &&
                 execute("DELETE FROM users WHERE id=?", {r.userId}) && ok;
        }
        for (const auto &b : books) {
            const bool guard =
                scalar("SELECT COUNT(*) FROM books WHERE id=? AND catalog_no LIKE 'QC-%'", b.id) ==
                1;
            ok = guard && execute("DELETE FROM book_copies WHERE book_id=?", {b.id}) &&
                 execute("DELETE FROM books WHERE id=?", {b.id}) && ok;
        }
        check("workflow temporary accounts books loans reservations cleaned", ok);
    };
    for (int i = 0; i < 4; ++i) {
        ReaderRecord r;
        r.username = token + QString("U%1").arg(i);
        r.readerNo = r.username;
        r.name = QString::fromUtf8("流程测试读者%1").arg(i);
        r.department = "测试学院";
        r.typeId = i == 0 ? 2 : 1;
        r.validUntil = QDate::currentDate().addYears(1);
        auto result = readers.saveReader(r, "Workflow@2026");
        if (!result.success) {
            check("workflow reader setup", false);
            cleanup();
            return;
        }
        r.id = result.id;
        r.userId = result.userId;
        people << r;
        Session s;
        s.role = "reader";
        s.readerId = r.id;
        s.userId = r.userId;
        s.username = r.username;
        s.displayName = r.name;
        sessions << s;
    }
    QVector<QPair<int, QString>> categories;
    bookService.categories(categories, error);
    for (int i = 0; i < 5; ++i) {
        BookRecord b;
        b.catalogNo = token + QString("B%1").arg(i);
        b.title = QString::fromUtf8("续借预约测试图书%1").arg(i);
        b.author = "测试作者";
        b.publisher = "测试出版社";
        b.categoryId = categories.value(0).first;
        auto made = bookService.saveBook(b);
        if (!made.success) {
            check("workflow book setup", false);
            cleanup();
            return;
        }
        b.id = made.id;
        books << b;
        if (!bookService.addCopies(b.id, b.catalogNo, 1, 1, "QA-02", QDate::currentDate())
                 .success) {
            check("workflow copy setup", false);
            cleanup();
            return;
        }
    }
    auto barcode = [&](int i) { return books[i].catalogNo + "-001"; };
    CirculationService holder(sessions[0]), a(sessions[1]), b(sessions[2]), c(sessions[3]);
    QVector<qint64> initialLoans;
    for (int i = 0; i < 4; ++i) {
        auto loan = loans.borrow(people[0].readerNo, barcode(i));
        initialLoans << loan.id;
        check("workflow fixture borrowed", loan.success);
    }
    check("teacher first renewal", holder.renew(initialLoans[0]).success);
    check("teacher renewal extends original due by 30",
          scalar("SELECT TIMESTAMPDIFF(DAY,borrowed_at,due_at) FROM loans WHERE id=?",
                 initialLoans[0]) == 90);
    check("teacher second renewal", holder.renew(initialLoans[0]).success);
    check("teacher third renewal rejected", !holder.renew(initialLoans[0]).success);
    check("reader cannot renew another reader loan", !a.renew(initialLoans[1]).success);
    Session forged = sessions[1];
    forged.role = "admin";
    CirculationService fake(forged);
    check("forged admin renewal rejected", !fake.renew(initialLoans[1]).success);
    check("nonexistent renewal rejected", !a.renew(9223372036854775807LL).success);
    check("available title reservation rejected", !a.reserve(books[4].catalogNo).success);
    check("missing title reservation rejected", !a.reserve("missing").success);
    check("admin cannot create personal reservation", !manager.reserve(books[0].catalogNo).success);
    check("borrower cannot reserve own borrowed title",
          !holder.reserve(books[0].catalogNo).success);
    auto ra = a.reserve(books[0].catalogNo);
    check("first reader joins queue", ra.success && state(ra.id) == "waiting");
    check("duplicate active reservation rejected", !a.reserve(books[0].catalogNo).success);
    check("unreserved title remains renewable", holder.renew(initialLoans[1]).success);
    check("reserved title renewal rejected", !holder.renew(initialLoans[0]).success);
    auto rb = b.reserve(books[0].catalogNo), rc = c.reserve(books[0].catalogNo);
    check("second and third readers join queue", rb.success && rc.success);
    check("other reader cannot cancel reservation", !b.cancel(ra.id).success);
    check("missing reservation cancellation rejected", !a.cancel(9223372036854775807LL).success);
    auto ca = std::async(std::launch::async, [&]() {
        CirculationService service(sessions[3]);
        return service.reserve(books[1].catalogNo);
    });
    auto cb = std::async(std::launch::async, [&]() {
        CirculationService service(sessions[3]);
        return service.reserve(books[1].catalogNo);
    });
    auto car = ca.get(), cbr = cb.get();
    check("concurrent duplicate reservation exactly one winner",
          int(car.success) + int(cbr.success) == 1);
    c.cancel(car.success ? car.id : cbr.id);
    auto a1 = a.reserve(books[1].catalogNo), a2 = a.reserve(books[2].catalogNo);
    check("three active reservations permitted", a1.success && a2.success);
    check("fourth reservation rejected", !a.reserve(books[3].catalogNo).success);
    check("other readers queue prevents teacher renewal", !holder.renew(initialLoans[2]).success);
    check("return triggers queue notification", loans.returnLoan(initialLoans[0]).success &&
                                                    state(ra.id) == "notified" &&
                                                    state(rb.id) == "waiting");
    check("pickup deadline is three days",
          scalar("SELECT TIMESTAMPDIFF(HOUR,NOW(),pickup_deadline) FROM reservations WHERE id=?",
                 ra.id) >= 71);
    check("wrong book pickup rejected", !loans.pickup(ra.id, barcode(4)).success);
    check("nonhead pickup rejected", !loans.pickup(rb.id, barcode(0)).success);
    check("other borrower cannot bypass reservation",
          !loans.borrow(people[3].readerNo, barcode(0)).success);
    check("notified reservation cancellation advances queue",
          a.cancel(ra.id).success && state(ra.id) == "cancelled" && state(rb.id) == "notified");
    check("duplicate cancellation rejected", !a.cancel(ra.id).success);
    execute(
        "UPDATE reservations SET reserved_at=DATE_SUB(NOW(),INTERVAL 5 DAY),pickup_deadline=DATE_SUB(NOW(),INTERVAL 1 DAY) WHERE id=?",
        {rb.id});
    check("expired pickup refused without prior refresh", !loans.pickup(rb.id, barcode(0)).success);
    check("refresh expires head and advances next",
          manager.refresh().success && state(rb.id) == "expired" && state(rc.id) == "notified");
    check("expired reservation cannot be cancelled", !b.cancel(rb.id).success);
    LoanService unauthorized(sessions[3]);
    check("reader cannot perform librarian pickup",
          !unauthorized.pickup(rc.id, barcode(0)).success);
    auto picked = loans.pickup(rc.id, barcode(0));
    check("pickup commits loan and fulfills reservation",
          picked.success && state(rc.id) == "fulfilled");
    check("pickup updates stock once",
          scalar("SELECT available_copies FROM v_book_catalog WHERE book_id=?", books[0].id) == 0);
    check("duplicate pickup rejected", !loans.pickup(rc.id, barcode(0)).success);
    check("completed reservation cannot be cancelled", !c.cancel(rc.id).success);
    check("student first renewal allowed", c.renew(picked.id).success);
    check("student renewal adds 15 days",
          scalar("SELECT TIMESTAMPDIFF(DAY,borrowed_at,due_at) FROM loans WHERE id=?", picked.id) ==
              45);
    check("student second renewal rejected", !c.renew(picked.id).success);
    auto active1 = std::async(std::launch::async, [&]() {
        CirculationService service(sessions[1]);
        return service.reserve(books[0].catalogNo);
    });
    auto active2 = std::async(std::launch::async, [&]() {
        CirculationService service(sessions[1]);
        return service.reserve(books[3].catalogNo);
    });
    auto limit1 = active1.get(), limit2 = active2.get();
    check(
        "concurrent reservations respect total limit",
        int(limit1.success) + int(limit2.success) == 1 &&
            scalar(
                "SELECT COUNT(*) FROM reservations WHERE reader_id=? AND status IN('waiting','notified')",
                people[1].id) == 3);
    a.cancel(a1.id);
    a.cancel(a2.id);
    a.cancel(limit1.success ? limit1.id : limit2.id);
    execute("UPDATE readers SET status='suspended' WHERE id=?", {people[1].id});
    check("suspended reader cannot reserve", !a.reserve(books[1].catalogNo).success);
    execute(
        "UPDATE readers SET status='active',valid_until=DATE_SUB(CURRENT_DATE(),INTERVAL 1 DAY) WHERE id=?",
        {people[1].id});
    check("expired reader cannot reserve", !a.reserve(books[1].catalogNo).success);
    execute("UPDATE readers SET valid_until=DATE_ADD(CURRENT_DATE(),INTERVAL 1 YEAR) WHERE id=?",
            {people[1].id});
    execute(
        "UPDATE loans SET borrowed_at=DATE_SUB(NOW(),INTERVAL 40 DAY),due_at=DATE_SUB(NOW(),INTERVAL 1 DAY) WHERE id=?",
        {picked.id});
    check("overdue renewal denied", !c.renew(picked.id).success);
    check("overdue reader reservation denied", !c.reserve(books[1].catalogNo).success);
    loans.returnLoan(picked.id);
    check("returned loan renewal denied", !c.renew(picked.id).success);
    {
        MainWindow window(sessions[1]);
        window.show();
        waitForFixtureTable(window);
        auto *nav = window.findChild<QListWidget *>("navigation");
        auto *table = window.findChild<QTableWidget *>("table");
        int row = -1;
        for (int i = 0; i < table->rowCount(); ++i)
            if (table->item(i, 0)->text() == books[3].catalogNo)
                row = i;
        check("reader reservation button visible",
              window.findChild<QPushButton *>("reserveBookButton")->isVisible() && row >= 0);
        auto yes = []() {
            QTimer::singleShot(80, []() {
                if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                    QTest::mouseClick(box->button(QMessageBox::Yes), Qt::LeftButton);
            });
        };
        if (row >= 0) {
            table->selectRow(row);
            yes();
            QTest::mouseClick(window.findChild<QPushButton *>("reserveBookButton"), Qt::LeftButton);
            waitForFixtureTable(window);
        }
        nav->setCurrentRow(2);
        waitForFixtureTable(window);
        qint64 uiReservation = 0;
        row = -1;
        for (int i = 0; i < table->rowCount(); ++i)
            if (table->item(i, 6)->text() == books[3].catalogNo &&
                table->item(i, 2)->text() == QString::fromUtf8("排队中")) {
                row = i;
                uiReservation = table->item(i, 0)->text().toLongLong();
            }
        check("reader UI reservation saved", uiReservation > 0);
        if (row >= 0) {
            table->selectRow(row);
            yes();
            QTest::mouseClick(window.findChild<QPushButton *>("cancelReservationButton"),
                              Qt::LeftButton);
            waitForFixtureTable(window);
            check("reader UI cancellation saved", state(uiReservation) == "cancelled");
        }
        window.close();
    }
    auto uiReserve = a.reserve(books[3].catalogNo);
    loans.returnLoan(initialLoans[3]);
    check("UI pickup fixture ready", uiReserve.success && state(uiReserve.id) == "notified");
    {
        MainWindow window(admin);
        window.show();
        waitForFixtureTable(window);
        auto *nav = window.findChild<QListWidget *>("navigation");
        nav->setCurrentRow(3);
        waitForFixtureTable(window);
        auto *table = window.findChild<QTableWidget *>("table");
        int row = -1;
        for (int i = 0; i < table->rowCount(); ++i)
            if (table->item(i, 0)->text().toLongLong() == uiReserve.id)
                row = i;
        check("admin sees pickup deadline and reader number",
              table->columnCount() == 9 && row >= 0);
        if (row >= 0) {
            table->selectRow(row);
            if (!images.isEmpty())
                window.grab().save(images + "/reservation-desk.png");
            QTimer::singleShot(80, [&]() {
                auto *dialog = dynamic_cast<LoanDialog *>(QApplication::activeModalWidget());
                if (!dialog)
                    return;
                check("pickup form fixes reader identity",
                      dialog->findChild<QLineEdit *>("borrowReaderNoEdit")->isReadOnly());
                dialog->findChild<QLineEdit *>("borrowBarcodeEdit")->setText(barcode(3));
                if (!images.isEmpty())
                    dialog->grab().save(images + "/pickup-form.png");
                QTest::mouseClick(dialog->findChild<QPushButton *>("saveBorrowButton"),
                                  Qt::LeftButton);
                if (dialog->isVisible())
                    dialog->reject();
            });
            QTest::mouseClick(window.findChild<QPushButton *>("pickupReservationButton"),
                              Qt::LeftButton);
            waitForFixtureTable(window);
            check("admin UI pickup saves atomically", state(uiReserve.id) == "fulfilled");
        }
        window.close();
    }
    {
        MainWindow window(sessions[1]);
        window.show();
        waitForFixtureTable(window);
        auto *nav = window.findChild<QListWidget *>("navigation");
        nav->setCurrentRow(1);
        waitForFixtureTable(window);
        auto *table = window.findChild<QTableWidget *>("table");
        int row = -1;
        for (int i = 0; i < table->rowCount(); ++i)
            if (table->item(i, 2)->text() == barcode(3))
                row = i;
        check("reader sees renewal count column", table->columnCount() == 9 && row >= 0);
        if (row >= 0) {
            table->selectRow(row);
            QTimer::singleShot(80, []() {
                if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                    QTest::mouseClick(box->button(QMessageBox::Yes), Qt::LeftButton);
            });
            QTest::mouseClick(window.findChild<QPushButton *>("renewBookButton"), Qt::LeftButton);
            waitForFixtureTable(window);
            check(
                "reader UI renewal updates count",
                scalar("SELECT renewal_count FROM loans WHERE reader_id=? AND returned_at IS NULL",
                       people[1].id) == 1);
            if (!images.isEmpty())
                window.grab().save(images + "/renewal-reader.png");
        }
        window.close();
    }

    auto raceLoan = loans.borrow(people[2].readerNo, barcode(4));
    check("renewal race fixture loan", raceLoan.success);
    execute("UPDATE readers SET status='suspended' WHERE id=?", {people[2].id});
    check("suspended reader cannot renew", !b.renew(raceLoan.id).success);
    execute(
        "UPDATE readers SET status='active',valid_until=DATE_SUB(CURRENT_DATE(),INTERVAL 1 DAY) WHERE id=?",
        {people[2].id});
    check("expired reader cannot renew", !b.renew(raceLoan.id).success);
    execute("UPDATE readers SET valid_until=DATE_ADD(CURRENT_DATE(),INTERVAL 1 YEAR) WHERE id=?",
            {people[2].id});
    execute("UPDATE users SET status='disabled' WHERE id=?", {people[2].userId});
    check("disabled reader cannot renew", !b.renew(raceLoan.id).success);
    execute("UPDATE users SET status='active' WHERE id=?", {people[2].userId});
    execute("UPDATE book_copies SET status='maintenance' WHERE barcode=?", {barcode(4)});
    check("maintenance copy renewal denied", !b.renew(raceLoan.id).success);
    execute("UPDATE book_copies SET status='circulating' WHERE barcode=?", {barcode(4)});
    auto renew1 = std::async(std::launch::async, [&]() {
        CirculationService service(sessions[2]);
        return service.renew(raceLoan.id);
    });
    auto renew2 = std::async(std::launch::async, [&]() {
        CirculationService service(sessions[2]);
        return service.renew(raceLoan.id);
    });
    auto renewed1 = renew1.get(), renewed2 = renew2.get();
    check("concurrent renewals respect one renewal limit",
          int(renewed1.success) + int(renewed2.success) == 1 &&
              scalar("SELECT renewal_count FROM loans WHERE id=?", raceLoan.id) == 1);
    loans.returnLoan(raceLoan.id);
    auto held = loans.borrow(people[0].readerNo, barcode(4));
    auto racedReservation = b.reserve(books[4].catalogNo);
    loans.returnLoan(held.id);
    check("pickup cancellation race fixture ready",
          racedReservation.success && state(racedReservation.id) == "notified");
    auto pickupRace = std::async(std::launch::async, [&]() {
        LoanService service(admin);
        return service.pickup(racedReservation.id, barcode(4));
    });
    auto cancelRace = std::async(std::launch::async, [&]() {
        CirculationService service(sessions[2]);
        return service.cancel(racedReservation.id);
    });
    auto pickedRace = pickupRace.get();
    auto cancelledRace = cancelRace.get();
    check("concurrent pickup versus cancellation has one winner",
          int(pickedRace.success) + int(cancelledRace.success) == 1);
    check("race preserves reservation and loan consistency",
          (pickedRace.success && state(racedReservation.id) == "fulfilled" &&
           scalar("SELECT COUNT(*) FROM loans WHERE id=? AND returned_at IS NULL", pickedRace.id) ==
               1) ||
              (cancelledRace.success && state(racedReservation.id) == "cancelled" &&
               scalar("SELECT available_copies FROM v_book_catalog WHERE book_id=?", books[4].id) ==
                   1));
    if (pickedRace.success)
        loans.returnLoan(pickedRace.id);
    auto cancelDisabled = b.reserve(books[3].catalogNo);
    execute("UPDATE users SET status='disabled' WHERE id=?", {people[2].userId});
    check("admin can cancel disabled reader reservation",
          cancelDisabled.success && manager.cancel(cancelDisabled.id).success);
    cleanup();
}
