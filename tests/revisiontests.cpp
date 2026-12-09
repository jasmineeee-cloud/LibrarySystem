#include "confirmed.h"
#include "revisiontests.h"
#include "../src/services/revisionservice.h"
#include "../src/ui/revisionui.h"
#include "../src/core/authservice.h"
#include "../src/services/bookservice.h"
#include "../src/services/categoryservice.h"
#include "../src/services/readerservice.h"
#include "../src/ui/readerdialog.h"
#include "../src/services/loanservice.h"
#include "../src/ui/mainwindow.h"
#include <QSqlQuery>
#include <QUuid>
#include <QListWidget>
#include <QLabel>
#include <QTableWidget>
#include <QPushButton>
#include <QComboBox>
#include <QDateEdit>
#include <QInputDialog>
#include <QDialog>
#include <QApplication>
#include <QTimer>
#include <QElapsedTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QtTest/QTest>
#include <cstdio>

void runRevisionTests(const Session &admin, const QString &images,
                      const std::function<void(const char *, bool)> &check) {
    Database database;
    QString error;
    if (!database.open(&error)) {
        check("revision database", false);
        return;
    }
    auto execute = [&](const QString &sql, const QList<QVariant> &args = {}) {
        QSqlQuery q(database.connection());
        q.prepare(sql);
        for (const auto &value : args)
            q.addBindValue(value);
        return q.exec();
    };
    auto scalar = [&](const QString &sql, const QVariant &id) -> qint64 {
        QSqlQuery q(database.connection());
        q.prepare(sql);
        q.addBindValue(id);
        return q.exec() && q.next() ? q.value(0).toLongLong() : -1;
    };
    auto contains = [](const TableData &data, qint64 id) {
        for (const auto &row : data.rows)
            if (row[0].toLongLong() == id)
                return true;
        return false;
    };
    const auto token =
        "QDOC-" + QUuid::createUuid().toString(QUuid::WithoutBraces).remove('-').left(10);
    RevisionService service(admin);
    CategoryService categories(admin);
    ReaderService readers(admin);
    BookService books(admin);
    const auto category = categories.save(0, token);
    QVector<ReaderRecord> people;
    QVector<qint64> notices, sourceIds, extraUsers;
    qint64 bookId = 0, typeId = 0;
    auto cleanup = [&]() {
        bool ok = true;
        for (auto id : notices)
            ok = execute("DELETE FROM announcements WHERE id=? AND title LIKE ?",
                         {id, "%" + token + "%"}) &&
                 ok;
        for (auto id : sourceIds)
            ok = execute("DELETE FROM library_sources WHERE id=? AND name LIKE ?",
                         {id, "%" + token + "%"}) &&
                 ok;
        for (const auto &r : people) {
            ok = execute("DELETE FROM messages WHERE user_id=?", {r.userId}) &&
                 execute("DELETE FROM reservations WHERE reader_id=?", {r.id}) &&
                 execute("DELETE FROM loans WHERE reader_id=?", {r.id}) &&
                 execute("DELETE FROM readers WHERE id=? AND reader_no LIKE 'QDOC-%'", {r.id}) &&
                 execute("DELETE FROM users WHERE id=? AND username LIKE 'QDOC-%'", {r.userId}) &&
                 ok;
        }
        for (auto id : extraUsers)
            ok = execute("DELETE FROM users WHERE id=? AND username LIKE 'QDOC-%'", {id}) && ok;
        if (bookId)
            ok = execute("DELETE FROM book_copies WHERE book_id=?", {bookId}) &&
                 execute("DELETE FROM books WHERE id=? AND catalog_no LIKE 'QDOC-%'", {bookId}) &&
                 ok;
        if (typeId)
            ok = execute("DELETE FROM reader_types WHERE id=? AND name LIKE 'QDOC-%'", {typeId}) &&
                 ok;
        if (category.success)
            ok = categories.remove(category.id).success && ok;
        check("document revision fixtures cleaned", ok);
    };
    check("schema incremented without reset",
          scalar("SELECT version FROM schema_info WHERE id=?", 1) == 2);
    auto guest = AuthService::authenticate("", "");
    check("blank credentials create restricted guest", guest.success && guest.session.isGuest());
    DataService guestData(guest.session);
    RevisionService guestService(guest.session);
    check("guest can inspect catalog but not private records",
          guestData.load("catalog").success && !guestData.load("readers").success &&
              !guestData.load("myloans").success && !guestData.report("loanhistory").success &&
              !guestService.list("accounts_full").success);
    const auto guestOverview = guestData.overview();
    check("guest overview labels identify public scope",
          guestOverview.success && guestOverview.headers.contains("当前身份") &&
              !guestOverview.rows.isEmpty() && guestOverview.rows[0][2].toString() == "游客");
    auto types = service.list("reader_types");
    bool undergraduate = false, graduate = false, staff = false;
    for (const auto &row : types.rows) {
        undergraduate = undergraduate || row[1].toString() == "本科生";
        graduate = graduate || row[1].toString() == "研究生";
        staff = staff || row[1].toString() == "职工";
    }
    check("document reader types added preserving original types",
          types.success && undergraduate && graduate && staff);
    QVariantMap rule = {{"name", token + "类型"}, {"max_loans", 2},      {"loan_days", 25},
                        {"max_renewals", 1},      {"renewal_days", 10},  {"max_reservations", 2},
                        {"valid_years", 3},       {"fine_rate", "0.50"}, {"remarks", "规则测试"}};
    auto type = service.save("reader_type", 0, rule);
    typeId = type.id;
    check("administrator creates loan rule", type.success);
    auto badRule = rule;
    badRule["max_loans"] = 0;
    check("invalid rule rejected", !service.save("reader_type", 0, badRule).success);
    for (int i = 0; i < 2; ++i) {
        ReaderRecord r;
        r.username = token + QString::number(i);
        r.readerNo = r.username;
        r.name = "文档验收读者";
        r.department = token + QString("学院%1").arg(i);
        r.typeId = i == 0 ? int(typeId) : 1;
        r.validUntil = QDate::currentDate().addYears(2);
        auto made = readers.saveReader(r, "Document@2026");
        if (!made.success) {
            check("revision reader fixture", false);
            cleanup();
            return;
        }
        r.id = made.id;
        r.userId = made.userId;
        people << r;
    }
    const auto own = AuthService::authenticate(people[0].username, "Document@2026").session,
               other = AuthService::authenticate(people[1].username, "Document@2026").session;
    RevisionService reader(own), otherReader(other);
    check("reader cannot change administrative rules",
          !reader.save("reader_type", 0, rule).success &&
              !reader.remove("reader_type", typeId).success);
    check("used reader type cannot be deleted", !service.remove("reader_type", typeId).success);
    {
        ReaderDialog dialog(admin);
        auto *combo = dialog.findChild<QComboBox *>("readerTypeCombo");
        combo->setCurrentIndex(combo->findData(int(typeId)));
        check("new certificate expiry follows selected category",
              dialog.findChild<QDateEdit *>("readerValidUntilEdit")->date() ==
                  QDate::currentDate().addYears(3));
    }
    BookRecord book;
    book.catalogNo = token;
    book.title = "文档验收价格图书";
    book.author = "测试作者";
    book.publisher = "文档验收出版社";
    book.categoryId = int(category.id);
    book.publicationDate = QDate(2008, 2, 1);
    auto madeBook = books.saveBook(book);
    bookId = madeBook.id;
    check("revision book fixture", madeBook.success);
    if (!madeBook.success) {
        cleanup();
        return;
    }
    check("book price pages remarks maintained",
          service
              .save("book_extra", bookId,
                    {{"price", "35.00"}, {"page_count", "280"}, {"remarks", "文档价格范围样例"}})
              .success);
    check(
        "invalid price refused",
        !service
             .save("book_extra", bookId, {{"price", "-1"}, {"page_count", "280"}, {"remarks", ""}})
             .success);
    auto advanced = guestService.advancedCatalog({{"publisher", "文档验收出版社"},
                                                  {"min_price", "20"},
                                                  {"max_price", "40"},
                                                  {"published_from", "2000-01-01"},
                                                  {"published_to", "2010-12-31"}});
    bool found = false;
    for (const auto &row : advanced.rows)
        if (row[0].toString() == token)
            found = row[9].toDouble() == 35;
    check("publisher price and inclusive publication search", advanced.success && found);
    check("invalid price bounds rejected",
          !reader.advancedCatalog({{"min_price", "40"}, {"max_price", "20"}}).success);
    check("category keywords and remarks maintained",
          service
              .save("category_extra", category.id,
                    {{"keywords", "科普,技术"}, {"remarks", "分类说明"}})
              .success);
    check("reader complete fields maintained", service
                                                   .save("reader_extra", people[0].id,
                                                         {{"gender", "女"},
                                                          {"phone", "13800000000"},
                                                          {"address", "演示住址"},
                                                          {"card_date", "2026-10-01"},
                                                          {"remarks", "办证备注"}})
                                                   .success);
    check("reader can modify own contacts", reader
                                                .save("contact", people[1].id,
                                                      {{"gender", "其他"},
                                                       {"phone", "13900000000"},
                                                       {"address", "自己的联系地址"},
                                                       {"email", "own@example.invalid"},
                                                       {"remarks", "联系备注"},
                                                       {"department", people[1].department}})
                                                .success);
    QString formError;
    auto personal = reader.form("contact", 0, formError);
    auto second = otherReader.form("contact", 0, formError);
    check("self edit cannot target another reader or alter college",
          personal.value("phone").toString() == "13900000000" &&
              second.value("phone").toString().isEmpty() &&
              scalar("SELECT COUNT(*) FROM readers WHERE id=? AND department LIKE '%学院0'",
                     people[0].id) == 1);
    auto adminAccount = service.save("account", 0,
                                     {{"username", token + "Admin"},
                                      {"password", "NewAdmin@2026"},
                                      {"confirmation", "NewAdmin@2026"},
                                      {"status", "active"}});
    if (adminAccount.success)
        extraUsers << adminAccount.id;
    check("administrator account creation with hash",
          adminAccount.success &&
              AuthService::authenticate(token + "Admin", "NewAdmin@2026").success);
    check("current administrator cannot retire self",
          !service.remove("account", admin.userId).success);
    check("account rename reset and lock",
          RevisionService(confirmedFixture(admin, "account.protect", adminAccount.id))
                  .save("account", adminAccount.id,
                        {{"username", token + "Renamed"},
                         {"password", "ResetAdmin@2026"},
                         {"confirmation", "ResetAdmin@2026"},
                         {"status", "disabled"}})
                  .success &&
              !AuthService::authenticate(token + "Renamed", "ResetAdmin@2026").success);
    check("account unlock preserves new credential",
          service.save("account", adminAccount.id,
                       {{"username", token + "Renamed"},
                        {"password", ""},
                        {"confirmation", ""},
                        {"status", "active"}})
                  .success &&
              AuthService::authenticate(token + "Renamed", "ResetAdmin@2026").success);
    check("reader cannot create administrators", !reader
                                                      .save("account", 0,
                                                            {{"username", token + "Hack"},
                                                             {"password", "Hack@2026"},
                                                             {"confirmation", "Hack@2026"},
                                                             {"status", "active"}})
                                                      .success);
    check("revision copies created",
          books.addCopies(bookId, token, 1, 2, "QA-04", QDate::currentDate()).success);
    LoanService self(own), otherSelf(other), librarian(admin);
    auto loan = self.selfBorrow(token);
    check("reader self borrow works", loan.success);
    check("borrow snapshots configured fee and period",
          scalar("SELECT TIMESTAMPDIFF(DAY,borrowed_at,due_at) FROM loans WHERE id=?", loan.id) ==
              25);
    check("other reader cannot return this loan", !otherSelf.returnLoan(loan.id).success);
    check("owner self return works", self.returnLoan(loan.id).success);
    auto late = self.selfBorrow(token);
    execute(
        "UPDATE loans SET borrowed_at=DATE_SUB(NOW(),INTERVAL 3 DAY),due_at=DATE_SUB(NOW(),INTERVAL 1 HOUR) WHERE id=?",
        {late.id});
    auto privateLoans = DataService(own).load("myloans");
    check("fee calculated from loan snapshot", privateLoans.success &&
                                                   !privateLoans.rows.isEmpty() &&
                                                   privateLoans.rows[0][8].toDouble() == 0.5);
    check("reader cannot issue reminders", !reader.remind(late.id).success);
    check("admin sends in-app overdue reminder", service.remind(late.id).success);
    auto ownMessages = reader.list("messages");
    check("message delivery restricted to recipient",
          ownMessages.success && !ownMessages.rows.isEmpty() &&
              otherReader.list("messages").rows.isEmpty() &&
              !guestService.list("messages").success);
    qint64 messageId = ownMessages.rows[0][0].toLongLong();
    otherReader.markRead(messageId);
    check("other reader cannot mark private message",
          scalar("SELECT CAST(is_read AS UNSIGNED) FROM messages WHERE id=?", messageId) == 0);
    reader.markRead(messageId);
    check("recipient marks own message read",
          scalar("SELECT CAST(is_read AS UNSIGNED) FROM messages WHERE id=?", messageId) == 1);
    check("overdue account can be locked",
          RevisionService(confirmedFixture(admin, "account.lockoverdue", late.id))
                  .lockOverdue(late.id)
                  .success &&
              !AuthService::authenticate(people[0].username, "Document@2026").success);
    check("admin unlocks overdue account", service
                                               .save("account", people[0].userId,
                                                     {{"username", people[0].username},
                                                      {"password", ""},
                                                      {"confirmation", ""},
                                                      {"status", "active"}})
                                               .success);
    check("locked or overdue loan can still be returned by owner",
          self.returnLoan(late.id).success);
    for (const auto &dept : QStringList{"", people[0].department, people[1].department}) {
        auto notice = service.save(
            "announcement", 0,
            {{"title", token + "通知"}, {"body", "学院借阅信息样例"}, {"department", dept}});
        if (notice.success)
            notices << notice.id;
    }
    check("public and college announcements published", notices.size() == 3);
    if (notices.size() == 3) {
        auto publicList = guestService.list("announcements"),
             ownList = reader.list("announcements");
        check("guest sees only public announcement", contains(publicList, notices[0]) &&
                                                         !contains(publicList, notices[1]) &&
                                                         !contains(publicList, notices[2]));
        check("college reader cannot read other college announcement",
              contains(ownList, notices[0]) && contains(ownList, notices[1]) &&
                  !contains(ownList, notices[2]));
    }
    auto department = service.publishDepartment(people[0].department);
    if (department.success) {
        notices << department.id;
        execute("UPDATE announcements SET title=? WHERE id=?", {token + "学院通报", department.id});
    }
    check("college report publishes snapshot", department.success);
    QTcpServer server;
    server.listen(QHostAddress::LocalHost, 0);
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&]() {
        auto *socket = server.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket]() {
            socket->readAll();
            auto body = QJsonDocument(QJsonArray{QJsonObject{{"id", "EXT-TEST"},
                                                             {"title", "测试外馆资料"},
                                                             {"author", "测试外馆作者"},
                                                             {"publisher", "其他馆"},
                                                             {"available", 1},
                                                             {"summary", "测试专用接口"}}})
                            .toJson();
            socket->write(
                "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " +
                QByteArray::number(body.size()) + "\r\n\r\n" + body);
            socket->disconnectFromHost();
        });
        QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    });
    QVariantMap source = {{"name", token + "外馆"},
                          {"url", QString("http://127.0.0.1:%1/catalog").arg(server.serverPort())},
                          {"allowed_users", people[0].username},
                          {"allowed_ips", "127.0.0.1"},
                          {"enabled", 1}};
    auto configured = service.save("source", 0, source);
    if (configured.success)
        sourceIds << configured.id;
    check("admin configures external source", configured.success);
    check("reader cannot alter external ACL",
          !reader.save("source", configured.id, source).success);
    {
        MainWindow window(own);
        window.show();
        waitForFixtureTable(window);
        auto *nav = window.findChild<QListWidget *>("navigation");
        auto *table = window.findChild<QTableWidget *>("table");
        auto navigate = [&](const QString &key) {
            for (int i = 0; i < nav->count(); ++i)
                if (nav->item(i)->data(Qt::UserRole).toString() == key) {
                    nav->setCurrentRow(i);
                    waitForFixtureTable(window);
                    return;
                }
        };
        auto selectSource = [&]() {
            QTest::mouseClick(window.findChild<QPushButton *>("refreshButton"), Qt::LeftButton);
            waitForFixtureTable(window);
            for (int i = 0; i < table->rowCount(); ++i)
                if (table->item(i, 0)->text().toLongLong() == configured.id)
                    table->selectRow(i);
        };
        navigate("sources");
        selectSource();
        QTimer::singleShot(80, []() {
            if (auto *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget())) {
                dialog->setTextValue("测试外馆");
                dialog->accept();
            }
        });
        QTest::mouseClick(window.findChild<QPushButton *>("externalQueryButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < 10000 && table->columnCount() != 6)
            QTest::qWait(20);
        check("actual HTTP external catalog request and rendering",
              table->columnCount() == 6 && table->rowCount() == 1 &&
                  table->item(0, 0)->text() == "EXT-TEST");
        if (!images.isEmpty())
            window.grab().save(images + "/external-catalog.png");
        selectSource();
        QTimer::singleShot(80, []() {
            if (auto *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget()))
                dialog->accept();
        });
        QTest::mouseClick(window.findChild<QPushButton *>("externalQueryButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        navigate("profile");
        QTest::qWait(350);
        check("late external reply cannot overwrite another page",
              table->rowCount() == 1 && table->item(0, 0)->text() == people[0].readerNo);
        navigate("sources");
        source["allowed_users"] = "nobody";
        service.save("source", configured.id, source);
        selectSource();
        QTest::mouseClick(window.findChild<QPushButton *>("externalQueryButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        check("external username allowlist denies unauthorized reader",
              window.findChild<QLabel *>("statusLabel")->text().contains("访问范围"));
        source["allowed_users"] = people[0].username;
        source["allowed_ips"] = "203.0.113.1";
        service.save("source", configured.id, source);
        selectSource();
        QTest::mouseClick(window.findChild<QPushButton *>("externalQueryButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        check("external IP allowlist denies unlisted machine",
              window.findChild<QLabel *>("statusLabel")->text().contains("访问范围"));
        navigate("profile");
        check("reader personal edit action visible",
              window.findChild<QPushButton *>("contactButton")->isVisible());
        window.close();
    }
    {
        MainWindow window(guest.session);
        window.show();
        waitForFixtureTable(window);
        auto *nav = window.findChild<QListWidget *>("navigation");
        check("guest navigation excludes private reader operations",
              nav->count() == 4 &&
                  !window.findChild<QPushButton *>("changePasswordButton")->isVisible() &&
                  !window.findChild<QPushButton *>("selfBorrowButton")->isVisible());
        if (!images.isEmpty())
            window.grab().save(images + "/guest-catalog.png");
        window.close();
    }
    {
        MainWindow window(admin);
        window.show();
        waitForFixtureTable(window);
        auto *nav = window.findChild<QListWidget *>("navigation");
        for (int i = 0; i < nav->count(); ++i)
            if (nav->item(i)->data(Qt::UserRole).toString() == "reader_types")
                nav->setCurrentRow(i);
        waitForFixtureTable(window);
        if (!images.isEmpty())
            window.grab().save(images + "/reader-type-rules.png");
        QTimer::singleShot(80, []() {
            if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
                dialog->accept();
        });
        QTest::mouseClick(window.findChild<QPushButton *>("helpButton"), Qt::LeftButton);
        waitForFixtureTable(window);
        check("built-in online help opens and closes", window.isVisible());
        window.close();
    }
    QElapsedTimer elapsed;
    elapsed.start();
    qint64 maximum = 0;
    bool performance = true;
    for (int i = 0; i < 200; ++i) {
        QElapsedTimer request;
        request.start();
        auto result = guestService.advancedCatalog({{"publisher", "文档验收出版社"}});
        maximum = qMax(maximum, request.elapsed());
        performance = performance && result.success && request.elapsed() < 20000;
    }
    printf("PERFORMANCE: 200 queries; max=%lld ms; total=%lld ms\n",
           static_cast<long long>(maximum), static_cast<long long>(elapsed.elapsed()));
    check("200 repeated queries meet documented 20-second target", performance);
    cleanup();
}
