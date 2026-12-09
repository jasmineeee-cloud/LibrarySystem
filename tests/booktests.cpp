#include "confirmed.h"
#include "booktests.h"
#include "../src/services/bookservice.h"
#include "../src/services/dataservice.h"
#include "../src/ui/bookdialogs.h"
#include "../src/ui/mainwindow.h"
#include <QApplication>
#include <QtTest/QTest>
#include <QSqlQuery>
#include <QUuid>
#include <QLineEdit>
#include <QComboBox>
#include <QPushButton>
#include <QCheckBox>
#include <QLabel>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimer>

void runBookTests(const Session &admin, const Session &reader, const QString &images,
                  const std::function<void(const char *, bool)> &check) {
    Database database;
    QString error;
    if (!database.open(&error)) {
        check("book test database", false);
        return;
    }
    const QString prefix =
        "QA-" + QUuid::createUuid().toString(QUuid::WithoutBraces).remove('-').left(12);
    QVector<qint64> fixtures;
    auto scalar = [&](const QString &sql, const QVariant &id) -> qint64 {
        QSqlQuery q(database.connection());
        q.prepare(sql);
        q.addBindValue(id);
        return q.exec() && q.next() ? q.value(0).toLongLong() : -1;
    };
    auto execute = [&](const QString &sql, const QList<QVariant> &values) {
        QSqlQuery q(database.connection());
        q.prepare(sql);
        for (const auto &v : values)
            q.addBindValue(v);
        return q.exec();
    };
    auto cleanup = [&]() {
        bool ok = true;
        for (auto id : fixtures) {
            QSqlQuery guard(database.connection());
            guard.prepare("SELECT catalog_no FROM books WHERE id=?");
            guard.addBindValue(id);
            if (!guard.exec() || !guard.next() || !guard.value(0).toString().startsWith(prefix)) {
                ok = false;
                continue;
            }
            guard.finish();
            auto connection = database.connection();
            if (!connection.transaction()) {
                ok = false;
                continue;
            }
            bool done =
                execute("DELETE FROM reservations WHERE book_id=?", {id}) &&
                execute(
                    "DELETE FROM loans WHERE copy_id IN(SELECT id FROM book_copies WHERE book_id=?)",
                    {id}) &&
                execute("DELETE FROM book_copies WHERE book_id=?", {id}) &&
                execute("DELETE FROM books WHERE id=?", {id});
            if (done)
                done = connection.commit();
            else
                connection.rollback();
            ok = ok && done;
        }
        check("temporary book fixtures removed", ok);
    };
    BookService service(admin), readerService(reader);
    QVector<QPair<int, QString>> categories;
    check("admin category lookup", service.categories(categories, error) && !categories.isEmpty());
    if (categories.isEmpty())
        return;
    BookRecord b;
    b.catalogNo = prefix;
    b.title = QString::fromUtf8("自动测试图书");
    b.author = QString::fromUtf8("测试作者");
    b.publisher = QString::fromUtf8("测试出版社");
    b.categoryId = categories[0].first;
    auto invalid = b;
    invalid.title.clear();
    check("empty book title rejected", !service.saveBook(invalid).success);
    invalid = b;
    invalid.catalogNo = "bad code with spaces";
    check("invalid catalog code rejected", !service.saveBook(invalid).success);
    check("reader cannot create books", !readerService.saveBook(b).success);
    Session forged = reader;
    forged.role = "admin";
    BookService fakeAdmin(forged);
    check("forged book administrator rejected", !fakeAdmin.saveBook(b).success);
    auto created = service.saveBook(b);
    check("create book committed", created.success && created.id > 0);
    if (!created.success)
        return;
    fixtures << created.id;
    b.id = created.id;
    BookRecord read;
    check("new book readable by fresh query",
          service.findBook(prefix, read, error) && read.id == b.id && read.title == b.title);
    check("optional publication date stays NULL", !read.publicationDate.isValid());
    check("duplicate book code rejected",
          !service
               .saveBook(
                   BookRecord{0, prefix, b.title, b.author, b.publisher, {}, {}, b.categoryId, {}})
               .success);
    auto edit = read;
    edit.title = QString::fromUtf8("修改后的测试图书");
    edit.keywords = "O'Reilly ; SELECT ";
    edit.publicationDate = QDate(2025, 1, 2);
    check("edit book committed", service.saveBook(edit).success);
    check("Chinese and quoted text saved safely", service.findBook(prefix, read, error) &&
                                                      read.title == edit.title &&
                                                      read.keywords == edit.keywords.trimmed() &&
                                                      read.publicationDate == edit.publicationDate);
    BookService fresh(admin);
    BookRecord freshRead;
    check("changes persist across new connection",
          fresh.findBook(prefix, freshRead, error) && freshRead.title == edit.title);
    const QString barcodePrefix = prefix;
    check(
        "reader cannot register copies",
        !readerService.addCopies(b.id, barcodePrefix, 1, 1, "A-01", QDate::currentDate()).success);
    check("copy quantity validated",
          !service.addCopies(b.id, barcodePrefix, 1, 0, "A-01", QDate::currentDate()).success);
    check("copy shelf is required",
          !service.addCopies(b.id, barcodePrefix, 1, 1, "", QDate::currentDate()).success);
    check("batch registration committed",
          service.addCopies(b.id, barcodePrefix, 2, 2, "A-01", QDate::currentDate()).success);
    check("registered copies available",
          scalar("SELECT available_copies FROM v_book_catalog WHERE book_id=?", b.id) == 2);
    check("overlapping batch rejected",
          !service.addCopies(b.id, barcodePrefix, 1, 2, "A-01", QDate::currentDate()).success);
    check("partial batch rolled back",
          scalar("SELECT COUNT(*) FROM book_copies WHERE book_id=?", b.id) == 2 &&
              scalar("SELECT COUNT(*) FROM book_copies WHERE barcode=?", barcodePrefix + "-001") ==
                  0);
    QVector<CopyRecord> copies;
    service.copies(b.id, copies, error);
    check("copy listing", copies.size() == 2);
    if (copies.size() != 2) {
        cleanup();
        return;
    }
    const auto firstCopy = copies[0].id, loanCopy = copies[1].id;
    check("reader cannot withdraw copy", !readerService.withdrawCopy(firstCopy).success);
    check("free copy withdrawal", service.withdrawCopy(firstCopy).success);
    check("withdrawn copy record retained",
          scalar("SELECT COUNT(*) FROM book_copies WHERE id=? AND status='withdrawn'", firstCopy) ==
              1);
    check("withdrawal updates availability",
          scalar("SELECT available_copies FROM v_book_catalog WHERE book_id=?", b.id) == 1);
    check("duplicate copy withdrawal rejected", !service.withdrawCopy(firstCopy).success);
    check(
        "test loan created",
        execute(
            "INSERT INTO loans(reader_id,copy_id,borrowed_at,due_at) VALUES(?,?,NOW(),DATE_ADD(NOW(),INTERVAL 30 DAY))",
            {reader.readerId, loanCopy}));
    check("borrowed copy withdrawal blocked", !service.withdrawCopy(loanCopy).success);
    check("book with active loan withdrawal blocked",
          !BookService(confirmedFixture(admin, "book.withdraw", b.id)).withdrawBook(b.id).success);
    check("failed withdrawal keeps active state",
          scalar("SELECT COUNT(*) FROM books WHERE id=? AND status='active'", b.id) == 1);
    check("test loan marked returned",
          execute("UPDATE loans SET returned_at=NOW() WHERE copy_id=? AND returned_at IS NULL",
                  {loanCopy}));
    check("test reservation created",
          execute("INSERT INTO reservations(reader_id,book_id) VALUES(?,?)",
                  {reader.readerId, b.id}));
    check("book with active reservation withdrawal blocked",
          !BookService(confirmedFixture(admin, "book.withdraw", b.id)).withdrawBook(b.id).success);
    check("test reservation cancelled",
          execute("UPDATE reservations SET status='cancelled',closed_at=NOW() WHERE book_id=?",
                  {b.id}));
    check("reader cannot withdraw book", !readerService.withdrawBook(b.id).success);
    check("book withdrawal committed",
          BookService(confirmedFixture(admin, "book.withdraw", b.id)).withdrawBook(b.id).success);
    check("all copies withdrawn atomically",
          scalar("SELECT COUNT(*) FROM book_copies WHERE book_id=? AND status<>'withdrawn'",
                 b.id) == 0);
    check("loan history retained",
          scalar("SELECT COUNT(*) FROM loans WHERE copy_id=? AND returned_at IS NOT NULL",
                 loanCopy) == 1);
    check("cannot edit withdrawn book", !service.saveBook(edit).success);
    check("cannot add copies to withdrawn book",
          !service.addCopies(b.id, barcodePrefix, 10, 1, "A-01", QDate::currentDate()).success);
    DataService adminData(admin), readerData(reader);
    check("withdrawn book hidden from normal catalog",
          adminData.load("catalog", prefix).success &&
              adminData.load("catalog", prefix).rows.isEmpty());
    check("administrator can view withdrawn record",
          adminData.load("catalog", prefix, true).success &&
              adminData.load("catalog", prefix, true).rows.size() == 1);
    check("reader cannot request withdrawn listing",
          !readerData.load("catalog", prefix, true).success);
    {
        BookDialog dialog(service);
        dialog.show();
        QTest::qWait(30);
        QTest::mouseClick(dialog.findChild<QPushButton *>("saveBookButton"), Qt::LeftButton);
        check("book form validation",
              dialog.isVisible() &&
                  !dialog.findChild<QLabel *>("bookErrorLabel")->text().isEmpty());
        dialog.reject();
    }
    {
        MainWindow window(admin);
        window.show();
        waitForFixtureTable(window);
        QTest::qWait(60);
        bool opened = false;
        const QString uiCode = prefix + "-UI";
        QTimer::singleShot(80, [&]() {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog) {
                check("new book modal opens", false);
                return;
            }
            opened = dialog->objectName() == "BookDialog";
            auto *code = dialog->findChild<QLineEdit *>("catalogNoEdit");
            if (!code) {
                dialog->reject();
                return;
            }
            code->setText(uiCode);
            dialog->findChild<QLineEdit *>("titleEdit")
                ->setText(QString::fromUtf8("界面新增演示图书"));
            dialog->findChild<QLineEdit *>("authorEdit")->setText(QString::fromUtf8("示例作者"));
            dialog->findChild<QLineEdit *>("publisherEdit")
                ->setText(QString::fromUtf8("示例出版社"));
            dialog->findChild<QComboBox *>("categoryCombo")->setCurrentIndex(1);
            if (!images.isEmpty())
                check("book form screenshot", dialog->grab().save(images + "/book-form.png"));
            QTest::mouseClick(dialog->findChild<QPushButton *>("saveBookButton"), Qt::LeftButton);
            if (dialog->isVisible())
                dialog->reject();
        });
        QTest::mouseClick(window.findChild<QPushButton *>("newBookButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        BookRecord uiBook;
        const bool saved = service.findBook(uiCode, uiBook, error);
        if (saved)
            fixtures << uiBook.id;
        check("new book toolbar opens and saves", opened && saved);
        auto *table = window.findChild<QTableWidget *>("table");
        check("new book selected after save",
              saved && table->currentRow() >= 0 &&
                  table->item(table->currentRow(), 0)->text() == uiCode);
        if (saved) {
            bool copiesOpened = false, registered = false;
            QTimer::singleShot(80, [&]() {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dialog) {
                    check("copies modal opens", false);
                    return;
                }
                copiesOpened = dialog->objectName() == "CopiesDialog";
                auto *shelf = dialog->findChild<QLineEdit *>("shelfEdit");
                if (!shelf) {
                    dialog->reject();
                    return;
                }
                shelf->setText("A-02-01");
                dialog->findChild<QSpinBox *>("copyCountSpin")->setValue(2);
                QTest::mouseClick(dialog->findChild<QPushButton *>("addCopiesButton"),
                                  Qt::LeftButton);
                registered = dialog->findChild<QTableWidget *>("copiesTable")->rowCount() == 2;
                if (!images.isEmpty())
                    check("copy management screenshot",
                          dialog->grab().save(images + "/copies.png"));
                dialog->accept();
            });
            QTest::mouseClick(window.findChild<QPushButton *>("manageCopiesButton"),
                              Qt::LeftButton);
            waitForFixtureTable(window);
            check("copies toolbar registers physical copies", copiesOpened && registered);
            check("main catalog refreshes inventory",
                  scalar("SELECT available_copies FROM v_book_catalog WHERE book_id=?",
                         uiBook.id) == 2);
            if (!images.isEmpty())
                check("book management homepage screenshot",
                      window.grab().save(images + "/books-home.png"));
        }
        window.close();
    }
    cleanup();
}
