#include <QTreeWidgetItemIterator>
#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "dashboardwidget.h"
#include "../core/asyncquery.h"
#include "revisionui.h"
#include "navigationgroups.h"
#include <QTreeWidget>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QFrame>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QMenu>
#include <QListWidget>

// 首页与原业务页面共用侧栏，保留原按钮及权限校验，支持首页与业务列表切换。
// 分类树负责展示，内部导航保留原页面路由，避免界面整理改变业务入口。
void MainWindow::setupDashboard() {
    ui->outerLayout->removeItem(ui->headerLayout);
    ui->bodyLayout->removeWidget(ui->navigation);
    ui->bodyLayout->removeWidget(ui->contentPanel);
    ui->outerLayout->setContentsMargins(0, 0, 0, 0);
    ui->outerLayout->setSpacing(0);
    ui->bodyLayout->setSpacing(0);
    auto *sidebar = new QFrame;
    sidebar->setObjectName("appSidebar");
    sidebar->setFixedWidth(216);
    auto *side = new QVBoxLayout(sidebar);
    side->setContentsMargins(14, 24, 14, 16);
    side->setSpacing(12);
    auto *brand = new QLabel("校园图书馆");
    brand->setObjectName("sidebarBrand");
    side->addWidget(brand);
    auto *role = new QLabel(m_session.isAdmin()   ? "管理工作台"
                            : m_session.isGuest() ? "游客访问"
                                                  : "读者中心");
    role->setObjectName("dashboardMuted");
    side->addWidget(role);
    m_homeButton = new QPushButton("首页概览");
    m_homeButton->setObjectName("homeNavigationButton");
    m_homeButton->setCheckable(true);
    side->addWidget(m_homeButton);
    connect(m_homeButton, &QPushButton::clicked, this, &MainWindow::showHome);
    auto *group = new QLabel("业务与服务");
    group->setObjectName("dashboardMuted");
    side->addWidget(group);
    ui->navigation->setMinimumWidth(0);
    ui->navigation->setMaximumWidth(16777215);
    ui->navigation->hide();
    auto *tree = new QTreeWidget;
    tree->setObjectName("groupedNavigation");
    tree->setHeaderHidden(true);
    tree->setIndentation(14);
    tree->setExpandsOnDoubleClick(false);
    tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tree->setMinimumWidth(0);
    QVector<NavigationEntry> entries;
    for (int i = 0; i < ui->navigation->count(); ++i) {
        auto *item = ui->navigation->item(i);
        entries.push_back({item->text(), item->data(Qt::UserRole).toString()});
    }
    const auto groups = navigationGroups(m_session, entries);
    for (int i = 0; i < groups.size(); ++i) {
        auto *category = new QTreeWidgetItem(tree, {groups[i].title});
        category->setFlags(Qt::ItemIsEnabled);
        category->setExpanded(i == 0);
        QFont font = category->font(0);
        font.setBold(true);
        category->setFont(0, font);
        for (const auto &entry : groups[i].entries) {
            auto *leaf = new QTreeWidgetItem(category, {entry.title});
            leaf->setData(0, Qt::UserRole, entry.key);
            leaf->setToolTip(0, entry.title);
        }
    }
    side->addWidget(tree, 1);
    auto syncTree = [this, tree]() {
        const auto *current = ui->navigation->currentItem();
        const QString key = current ? current->data(Qt::UserRole).toString() : QString();
        QSignalBlocker blocked(tree);
        tree->clearSelection();
        tree->setCurrentItem(nullptr);
        if (key.isEmpty())
            return;
        QTreeWidgetItemIterator it(tree);
        while (*it) {
            if ((*it)->data(0, Qt::UserRole).toString() == key) {
                (*it)->parent()->setExpanded(true);
                tree->setCurrentItem(*it);
                tree->scrollToItem(*it);
                return;
            }
            ++it;
        }
    };
    connect(ui->navigation, &QListWidget::currentRowChanged, this, [syncTree](int) { syncTree(); });
    connect(tree, &QTreeWidget::itemClicked, this,
            [this, tree, syncTree](QTreeWidgetItem *item, int) {
                if (!item->parent()) {
                    item->setExpanded(!item->isExpanded());
                    return;
                }
                const auto key = item->data(0, Qt::UserRole).toString();
                if (key.startsWith("button:")) {
                    if (auto *button = findChild<QPushButton *>(key.mid(7)))
                        button->click();
                    syncTree();
                } else
                    dashboardAction(key);
            });
    auto *identity =
        new QLabel(m_session.displayName.isEmpty() ? m_session.username : m_session.displayName);
    identity->setTextFormat(Qt::PlainText);
    identity->setWordWrap(true);
    side->addWidget(identity);
    auto *logout = new QPushButton("退出登录");
    logout->setObjectName("sidebarLogoutButton");
    side->addWidget(logout);
    connect(logout, &QPushButton::clicked, ui->logoutButton, &QPushButton::click);
    QVector<QPushButton *> oldButtons;
    for (auto *b : findChildren<QPushButton *>())
        if (ui->headerLayout->indexOf(b) >= 0 && b != ui->logoutButton &&
            !(m_session.isGuest() && b->objectName() == "changePasswordButton"))
            oldButtons << b;
    ui->appTitle->hide();
    ui->roleLabel->hide();
    ui->welcomeLabel->hide();
    ui->logoutButton->hide();
    while (auto *item = ui->headerLayout->takeAt(0)) {
        if (item->widget())
            item->widget()->hide();
        delete item;
    }
    auto *right = new QWidget;
    right->setObjectName("appWorkspace");
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(22, 14, 22, 18);
    rightLayout->setSpacing(18);
    auto *toolbar = new QFrame;
    toolbar->setObjectName("appToolbar");
    toolbar->setLayout(ui->headerLayout);
    ui->headerLayout->setContentsMargins(10, 8, 10, 8);
    ui->headerLayout->setSpacing(12);
    auto *search = new QLineEdit;
    search->setObjectName("globalCatalogSearch");
    search->setPlaceholderText("搜索书名、作者或图书编号，按回车检索");
    search->setClearButtonEnabled(true);
    search->setMaxLength(100);
    ui->headerLayout->addWidget(search, 1);
    auto *more = new QToolButton;
    more->setText("更多服务");
    more->setObjectName("workspaceMoreButton");
    more->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(more);
    for (auto *b : oldButtons) {
        auto *a = menu->addAction(b->text());
        connect(a, &QAction::triggered, b, &QPushButton::click);
        connect(menu, &QMenu::aboutToShow, this, [a, b]() { a->setEnabled(b->isEnabled()); });
    }
    more->setMenu(menu);
    ui->headerLayout->addWidget(more);
    rightLayout->addWidget(toolbar);
    m_pages = new QStackedWidget;
    m_pages->setObjectName("workspacePages");
    m_dashboard = new DashboardWidget(
        m_session, [this](const QString &key) { dashboardAction(key); }, m_pages);
    m_pages->addWidget(m_dashboard);
    m_pages->addWidget(ui->contentPanel);
    rightLayout->addWidget(m_pages, 1);
    ui->bodyLayout->addWidget(sidebar);
    ui->bodyLayout->addWidget(right, 1);
    connect(search, &QLineEdit::returnPressed, this, [this, search]() {
        dashboardAction("catalog");
        if (m_revision->advancedActive()) {
            auto *clear = findChild<QPushButton *>("clearAdvancedButton");
            if (clear)
                clear->click();
        }
        ui->searchEdit->setText(search->text());
        reload();
    });
    connect(ui->navigation, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0)
            return;
        m_isHome = false;
        m_homeButton->setChecked(false);
        m_dashboard->invalidate();
        m_pages->setCurrentWidget(ui->contentPanel);
    });
    resize(1440, 920);
}
void MainWindow::showHome() {
    m_isHome = true;
    m_queries->invalidate();
    m_revision->context("home");
    m_homeButton->setChecked(true);
    ui->navigation->setCurrentRow(-1);
    m_pages->setCurrentWidget(m_dashboard);
    m_export->setEnabled(false);
    m_dashboard->refresh();
}
void MainWindow::dashboardAction(const QString &key) {
    if (key == "home") {
        showHome();
        return;
    }
    if (key == "action:supply" || key == "action:discovery") {
        const char *name = key == "action:supply" ? "supplyDeskButton" : "readingDiscoveryButton";
        if (auto *button = findChild<QPushButton *>(name))
            button->click();
        return;
    }
    const auto resource = key == "action:borrow"      ? QString("loans")
                          : key == "action:newBook"   ? QString("catalog")
                          : key == "action:newReader" ? QString("readers")
                                                      : key;
    for (int i = 0; i < ui->navigation->count(); ++i)
        if (ui->navigation->item(i)->data(Qt::UserRole).toString() == resource) {
            m_isHome = false;
            m_homeButton->setChecked(false);
            m_dashboard->invalidate();
            m_pages->setCurrentWidget(ui->contentPanel);
            ui->navigation->setCurrentRow(i);
            if (auto *tree = findChild<QTreeWidget *>("groupedNavigation")) {
                QTreeWidgetItemIterator it(tree);
                while (*it) {
                    if ((*it)->data(0, Qt::UserRole).toString() == resource) {
                        (*it)->parent()->setExpanded(true);
                        tree->setCurrentItem(*it);
                        tree->scrollToItem(*it);
                        break;
                    }
                    ++it;
                }
            }
            if (key == "action:borrow")
                borrowBook();
            else if (key == "action:newBook")
                editBook(true);
            else if (key == "action:newReader")
                editReader(true);
            return;
        }
}
