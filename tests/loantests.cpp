#include "confirmed.h"
#include "loantests.h"
#include "../src/services/loanservice.h"
#include "../src/ui/loandialog.h"
#include "../src/services/readerservice.h"
#include "../src/services/bookservice.h"
#include "../src/services/dataservice.h"
#include "../src/ui/mainwindow.h"
#include <QSqlQuery>
#include <QSqlError>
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

void runLoanTests(const Session &admin, const Session &reader, const QString &images,
                  const std::function<void(const char *, bool)> &check) {
    Database database;
    QString error;
    if (!database.open(&error)) {
        check("loan test connection", false);
        return;
    }
    const auto prefix =
        "QL-" + QUuid::createUuid().toString(QUuid::WithoutBraces).remove('-').left(12);
    auto execute = [&](const QString &sql, const QList<QVariant> &values) {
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
    ReaderService readers(admin);
    ReaderRecord r;
    r.username = prefix;
    r.readerNo = prefix;
    r.name = "借还测试读者";
    r.department = "测试学院";
    r.typeId = 1;
    r.validUntil = QDate::currentDate().addYears(1);
    auto created = readers.saveReader(r, "LoanTest@2026");
    check("loan fixture reader created", created.success);
    if (!created.success)
        return;
    r.id = created.id;
    r.userId = created.userId;
    BookService books(admin);
    QVector<QPair<int, QString>> cats;
    books.categories(cats, error);
    BookRecord b;
    b.catalogNo = prefix;
    b.title = "借还测试图书";
    b.author = "测试作者";
    b.publisher = "测试出版社";
    b.categoryId = cats.value(0).first;
    auto made = books.saveBook(b);
    b.id = made.id;
    check("loan fixture book created", made.success);
    auto cleanup = [&]() {
        bool guarded = scalar("SELECT COUNT(*) FROM readers WHERE reader_no=?", prefix) == 1 &&
                       scalar("SELECT COUNT(*) FROM users WHERE username=?", prefix) == 1;
        bool ok = guarded && execute("DELETE FROM reservations WHERE reader_id=?", {r.id}) &&
                  execute("DELETE FROM loans WHERE reader_id=?", {r.id}) &&
                  execute("DELETE FROM readers WHERE id=?", {r.id}) &&
                  execute("DELETE FROM users WHERE id=?", {r.userId});
        if (b.id) {
            bool bookGuard = scalar("SELECT COUNT(*) FROM books WHERE catalog_no=?", prefix) == 1;
            ok = bookGuard && execute("DELETE FROM book_copies WHERE book_id=?", {b.id}) &&
                 execute("DELETE FROM books WHERE id=?", {b.id}) && ok;
        }
        check("loan fixtures removed without touching existing records", ok);
    };
    if (!made.success) {
        cleanup();
        return;
    }
    check("loan fixture copies created",
          books.addCopies(b.id, prefix, 1, 7, "QA-01", QDate::currentDate()).success);
    LoanService service(admin), unauthorized(reader);
    Session forged = reader;
    forged.role = "admin";
    LoanService fake(forged);
    const auto bar = [&](int n) { return prefix + QString("-%1").arg(n, 3, 10, QChar('0')); };
    check("reader cannot issue books", !unauthorized.borrow(prefix, bar(1)).success);
    check("forged admin cannot issue books", !fake.borrow(prefix, bar(1)).success);
    check("missing reader rejected", !service.borrow("missing", bar(1)).success);
    check("missing barcode rejected", !service.borrow(prefix, "missing").success);
    check("empty borrow fields rejected", !service.borrow("", "").success);
    execute("UPDATE readers SET status='suspended' WHERE id=?", {r.id});
    check("suspended reader cannot borrow", !service.borrow(prefix, bar(1)).success);
    execute(
        "UPDATE readers SET status='active',valid_until=DATE_SUB(CURRENT_DATE(),INTERVAL 1 DAY) WHERE id=?",
        {r.id});
    check("expired reader cannot borrow", !service.borrow(prefix, bar(1)).success);
    execute("UPDATE readers SET valid_until=DATE_ADD(CURRENT_DATE(),INTERVAL 1 YEAR) WHERE id=?",
            {r.id});
    execute("UPDATE users SET status='disabled' WHERE id=?", {r.userId});
    check("disabled account cannot borrow", !service.borrow(prefix, bar(1)).success);
    execute("UPDATE users SET status='active' WHERE id=?", {r.userId});
    execute("UPDATE book_copies SET status='maintenance' WHERE barcode=?", {bar(1)});
    check("maintenance copy cannot borrow", !service.borrow(prefix, bar(1)).success);
    execute("UPDATE book_copies SET status='circulating' WHERE barcode=?", {bar(1)});
    execute("UPDATE books SET status='withdrawn' WHERE id=?", {b.id});
    check("withdrawn title cannot borrow", !service.borrow(prefix, bar(1)).success);
    execute("UPDATE books SET status='active' WHERE id=?", {b.id});
    auto borrowed = service.borrow(prefix, bar(1));
    check("borrow commits loan", borrowed.success && borrowed.id > 0);
    check("student due date is 30 days",
          scalar("SELECT TIMESTAMPDIFF(DAY,borrowed_at,due_at) FROM loans WHERE id=?",
                 borrowed.id) == 30);
    check("borrow reduces available count",
          scalar("SELECT available_copies FROM v_book_catalog WHERE book_id=?", b.id) == 6);
    check("duplicate physical copy borrowing rejected", !service.borrow(prefix, bar(1)).success);
    check("reader cannot return through admin service",
          !unauthorized.returnLoan(borrowed.id).success);
    execute(
        "UPDATE loans SET borrowed_at=DATE_SUB(NOW(),INTERVAL 40 DAY),due_at=DATE_SUB(NOW(),INTERVAL 10 DAY) WHERE id=?",
        {borrowed.id});
    check("overdue reader cannot borrow again", !service.borrow(prefix, bar(2)).success);
    execute("UPDATE readers SET status='suspended' WHERE id=?", {r.id});
    execute("UPDATE users SET status='disabled' WHERE id=?", {r.userId});
    check("overdue suspended disabled reader may still return",
          service.returnLoan(borrowed.id).success);
    check("return restores available count",
          scalar("SELECT available_copies FROM v_book_catalog WHERE book_id=?", b.id) == 7);
    check("return preserves loan history",
          scalar("SELECT COUNT(*) FROM loans WHERE id=? AND returned_at IS NOT NULL",
                 borrowed.id) == 1);
    check("duplicate return rejected", !service.returnLoan(borrowed.id).success);
    check("missing loan return rejected", !service.returnLoan(9223372036854775807LL).success);
    execute("UPDATE readers SET status='active',reader_type_id=2 WHERE id=?", {r.id});
    execute("UPDATE users SET status='active' WHERE id=?", {r.userId});
    auto teacher = service.borrow(prefix, bar(1));
    check("teacher due date is 60 days",
          teacher.success &&
              scalar("SELECT TIMESTAMPDIFF(DAY,borrowed_at,due_at) FROM loans WHERE id=?",
                     teacher.id) == 60);
    service.returnLoan(teacher.id);
    execute("UPDATE readers SET reader_type_id=1 WHERE id=?", {r.id});
    auto a = std::async(std::launch::async, [=]() {
        LoanService s(admin);
        return s.borrow(prefix, bar(1));
    });
    auto c = std::async(std::launch::async, [=]() {
        LoanService s(admin);
        return s.borrow(prefix, bar(1));
    });
    auto ar = a.get(), cr = c.get();
    check("concurrent borrowing same copy has exactly one winner",
          int(ar.success) + int(cr.success) == 1);
    service.returnLoan(ar.success ? ar.id : cr.id);
    QVector<qint64> loans;
    for (int i = 1; i <= 5; ++i) {
        auto l = service.borrow(prefix, bar(i));
        if (l.success)
            loans << l.id;
    }
    check("student can borrow five copies", loans.size() == 5);
    check("sixth borrow rejected at limit", !service.borrow(prefix, bar(6)).success);
    for (auto id : loans)
        service.returnLoan(id);
    execute("INSERT INTO reservations(reader_id,book_id) VALUES(?,?)", {reader.readerId, b.id});
    check("other reservation queue head protected", !service.borrow(prefix, bar(1)).success);
    execute("DELETE FROM reservations WHERE book_id=? AND reader_id=?", {b.id, reader.readerId});
    execute("INSERT INTO reservations(reader_id,book_id) VALUES(?,?)", {r.id, b.id});
    auto reserved = service.borrow(prefix, bar(1));
    check("queue head can borrow and reservation fulfilled",
          reserved.success &&
              scalar("SELECT COUNT(*) FROM reservations WHERE book_id=? AND status='fulfilled'",
                     b.id) == 1);
    service.returnLoan(reserved.id);
    {
        LoanDialog dialog(admin);
        dialog.show();
        QTest::mouseClick(dialog.findChild<QPushButton *>("saveBorrowButton"), Qt::LeftButton);
        check("borrow form validation shown",
              !dialog.findChild<QLabel *>("borrowMessageLabel")->text().isEmpty());
        dialog.findChild<QLineEdit *>("borrowReaderNoEdit")->setText(prefix);
        dialog.findChild<QLineEdit *>("borrowBarcodeEdit")->setText(bar(1));
        if (!images.isEmpty())
            dialog.grab().save(images + "/borrow-form.png");
        QTest::mouseClick(dialog.findChild<QPushButton *>("saveBorrowButton"), Qt::LeftButton);
        check("borrow form saves successfully", dialog.result() == QDialog::Accepted);
    }
    {
        MainWindow window(admin);
        window.show();
        waitForFixtureTable(window);
        auto *nav = window.findChild<QListWidget *>("navigation");
        nav->setCurrentRow(2);
        waitForFixtureTable(window);
        auto *table = window.findChild<QTableWidget *>("table");
        auto *button = window.findChild<QPushButton *>("returnBookButton");
        check("circulation toolbar present",
              window.findChild<QPushButton *>("borrowBookButton")->isVisible() &&
                  !button->isEnabled());
        int row = -1;
        for (int i = 0; i < table->rowCount(); ++i)
            if (table->item(i, 3)->text() == bar(1))
                row = i;
        check("new loan visible in current loans", row >= 0);
        if (row >= 0) {
            table->selectRow(row);
            check("select loan enables return", button->isEnabled());
            if (!images.isEmpty())
                window.grab().save(images + "/loan-desk.png");
            QTimer::singleShot(80, []() {
                if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                    QTest::mouseClick(box->button(QMessageBox::Yes), Qt::LeftButton);
            });
            QTest::mouseClick(button, Qt::LeftButton);
            check("return button commits return",
                  scalar("SELECT COUNT(*) FROM loans WHERE reader_id=? AND returned_at IS NULL",
                         r.id) == 0);
        }
        window.close();
    }
    Session own;
    own.role = "reader";
    own.userId = r.userId;
    own.readerId = r.id;
    DataService data(own);
    const auto history = data.load("myloans");
    check("reader sees returned history",
          history.success && !history.rows.isEmpty() &&
              history.rows[0][6].toString() == QString::fromUtf8("已归还"));
    cleanup();
}
