#include <QInputDialog>
#include "confirmed.h"
#include "readertests.h"
#include "../src/services/readerservice.h"
#include "../src/ui/readerdialog.h"
#include "../src/services/bookservice.h"
#include "../src/core/authservice.h"
#include "../src/services/dataservice.h"
#include "../src/ui/loginwindow.h"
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
#include <QTableWidget>
#include <QListWidget>
#include <QTimer>
#include <QElapsedTimer>
#include <QMessageBox>
#include <QSignalSpy>

void runReaderTests(const Session &admin, const Session &reader, const QString &images,
                    const std::function<void(const char *, bool)> &check) {
    Database database;
    QString error;
    if (!database.open(&error)) {
        check("reader test connection", false);
        return;
    }
    const auto token = QUuid::createUuid().toString(QUuid::WithoutBraces).remove('-').left(12);
    const QString prefix = "QR-" + token, accountPrefix = "qr_" + token,
                  password = "ReaderTest@2026";
    QVector<QPair<qint64, qint64>> fixtures;
    qint64 bookId = 0;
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
        for (const auto &ids : fixtures) {
            QSqlQuery guard(database.connection());
            guard.prepare(
                "SELECT u.username FROM readers r JOIN users u ON u.id=r.user_id WHERE r.id=? AND u.id=?");
            guard.addBindValue(ids.first);
            guard.addBindValue(ids.second);
            if (!guard.exec() || !guard.next() ||
                !guard.value(0).toString().startsWith(accountPrefix)) {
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
                execute("DELETE FROM reservations WHERE reader_id=?", {ids.first}) &&
                execute("DELETE FROM loans WHERE reader_id=?", {ids.first}) &&
                execute("DELETE FROM readers WHERE id=? AND user_id=?", {ids.first, ids.second}) &&
                execute("DELETE FROM users WHERE id=? AND role='reader'", {ids.second});
            if (done)
                done = connection.commit();
            else
                connection.rollback();
            ok = ok && done;
        }
        if (bookId) {
            QSqlQuery guard(database.connection());
            guard.prepare("SELECT catalog_no FROM books WHERE id=?");
            guard.addBindValue(bookId);
            const bool match =
                guard.exec() && guard.next() && guard.value(0).toString() == prefix + "-BOOK";
            guard.finish();
            ok = ok && match;
            if (match)
                ok = execute("DELETE FROM book_copies WHERE book_id=?", {bookId}) &&
                     execute("DELETE FROM books WHERE id=?", {bookId}) && ok;
        }
        check("temporary reader accounts and fixtures removed", ok);
    };
    ReaderService service(admin), unauthorized(reader);
    QVector<QPair<int, QString>> types;
    check("reader type lookup", service.readerTypes(types, error) && types.size() >= 2);
    if (types.size() < 2)
        return;
    ReaderRecord r;
    r.username = accountPrefix;
    r.readerNo = prefix;
    r.name = QString::fromUtf8("自动测试读者");
    r.department = QString::fromUtf8("测试学院");
    r.typeId = types[0].first;
    r.validUntil = QDate::currentDate().addYears(1);
    auto invalid = r;
    invalid.name.clear();
    check("reader required fields validated", !service.saveReader(invalid, password).success);
    invalid = r;
    invalid.email = "invalid-email";
    check("reader email validated", !service.saveReader(invalid, password).success);
    invalid = r;
    invalid.validUntil = QDate::currentDate().addDays(-1);
    check("reader validity date validated", !service.saveReader(invalid, password).success);
    check("weak initial password rejected", !service.saveReader(r, "123").success);
    check("reader cannot register another reader", !unauthorized.saveReader(r, password).success);
    Session forged = reader;
    forged.role = "admin";
    ReaderService forgedService(forged);
    check("forged reader administrator rejected", !forgedService.saveReader(r, password).success);
    auto created = service.saveReader(r, password);
    check("reader and account created together",
          created.success && created.id > 0 && created.userId > 0);
    if (!created.success)
        return;
    fixtures << qMakePair(created.id, created.userId);
    r.id = created.id;
    r.userId = created.userId;
    ReaderRecord loaded;
    check("new reader lookup",
          service.findReader(prefix, loaded, error) && loaded.userId == r.userId);
    auto login = AuthService::authenticateOn(database, r.username, password);
    check("new reader account can log in",
          login.success && login.session.readerId == r.id && !login.session.isAdmin());
    if (!login.success) {
        cleanup();
        return;
    }
    DataService own(login.session);
    check("new reader only has own profile",
          own.load("profile").success && own.load("profile").rows.size() == 1 &&
              own.load("profile").rows[0][6].toString() == r.username);
    check("new reader has no inherited loans",
          own.load("myloans").success && own.load("myloans").rows.isEmpty());
    check("new reader has no inherited reservations",
          own.load("myreservations").success && own.load("myreservations").rows.isEmpty());
    ReaderRecord duplicate = r;
    duplicate.id = 0;
    duplicate.userId = 0;
    duplicate.readerNo = prefix + "-DUP";
    check("duplicate username rejected", !service.saveReader(duplicate, password).success);
    duplicate.username = accountPrefix + "_orphan";
    duplicate.readerNo = prefix;
    check("duplicate reader number rejected", !service.saveReader(duplicate, password).success);
    check("account rollback leaves no orphan",
          scalar("SELECT COUNT(*) FROM users WHERE username=?", duplicate.username) == 0);
    check("reader cannot edit another profile", !unauthorized.saveReader(loaded).success);
    auto edit = loaded;
    edit.name = QString::fromUtf8("修改后的测试读者");
    edit.department = "O'Reilly 测试学院";
    edit.email = "reader@example.invalid";
    edit.typeId = types[1].first;
    check("reader profile edit committed", service.saveReader(edit).success);
    check("reader profile Unicode and quotes roundtrip",
          service.findReader(prefix, loaded, error) && loaded.name == edit.name &&
              loaded.department == edit.department && loaded.typeId == edit.typeId);
    check("profile edit preserves password",
          AuthService::authenticateOn(database, r.username, password).success);
    auto changedUsername = edit;
    changedUsername.username += "_renamed";
    check("existing username cannot be silently changed",
          !service.saveReader(changedUsername).success);
    check("reader cannot pause another reader", !unauthorized.setPaused(r.id, true).success);
    check("reader suspension committed", service.setPaused(r.id, true).success);
    check("suspended reader can still log in",
          AuthService::authenticateOn(database, r.username, password).success);
    auto pausedProfile = own.load("profile");
    check("suspended reader can view status",
          pausedProfile.success &&
              pausedProfile.rows[0][7].toString() == QString::fromUtf8("暂停借阅"));
    check("duplicate pause rejected", !service.setPaused(r.id, true).success);
    check("disabled fixture account set",
          execute("UPDATE users SET status='disabled' WHERE id=?", {r.userId}));
    check("disabled account cannot be reenabled by resume",
          !service.setPaused(r.id, false).success);
    check("disabled fixture cannot log in",
          !AuthService::authenticateOn(database, r.username, password).success);
    check("fixture account restored",
          execute("UPDATE users SET status='active' WHERE id=?", {r.userId}));
    check("fixture expiration set",
          execute("UPDATE readers SET valid_until='2000-01-01' WHERE id=?", {r.id}));
    check("expired reader cannot resume", !service.setPaused(r.id, false).success);
    check("reader validity extended without clearing pause", service.saveReader(edit).success);
    check("reader can resume after valid extension", service.setPaused(r.id, false).success);
    check("resumed status is active",
          scalar("SELECT COUNT(*) FROM readers WHERE id=? AND status='active'", r.id) == 1);
    BookService books(admin);
    QVector<QPair<int, QString>> categories;
    books.categories(categories, error);
    if (categories.isEmpty()) {
        check("fixture category available", false);
        cleanup();
        return;
    }
    BookRecord book;
    book.catalogNo = prefix + "-BOOK";
    book.title = QString::fromUtf8("读者管理测试图书");
    book.author = QString::fromUtf8("测试作者");
    book.publisher = QString::fromUtf8("测试出版社");
    book.categoryId = categories[0].first;
    auto bookCreated = books.saveBook(book);
    bookId = bookCreated.id;
    check("reader loan test book created", bookCreated.success);
    if (!bookCreated.success) {
        cleanup();
        return;
    }
    check("reader loan test copies created",
          books.addCopies(bookId, prefix, 1, 6, "TEST-R", QDate::currentDate()).success);
    QVector<CopyRecord> copies;
    books.copies(bookId, copies, error);
    bool loansOk = copies.size() == 6;
    for (const auto &copy : copies)
        loansOk =
            execute(
                "INSERT INTO loans(reader_id,copy_id,borrowed_at,due_at) VALUES(?,?,NOW(),DATE_ADD(NOW(),INTERVAL 60 DAY))",
                {r.id, copy.id}) &&
            loansOk;
    check("temporary reader loans created", loansOk);
    check("reader with unreturned books cannot close",
          !ReaderService(confirmedFixture(admin, "reader.close", r.id)).closeReader(r.id).success);
    check("failed closure keeps account active",
          scalar("SELECT COUNT(*) FROM users WHERE id=? AND status='active'", r.userId) == 1);
    auto lowerLimit = edit;
    lowerLimit.typeId = types[0].first;
    check("category limit downgrade guarded", !service.saveReader(lowerLimit).success);
    check("reader fixture loans returned",
          execute("UPDATE loans SET returned_at=NOW() WHERE reader_id=?", {r.id}));
    check("reader fixture reservation created",
          execute("INSERT INTO reservations(reader_id,book_id) VALUES(?,?)", {r.id, bookId}));
    check("reader with active reservation cannot close",
          !ReaderService(confirmedFixture(admin, "reader.close", r.id)).closeReader(r.id).success);
    check("reader fixture reservation cancelled",
          execute("UPDATE reservations SET status='cancelled',closed_at=NOW() WHERE reader_id=?",
                  {r.id}));
    check("reader cannot close another reader", !unauthorized.closeReader(r.id).success);
    check("reader closure committed",
          ReaderService(confirmedFixture(admin, "reader.close", r.id)).closeReader(r.id).success);
    check("closure disables login account",
          scalar("SELECT COUNT(*) FROM users WHERE id=? AND status='disabled'", r.userId) == 1);
    check("closure preserves reader record",
          scalar("SELECT COUNT(*) FROM readers WHERE id=? AND status='closed'", r.id) == 1);
    check("closure preserves loan history",
          scalar("SELECT COUNT(*) FROM loans WHERE reader_id=?", r.id) == 6);
    check("closed reader cannot log in",
          !AuthService::authenticateOn(database, r.username, password).success);
    check("old reader session revoked after closure", !own.load("profile").success);
    check("closed reader cannot edit", !service.saveReader(edit).success);
    check("closed reader cannot resume", !service.setPaused(r.id, false).success);
    DataService adminData(admin);
    check("closed reader hidden by default", adminData.load("readers", prefix).success &&
                                                 adminData.load("readers", prefix).rows.isEmpty());
    check("administrator can view closed reader",
          adminData.load("readers", prefix, false, true).success &&
              adminData.load("readers", prefix, false, true).rows.size() == 1);
    {
        ReaderDialog dialog(admin);
        dialog.show();
        QTest::qWait(40);
        dialog.findChild<QLineEdit *>("initialPasswordEdit")->setText("Reader@123");
        dialog.findChild<QLineEdit *>("confirmPasswordEdit")->setText("different");
        QTest::mouseClick(dialog.findChild<QPushButton *>("saveReaderButton"), Qt::LeftButton);
        check("reader form confirms password",
              !dialog.isBusy() && dialog.findChild<QLabel *>("readerErrorLabel")
                                      ->text()
                                      .contains(QString::fromUtf8("不一致")));
        dialog.reject();
    }
    {
        MainWindow window(admin);
        window.show();
        waitForFixtureTable(window);
        auto *nav = window.findChild<QListWidget *>("navigation");
        nav->setCurrentRow(1);
        waitForFixtureTable(window);
        QTest::qWait(40);
        const QString uiUsername = accountPrefix + "_ui", uiNumber = prefix + "-UI";
        bool opened = false;
        QTimer::singleShot(80, [&]() {
            auto *dialog = dynamic_cast<ReaderDialog *>(QApplication::activeModalWidget());
            if (!dialog) {
                check("reader modal opens", false);
                return;
            }
            opened = true;
            dialog->findChild<QLineEdit *>("readerUsernameEdit")->setText(uiUsername);
            dialog->findChild<QLineEdit *>("initialPasswordEdit")->setText(password);
            dialog->findChild<QLineEdit *>("confirmPasswordEdit")->setText(password);
            dialog->findChild<QLineEdit *>("readerNumberEdit")->setText(uiNumber);
            dialog->findChild<QLineEdit *>("readerNameEdit")
                ->setText(QString::fromUtf8("界面登记演示读者"));
            dialog->findChild<QLineEdit *>("readerDepartmentEdit")
                ->setText(QString::fromUtf8("计算机学院"));
            dialog->findChild<QComboBox *>("readerTypeCombo")->setCurrentIndex(1);
            if (!images.isEmpty())
                check("reader registration screenshot",
                      dialog->grab().save(images + "/reader-form.png"));
            QTest::mouseClick(dialog->findChild<QPushButton *>("saveReaderButton"), Qt::LeftButton);
            if (dialog->isBusy()) {
                dialog->reject();
                check("cannot close reader form during save", dialog->isVisible());
            }
            QElapsedTimer timer;
            timer.start();
            while (dialog->isBusy() && timer.elapsed() < 30000)
                QTest::qWait(20);
            if (dialog->isVisible())
                dialog->reject();
        });
        QTest::mouseClick(window.findChild<QPushButton *>("newReaderButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        ReaderRecord uiReader;
        const bool saved = service.findReader(uiNumber, uiReader, error);
        if (saved)
            fixtures << qMakePair(uiReader.id, uiReader.userId);
        check("reader toolbar creates account and profile", opened && saved);
        if (saved) {
            auto *table = window.findChild<QTableWidget *>("table");
            check("new reader selected after save",
                  table->currentRow() >= 0 &&
                      table->item(table->currentRow(), 0)->text() == uiNumber);
            if (!images.isEmpty())
                check("reader management homepage screenshot",
                      window.grab().save(images + "/readers-home.png"));
            check("UI-created account can log in",
                  AuthService::authenticateOn(database, uiUsername, password).success);
            QSqlQuery hashes(database.connection());
            hashes.prepare("SELECT password_hash FROM users WHERE id IN(?,?) ORDER BY id");
            hashes.addBindValue(r.userId);
            hashes.addBindValue(uiReader.userId);
            QStringList values;
            if (hashes.exec())
                while (hashes.next())
                    values << hashes.value(0).toString();
            check("same passwords get different salted hashes",
                  values.size() == 2 && values[0] != values[1]);
            QTest::mouseClick(window.findChild<QPushButton *>("pauseReaderButton"), Qt::LeftButton);
            waitForFixtureTable(window);
            check("pause toolbar updates state",
                  scalar("SELECT COUNT(*) FROM readers WHERE id=? AND status='suspended'",
                         uiReader.id) == 1);
            QTest::mouseClick(window.findChild<QPushButton *>("resumeReaderButton"),
                              Qt::LeftButton);
            waitForFixtureTable(window);
            check("resume toolbar updates state",
                  scalar("SELECT COUNT(*) FROM readers WHERE id=? AND status='active'",
                         uiReader.id) == 1);
            QTimer::singleShot(80, [&]() {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                if (box) {
                    QTimer::singleShot(80, []() {
                        auto *input =
                            qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
                        if (input) {
                            input->setTextValue("VerifyTest@2026");
                            input->accept();
                        }
                    });
                    QTest::mouseClick(box->button(QMessageBox::Yes), Qt::LeftButton);
                }
            });
            QTest::mouseClick(window.findChild<QPushButton *>("closeReaderButton"), Qt::LeftButton);
            waitForFixtureTable(window);
            check("close toolbar disables reader account",
                  scalar("SELECT COUNT(*) FROM users WHERE id=? AND status='disabled'",
                         uiReader.userId) == 1);
            window.findChild<QCheckBox *>("includeClosedReadersCheck")->setChecked(true);
            waitForFixtureTable(window);
            check("closed reader checkbox reloads listing", table->rowCount() > 0);
        }
        window.close();
    }
    cleanup();
}
