#include "confirmed.h"
#include "managementtests.h"
#include "../src/core/authservice.h"
#include "../src/services/categoryservice.h"
#include "../src/ui/managementdialogs.h"
#include "../src/services/readerservice.h"
#include "../src/services/bookservice.h"
#include "../src/ui/bookdialogs.h"
#include "../src/services/dataservice.h"
#include "../src/ui/mainwindow.h"
#include <QApplication>
#include <QSqlQuery>
#include <QUuid>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QComboBox>
#include <QListWidget>
#include <QTableWidget>
#include <QMessageBox>
#include <QTimer>
#include <QSignalSpy>
#include <QElapsedTimer>
#include <QtTest/QTest>
#include <future>

void runManagementTests(const Session &admin, const QString &images,
                        const std::function<void(const char *, bool)> &check) {
    Database database;
    QString error;
    if (!database.open(&error)) {
        check("management connection", false);
        return;
    }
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
    const QString token = "QM-" +
                          QUuid::createUuid().toString(QUuid::WithoutBraces).remove('-').left(10),
                  original = "Initial@2026", changed = "Changed@2026";
    ReaderService readers(admin);
    ReaderRecord r;
    r.username = token;
    r.readerNo = token;
    r.name = "密码分类测试读者";
    r.department = "测试学院";
    r.typeId = 1;
    r.validUntil = QDate::currentDate().addYears(1);
    const auto created = readers.saveReader(r, original);
    check("management fixture reader created", created.success);
    if (!created.success)
        return;
    r.id = created.id;
    r.userId = created.userId;
    auto login = AuthService::authenticate(r.username, original);
    Session own = login.session;
    check("management reader authentication", login.success);
    CategoryService categories(admin);
    QVector<qint64> fixtureCategories;
    qint64 bookId = 0, adminId = 0;
    auto cleanup = [&]() {
        bool ok = scalar("SELECT COUNT(*) FROM readers WHERE id=? AND reader_no LIKE 'QM-%'",
                         r.id) == 1 &&
                  execute("DELETE FROM readers WHERE id=?", {r.id}) &&
                  execute("DELETE FROM users WHERE id=?", {r.userId});
        if (adminId)
            ok = execute("DELETE FROM users WHERE id=? AND username LIKE 'QM-%'", {adminId}) && ok;
        if (bookId)
            ok = execute("DELETE FROM books WHERE id=? AND catalog_no LIKE 'QM-%'", {bookId}) && ok;
        for (auto id : fixtureCategories) {
            if (scalar("SELECT COUNT(*) FROM book_categories WHERE id=?", id) == 0)
                continue;
            ok = scalar("SELECT COUNT(*) FROM book_categories WHERE id=? AND name LIKE 'QM-%'",
                        id) == 1 &&
                 execute("DELETE FROM book_categories WHERE id=?", {id}) && ok;
        }
        check("password category fixtures removed", ok);
    };
    auto change = [&](const QString &old, const QString &next, const QString &confirmation) {
        return AuthService::changePassword(own, old, next, confirmation);
    };
    check("password confirmation validated in service",
          !change(original, changed, "Different@2026").success);
    check("weak new password rejected", !change(original, "12345678", "12345678").success);
    check("short new password rejected", !change(original, "A1", "A1").success);
    check("oversized new password rejected",
          !change(original, "A1" + QString(127, 'x'), "A1" + QString(127, 'x')).success);
    check("reusing current password rejected", !change(original, original, original).success);
    check("wrong old password cannot change account",
          !change("Wrong@2026", changed, changed).success &&
              AuthService::authenticate(r.username, original).success);
    Session forged = own;
    forged.role = "admin";
    check("forged role cannot change password",
          !AuthService::changePassword(forged, original, changed, changed).success);
    forged = own;
    forged.readerId = 0;
    check("mismatched reader identity rejected",
          !AuthService::changePassword(forged, original, changed, changed).success);
    check("reader password changed", change(original, changed, changed).success);
    check("old password rejected and new password accepted",
          !AuthService::authenticate(r.username, original).success &&
              AuthService::authenticate(r.username, changed).success);
    QSqlQuery stored(database.connection());
    stored.prepare("SELECT password_hash FROM users WHERE id=?");
    stored.addBindValue(r.userId);
    check("password stored as verifiable salted hash",
          stored.exec() && stored.next() &&
              stored.value(0).toString().startsWith("pbkdf2_sha256$") &&
              stored.value(0).toString() != changed &&
              AuthService::verifyPassword(changed, stored.value(0).toString()));
    stored.finish();
    execute("UPDATE users SET status='disabled' WHERE id=?", {r.userId});
    check("disabled account password change rejected",
          !change(changed, "Disabled@2026", "Disabled@2026").success);
    execute("UPDATE users SET status='active' WHERE id=?", {r.userId});
    execute("UPDATE readers SET valid_until=DATE_SUB(CURRENT_DATE(),INTERVAL 1 DAY) WHERE id=?",
            {r.id});
    check("expired reader password change rejected",
          !change(changed, "Expired@2026", "Expired@2026").success);
    execute(
        "UPDATE readers SET valid_until=DATE_ADD(CURRENT_DATE(),INTERVAL 1 YEAR),status='suspended' WHERE id=?",
        {r.id});
    const QString suspended = "Suspended@2026";
    check("suspended valid reader may change own password",
          change(changed, suspended, suspended).success);
    execute("UPDATE readers SET status='active' WHERE id=?", {r.id});
    auto raceA = std::async(std::launch::async, [&]() {
        return AuthService::changePassword(own, suspended, "RaceA@2026", "RaceA@2026");
    });
    auto raceB = std::async(std::launch::async, [&]() {
        return AuthService::changePassword(own, suspended, "RaceB@2026", "RaceB@2026");
    });
    const auto a = raceA.get(), b = raceB.get();
    const QString current = a.success ? "RaceA@2026" : "RaceB@2026";
    check("concurrent password changes have exactly one winner",
          int(a.success) + int(b.success) == 1 &&
              AuthService::authenticate(r.username, current).success &&
              !AuthService::authenticate(r.username, suspended).success);
    const QString adminUsername = token + "Admin";
    check("temporary administrator setup",
          execute("INSERT INTO users(username,password_hash,role) VALUES(?,?,'admin')",
                  {adminUsername, AuthService::hashPassword(original)}));
    adminId = scalar("SELECT id FROM users WHERE username=?", adminUsername);
    Session temporaryAdmin;
    temporaryAdmin.userId = adminId;
    temporaryAdmin.username = adminUsername;
    temporaryAdmin.role = "admin";
    check("administrator can change own password",
          AuthService::changePassword(temporaryAdmin, original, changed, changed).success &&
              AuthService::authenticate(adminUsername, changed).success &&
              !AuthService::authenticate(adminUsername, original).success);
    {
        PasswordDialog dialog(own);
        dialog.show();
        auto *old = dialog.findChild<QLineEdit *>("oldPasswordEdit");
        auto *next = dialog.findChild<QLineEdit *>("newPasswordEdit");
        auto *confirm = dialog.findChild<QLineEdit *>("confirmNewPasswordEdit");
        check("all password fields masked", old->echoMode() == QLineEdit::Password &&
                                                next->echoMode() == QLineEdit::Password &&
                                                confirm->echoMode() == QLineEdit::Password);
        old->setText(current);
        next->setText("UiNext@2026");
        confirm->setText("Mismatch@2026");
        QTest::mouseClick(dialog.findChild<QPushButton *>("savePasswordButton"), Qt::LeftButton);
        check("password UI confirms twice without submission",
              !dialog.isBusy() && dialog.findChild<QLabel *>("passwordMessageLabel")
                                      ->text()
                                      .contains(QString::fromUtf8("不一致")));
        confirm->setText("UiNext@2026");
        old->setText("Wrong@2026");
        QTest::mouseClick(dialog.findChild<QPushButton *>("savePasswordButton"), Qt::LeftButton);
        if (dialog.isBusy()) {
            dialog.reject();
            check("password dialog cannot close during save",
                  dialog.isVisible() &&
                      !dialog.findChild<QPushButton *>("savePasswordButton")->isEnabled());
        }
        QElapsedTimer timer;
        timer.start();
        while (dialog.isBusy() && timer.elapsed() < 30000)
            QTest::qWait(20);
        check("password UI wrong old password actionable error",
              !dialog.isBusy() && dialog.isVisible() && old->text().isEmpty() &&
                  dialog.findChild<QLabel *>("passwordMessageLabel")
                      ->text()
                      .contains(QString::fromUtf8("原密码")));
        dialog.reject();
        check("cancel clears new password fields",
              next->text().isEmpty() && confirm->text().isEmpty());
    }
    {
        MainWindow window(own);
        window.show();
        waitForFixtureTable(window);
        QSignalSpy logout(&window, &MainWindow::logoutRequested);
        bool opened = false;
        QTimer::singleShot(80, [&]() {
            auto *dialog = dynamic_cast<PasswordDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            opened = true;
            dialog->findChild<QLineEdit *>("oldPasswordEdit")->setText(current);
            dialog->findChild<QLineEdit *>("newPasswordEdit")->setText("UiNext@2026");
            dialog->findChild<QLineEdit *>("confirmNewPasswordEdit")->setText("UiNext@2026");
            if (!images.isEmpty())
                dialog->grab().save(images + "/change-password.png");
            QTest::mouseClick(dialog->findChild<QPushButton *>("savePasswordButton"),
                              Qt::LeftButton);
            QElapsedTimer timer;
            timer.start();
            while (dialog->isBusy() && timer.elapsed() < 30000)
                QTest::qWait(20);
            if (dialog->isVisible())
                dialog->reject();
        });
        QTest::mouseClick(window.findChild<QPushButton *>("changePasswordButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        check("toolbar password change requests re-login",
              opened && logout.size() == 1 &&
                  AuthService::authenticate(r.username, "UiNext@2026").success &&
                  !AuthService::authenticate(r.username, current).success);
        window.close();
    }
    DataService ownData(own), adminData(admin);
    CategoryService denied(own);
    forged = own;
    forged.role = "admin";
    CategoryService fakeAdmin(forged);
    check("reader cannot list or mutate categories", !ownData.load("categories").success &&
                                                         !denied.save(0, token).success &&
                                                         !denied.remove(1).success);
    check("forged administrator category write rejected", !fakeAdmin.save(0, token).success);
    check("empty category rejected", !categories.save(0, "   ").success);
    check("long category rejected", !categories.save(0, QString(51, 'x')).success);
    check("invalid category id rejected", !categories.save(-1, token).success);
    auto category = categories.save(0, "  " + token + " 分类%_O'Reilly  ");
    check("category created with trimmed Chinese and quotes", category.success);
    if (!category.success) {
        cleanup();
        return;
    }
    fixtureCategories << category.id;
    auto list = adminData.load("categories");
    bool found = false;
    for (const auto &row : list.rows)
        if (row[0].toLongLong() == category.id)
            found = row[1].toString() == token + " 分类%_O'Reilly" && row[2].toInt() == 0;
    check("new category readable and initially unused", list.success && found);
    check("duplicate category name rejected",
          !categories.save(0, token + " 分类%_O'Reilly").success);
    auto createA = std::async(std::launch::async, [&]() {
        CategoryService service(admin);
        return service.save(0, token + "-A");
    });
    auto createB = std::async(std::launch::async, [&]() {
        CategoryService service(admin);
        return service.save(0, token + "-B");
    });
    auto resultA = createA.get(), resultB = createB.get();
    if (resultA.success)
        fixtureCategories << resultA.id;
    if (resultB.success)
        fixtureCategories << resultB.id;
    check("concurrent category allocation has distinct IDs",
          resultA.success && resultB.success && resultA.id != resultB.id);
    auto duplicateA = std::async(std::launch::async, [&]() {
        CategoryService service(admin);
        return service.save(0, token + "-DUP");
    });
    auto duplicateB = std::async(std::launch::async, [&]() {
        CategoryService service(admin);
        return service.save(0, token + "-DUP");
    });
    auto dupA = duplicateA.get(), dupB = duplicateB.get();
    if (dupA.success)
        fixtureCategories << dupA.id;
    if (dupB.success)
        fixtureCategories << dupB.id;
    check("concurrent duplicate names have one winner", int(dupA.success) + int(dupB.success) == 1);
    check("rename to existing category rejected",
          !categories.save(category.id, token + "-A").success);
    BookService books(admin);
    BookRecord book;
    book.catalogNo = token;
    book.title = "分类保护测试图书";
    book.author = "测试作者";
    book.publisher = "测试出版社";
    book.categoryId = int(category.id);
    auto made = books.saveBook(book);
    bookId = made.id;
    check("new category assignable to book", made.success);
    const auto renamed = token + "-已改名";
    check("in-use category rename succeeds", categories.save(category.id, renamed).success);
    const auto catalog = adminData.load("catalog", token);
    check("category rename reflected in book catalog",
          catalog.success && catalog.rows.size() == 1 && catalog.rows[0][3].toString() == renamed);
    check("used category cannot be deleted", !categories.remove(category.id).success);
    check(
        "book can be withdrawn for category history test",
        BookService(confirmedFixture(admin, "book.withdraw", bookId)).withdrawBook(bookId).success);
    check("withdrawn book still prevents category deletion",
          !categories.remove(category.id).success);
    {
        BookDialog dialog(books, {});
        auto *combo = dialog.findChild<QComboBox *>("categoryCombo");
        check("book form shows renamed category",
              combo && combo->findData(int(category.id)) >= 0 &&
                  combo->itemText(combo->findData(int(category.id))) == renamed);
    }
    check("unused category delete succeeds", categories.remove(resultA.id).success);
    check("duplicate category delete rejected", !categories.remove(resultA.id).success);
    check("missing category edit rejected",
          !categories.save(2147483647, token + "-missing").success);
    {
        MainWindow window(admin);
        window.show();
        waitForFixtureTable(window);
        auto *nav = window.findChild<QListWidget *>("navigation");
        for (int i = 0; i < nav->count(); ++i)
            if (nav->item(i)->data(Qt::UserRole).toString() == "categories")
                nav->setCurrentRow(i);
        waitForFixtureTable(window);
        auto *table = window.findChild<QTableWidget *>("table");
        check("admin category page has usage count and actions",
              table->columnCount() == 3 &&
                  window.findChild<QPushButton *>("newCategoryButton")->isVisible());
        QTimer::singleShot(80, [&]() {
            auto *dialog = dynamic_cast<CategoryDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            QTest::mouseClick(dialog->findChild<QPushButton *>("saveCategoryButton"),
                              Qt::LeftButton);
            check("category UI validates empty input",
                  dialog->findChild<QLabel *>("categoryMessageLabel")
                      ->text()
                      .contains(QString::fromUtf8("分类名称")));
            dialog->findChild<QLineEdit *>("categoryNameEdit")->setText(token + "-UI");
            if (!images.isEmpty())
                dialog->grab().save(images + "/category-form.png");
            QTest::mouseClick(dialog->findChild<QPushButton *>("saveCategoryButton"),
                              Qt::LeftButton);
            if (dialog->isVisible())
                dialog->reject();
        });
        QTest::mouseClick(window.findChild<QPushButton *>("newCategoryButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        const auto uiId = scalar("SELECT id FROM book_categories WHERE name=?", token + "-UI");
        if (uiId > 0)
            fixtureCategories << uiId;
        check("category UI creates and selects new row",
              uiId > 0 && table->currentRow() >= 0 &&
                  table->item(table->currentRow(), 0)->text().toLongLong() == uiId);
        if (uiId > 0) {
            QTimer::singleShot(80, [&]() {
                auto *dialog = dynamic_cast<CategoryDialog *>(QApplication::activeModalWidget());
                if (!dialog)
                    return;
                dialog->findChild<QLineEdit *>("categoryNameEdit")->setText(token + "-UI改名");
                QTest::mouseClick(dialog->findChild<QPushButton *>("saveCategoryButton"),
                                  Qt::LeftButton);
                if (dialog->isVisible())
                    dialog->reject();
            });
            QTest::mouseClick(window.findChild<QPushButton *>("editCategoryButton"),
                              Qt::LeftButton);
            waitForFixtureTable(window);
            check("category UI rename persists",
                  scalar("SELECT id FROM book_categories WHERE name=?", token + "-UI改名") == uiId);
            if (!images.isEmpty())
                window.grab().save(images + "/categories-home.png");
            QTimer::singleShot(80, []() {
                if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                    QTest::mouseClick(box->button(QMessageBox::Yes), Qt::LeftButton);
            });
            QTest::mouseClick(window.findChild<QPushButton *>("deleteCategoryButton"),
                              Qt::LeftButton);
            waitForFixtureTable(window);
            check("category UI deletes unused row",
                  scalar("SELECT COUNT(*) FROM book_categories WHERE id=?", uiId) == 0);
        }
        window.close();
    }
    cleanup();
}
