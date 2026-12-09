#include <QApplication>
#include <QTableWidget>
#include <QLabel>
#include <QListWidget>
#include <QTreeWidget>
#include <QPushButton>
#include <QLineEdit>
#include <QStackedWidget>
#include <QElapsedTimer>
#include <QDir>
#include <QTimer>
#include <QDialog>
#include <QtTest/QTest>
#include "../src/ui/mainwindow.h"
#include "../src/ui/loginwindow.h"
#include "../src/ui/theme.h"
#include "../src/core/authservice.h"
#include "../src/ui/dashboardwidget.h"
#include <cstdio>
int passed = 0, failed = 0;
void check(bool ok, const char *name) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    fflush(stdout);
    ok ? ++passed : ++failed;
}
bool waitFor(std::function<bool()> ready) {
    QElapsedTimer timer;
    timer.start();
    while (!ready() && timer.elapsed() < 30000)
        QTest::qWait(20);
    return ready();
}
int main(int argc, char **argv) {
    if (qEnvironmentVariable("LIBRARY_TEST_MODE") != "1" ||
        !qEnvironmentVariable("LIBRARY_DATABASE").startsWith("library_test_"))
        return 10;
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    applyTheme(app);
    QString images = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
    QDir().mkpath(images);
    auto admin = AuthService::authenticate("admin", "Admin@2026");
    auto reader = AuthService::authenticate("student01", "Student@2026");
    check(admin.success && reader.success, "isolated demo users authenticate");
    Session guest;
    guest.role = "guest";
    guest.username = "guest";
    guest.displayName = "游客";
    {
        LoginWindow login;
        login.show();
        QTest::qWait(150);
        check(login.grab().save(images + "/login.png"), "capture login theme");
        login.close();
    }
    for (const auto &session : QVector<Session>{admin.session, reader.session, guest}) {
        const QString role = session.isAdmin() ? "admin" : session.isGuest() ? "guest" : "reader";
        MainWindow window(session);
        window.show();
        auto *pages = window.findChild<QStackedWidget *>("workspacePages");
        auto *home = window.findChild<QPushButton *>("homeNavigationButton");
        auto *metric = window.findChild<QLabel *>("dashboardMetric0");
        auto *nav = window.findChild<QListWidget *>("navigation");
        check(pages && home && metric && nav, "homepage and sidebar widgets exist");
        auto *tree = window.findChild<QTreeWidget *>("groupedNavigation");
        check(tree && tree->topLevelItemCount() == (session.isAdmin()   ? 6
                                                    : session.isGuest() ? 2
                                                                        : 3),
              "visible grouped sidebar has role-specific categories");
        if (tree && tree->topLevelItemCount()) {
            auto *category = tree->topLevelItem(0);
            tree->scrollToItem(category);
            QTest::qWait(30);
            const bool expanded = category->isExpanded();
            QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier,
                              tree->visualItemRect(category).center());
            check(category->isExpanded() != expanded, "category click toggles expansion");
            if (!category->isExpanded()) {
                QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier,
                                  tree->visualItemRect(category).center());
            }
            if (category->childCount()) {
                auto *leaf = category->child(0);
                tree->scrollToItem(leaf);
                QTest::qWait(30);
                QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier,
                                  tree->visualItemRect(leaf).center());
                check(waitFor([&]() {
                          auto *t = window.findChild<QTableWidget *>("table");
                          return pages->currentWidget()->objectName() == "contentPanel" && t &&
                                 t->isEnabled();
                      }),
                      "visible category leaf opens business page");
                QTest::mouseClick(home, Qt::LeftButton);
            }
        }

        check(waitFor([&]() {
                  auto *s = window.findChild<QLabel *>("dashboardStatus");
                  return s && !s->text().contains("正在") && metric->text() != "--";
              }),
              "homepage metrics load asynchronously");
        check(pages->currentWidget()->objectName() == "dashboardRoot" && home->isChecked(),
              "login opens business overview homepage");
        for (auto size : {QSize(1440, 920), QSize(1000, 680)}) {
            window.resize(size);
            QTest::qWait(120);
            check(window.grab().save(images + "/" + role + "-home-" +
                                     QString::number(size.width()) + ".png"),
                  "capture responsive home screenshot");
        }
        for (int i = 0; i < nav->count(); ++i) {
            nav->setCurrentRow(i);
            check(waitFor([&]() {
                      auto *t = window.findChild<QTableWidget *>("table");
                      return t && t->isEnabled();
                  }),
                  "sidebar page loads after leaving homepage");
            check(pages->currentWidget()->objectName() == "contentPanel",
                  "sidebar shows original business page");
            check(window.findChild<QTableWidget *>("table")->columnCount() > 0,
                  "business page retains expected table columns");
        }
        QTest::mouseClick(home, Qt::LeftButton);
        check(waitFor([&]() {
                  return home->isChecked() &&
                         pages->currentWidget()->objectName() == "dashboardRoot";
              }),
              "home navigation returns to overview");
        auto *search = window.findChild<QLineEdit *>("globalCatalogSearch");
        search->setText("BOOK-0001");
        QTest::keyClick(search, Qt::Key_Return);
        check(waitFor([&]() {
                  auto *t = window.findChild<QTableWidget *>("table");
                  return nav->currentRow() == 0 && t && t->isEnabled();
              }),
              "global search navigates to existing catalog");
        check(window.findChild<QLineEdit *>("searchEdit")->text() == "BOOK-0001",
              "global search forwards keyword");
        window.resize(1440, 920);
        QTest::qWait(100);
        check(window.grab().save(images + "/" + role + "-catalog.png"),
              "capture original table dark theme");
        QTest::mouseClick(home, Qt::LeftButton);
        if (!session.isGuest()) {
            const auto name = session.isAdmin() ? "supplyDeskButton" : "readingDiscoveryButton";
            auto *button = window.findChild<QPushButton *>(name);
            bool opened = false;
            QTimer closer;
            closer.setInterval(100);
            QObject::connect(&closer, &QTimer::timeout, &window, [&]() {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dialog)
                    return;
                opened = true;
                for (auto *close : dialog->findChildren<QPushButton *>())
                    if (close->text() == "关闭" && close->isEnabled()) {
                        dialog->grab().save(images + "/" + role + "-service.png");
                        dialog->reject();
                        break;
                    }
            });
            closer.start();
            button->click();
            closer.stop();
            check(opened, "existing service dialog opens and closes after background read");
        }
        window.close();
        QTest::qWait(40);
    }
    if (qEnvironmentVariable("LIBRARY_UI_INSPECT") == "1") {
        MainWindow inspect(admin.session);
        inspect.setWindowTitle("LibrarySystem - isolated preview");
        inspect.show();
        QTimer::singleShot(120000, &app, &QCoreApplication::quit);
        app.exec();
    }
    printf("Dashboard UI checks: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
