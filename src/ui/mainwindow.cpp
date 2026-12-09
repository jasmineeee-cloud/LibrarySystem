#include "auditui.h"
#include "../recommendation/readingdiscovery.h"
#include "../analytics/demanddialog.h"
#include "../core/asyncquery.h"
#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QHeaderView>
#include <QDateTime>
#include <QHBoxLayout>
#include <QCheckBox>
#include <QMessageBox>
#include "bookdialogs.h"
#include "readerdialog.h"
#include "loandialog.h"
#include "../services/circulationservice.h"
#include "managementdialogs.h"
#include "../services/categoryservice.h"
#include "revisionui.h"
#include <QTimer>
#include <QApplication>
#include <QGridLayout>
#include <QDateEdit>
#include <QComboBox>
#include <QSignalBlocker>
#include <QPlainTextEdit>
#include <QVBoxLayout>
#include "../backup/backupdialog.h"

MainWindow::MainWindow(const Session &session, QWidget *parent)
    : QMainWindow(parent), ui(new Ui::MainWindow), m_session(session), m_data(session),
      m_books(session), m_readers(session) {
    ui->setupUi(this);
    m_queries = new AsyncQuery(this);
    if (session.isAdmin() || session.role == "reader") {
        auto *supply = new QPushButton(session.isAdmin() ? "馆藏供需" : "预约助手", this);
        supply->setObjectName("supplyDeskButton");
        ui->headerLayout->insertWidget(ui->headerLayout->indexOf(ui->logoutButton), supply);
        connect(supply, &QPushButton::clicked, this, [this]() {
            QString code;
            if (m_tableResource == "catalog" && ui->table->currentRow() >= 0 &&
                ui->table->item(ui->table->currentRow(), 0))
                code = ui->table->item(ui->table->currentRow(), 0)->text();
            SupplyDesk::show(m_session, this, code, [this](const QString &selected) {
                ui->navigation->setCurrentRow(0);
                ui->searchEdit->setText(selected);
                auto *clear = findChild<QPushButton *>("clearAdvancedButton");
                if (clear && m_revision->advancedActive())
                    clear->click();
                ui->searchButton->click();
            });
        });
    }

    if (session.isAdmin() || session.role == "reader") {
        auto *discovery = new QPushButton("阅读发现", this);
        discovery->setObjectName("readingDiscoveryButton");
        ui->headerLayout->insertWidget(ui->headerLayout->indexOf(ui->logoutButton), discovery);
        connect(discovery, &QPushButton::clicked, this, [this]() {
            ReadingDiscovery::show(m_session, this, [this](const QString &code) {
                ui->navigation->setCurrentRow(0);
                ui->searchEdit->setText(code);
                auto *clear = findChild<QPushButton *>("clearAdvancedButton");
                if (clear && m_revision->advancedActive())
                    clear->click();
                ui->searchButton->click();
            });
        });
    }
    if (session.isAdmin()) {
        auto *audit = new QPushButton("操作审计", this);
        audit->setObjectName("auditLogButton");
        ui->headerLayout->insertWidget(ui->headerLayout->indexOf(ui->logoutButton), audit);
        connect(audit, &QPushButton::clicked, this, [this]() { AuditUi::show(m_session, this); });
    }
    m_export = new QPushButton("导出与打印", this);
    m_export->setObjectName("exportReportButton");
    ui->headerLayout->insertWidget(ui->headerLayout->indexOf(ui->logoutButton), m_export);
    connect(m_export, &QPushButton::clicked, this, &MainWindow::exportReport);
    if (session.isAdmin()) {
        auto *backup = new QPushButton("备份与恢复", this);
        backup->setObjectName("backupRestoreButton");
        ui->headerLayout->insertWidget(ui->headerLayout->indexOf(ui->logoutButton), backup);
        connect(backup, &QPushButton::clicked, this, [this]() {
            BackupDialog dialog(m_session, this);
            dialog.exec();
        });
    }
    auto *passwordButton = new QPushButton(QString::fromUtf8("修改密码"));
    passwordButton->setObjectName("changePasswordButton");
    ui->headerLayout->insertWidget(ui->headerLayout->indexOf(ui->logoutButton), passwordButton);
    passwordButton->setVisible(!session.isGuest());
    connect(passwordButton, &QPushButton::clicked, this, &MainWindow::changePassword);
    setWindowTitle(QString::fromUtf8("校园图书馆 · ") +
                   (session.isGuest()   ? QString::fromUtf8("游客浏览")
                    : session.isAdmin() ? QString::fromUtf8("管理员工作台")
                                        : QString::fromUtf8("读者中心")));
    ui->roleLabel->setText(session.isGuest()   ? QString::fromUtf8("游客浏览")
                           : session.isAdmin() ? QString::fromUtf8("管理员工作台")
                                               : QString::fromUtf8("读者中心"));
    ui->welcomeLabel->setText(
        QString::fromUtf8("欢迎，%1  ·  %2").arg(session.displayName, session.username));
    ui->table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ui->table->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->table->setSelectionMode(QAbstractItemView::SingleSelection);
    ui->table->setAlternatingRowColors(true);
    ui->table->verticalHeader()->hide();
    ui->table->horizontalHeader()->setStretchLastSection(true);
    m_actions = new QWidget;
    m_actions->setObjectName("bookActions");
    auto *actions = new QHBoxLayout(m_actions);
    actions->setContentsMargins(0, 0, 0, 0);
    actions->setSpacing(8);
    auto *newBookButton = new QPushButton(QString::fromUtf8("新增图书"));
    newBookButton->setObjectName("newBookButton");
    m_edit = new QPushButton(QString::fromUtf8("修改资料"));
    m_edit->setObjectName("editBookButton");
    m_copies = new QPushButton(QString::fromUtf8("实体册管理"));
    m_copies->setObjectName("manageCopiesButton");
    m_withdraw = new QPushButton(QString::fromUtf8("注销图书"));
    m_withdraw->setObjectName("withdrawBookButton");
    m_archived = new QCheckBox(QString::fromUtf8("显示已注销图书"));
    m_archived->setObjectName("includeWithdrawnCheck");
    actions->addWidget(newBookButton);
    actions->addWidget(m_edit);
    actions->addWidget(m_copies);
    actions->addWidget(m_withdraw);
    actions->addStretch();
    actions->addWidget(m_archived);
    ui->contentLayout->insertWidget(4, m_actions);
    connect(newBookButton, &QPushButton::clicked, this, [this]() { editBook(true); });
    connect(m_edit, &QPushButton::clicked, this, [this]() { editBook(false); });
    connect(m_copies, &QPushButton::clicked, this, &MainWindow::manageCopies);
    connect(m_withdraw, &QPushButton::clicked, this, &MainWindow::withdrawBook);
    connect(m_archived, &QCheckBox::toggled, this, [this]() { reload(); });
    connect(ui->table, &QTableWidget::itemSelectionChanged, this, &MainWindow::updateActions);
    m_readerActions = new QWidget;
    m_readerActions->setObjectName("readerActions");
    auto *readerActions = new QHBoxLayout(m_readerActions);
    readerActions->setContentsMargins(0, 0, 0, 0);
    readerActions->setSpacing(7);
    auto *newReader = new QPushButton(QString::fromUtf8("新增读者"));
    newReader->setObjectName("newReaderButton");
    m_readerEdit = new QPushButton(QString::fromUtf8("修改资料"));
    m_readerEdit->setObjectName("editReaderButton");
    m_readerPause = new QPushButton(QString::fromUtf8("暂停借阅"));
    m_readerPause->setObjectName("pauseReaderButton");
    m_readerResume = new QPushButton(QString::fromUtf8("恢复资格"));
    m_readerResume->setObjectName("resumeReaderButton");
    m_readerClose = new QPushButton(QString::fromUtf8("注销读者"));
    m_readerClose->setObjectName("closeReaderButton");
    m_closedReaders = new QCheckBox(QString::fromUtf8("显示已注销读者"));
    m_closedReaders->setObjectName("includeClosedReadersCheck");
    readerActions->addWidget(newReader);
    readerActions->addWidget(m_readerEdit);
    readerActions->addWidget(m_readerPause);
    readerActions->addWidget(m_readerResume);
    readerActions->addWidget(m_readerClose);
    readerActions->addStretch();
    readerActions->addWidget(m_closedReaders);
    ui->contentLayout->insertWidget(5, m_readerActions);
    connect(newReader, &QPushButton::clicked, this, [this]() { editReader(true); });
    connect(m_readerEdit, &QPushButton::clicked, this, [this]() { editReader(false); });
    connect(m_readerPause, &QPushButton::clicked, this, [this]() { changeReaderState(true); });
    connect(m_readerResume, &QPushButton::clicked, this, [this]() { changeReaderState(false); });
    connect(m_readerClose, &QPushButton::clicked, this, &MainWindow::closeReader);
    connect(m_closedReaders, &QCheckBox::toggled, this, [this]() { reload(); });
    m_loanActions = new QWidget;
    m_loanActions->setObjectName("loanActions");
    auto *loanActions = new QHBoxLayout(m_loanActions);
    loanActions->setContentsMargins(0, 0, 0, 0);
    auto *borrow = new QPushButton(QString::fromUtf8("办理借书"));
    borrow->setObjectName("borrowBookButton");
    m_return = new QPushButton(QString::fromUtf8("归还选中图书"));
    m_return->setObjectName("returnBookButton");
    loanActions->addWidget(borrow);
    loanActions->addWidget(m_return);
    loanActions->addStretch();
    ui->contentLayout->insertWidget(6, m_loanActions);
    connect(borrow, &QPushButton::clicked, this, &MainWindow::borrowBook);
    connect(m_return, &QPushButton::clicked, this, &MainWindow::returnBook);
    m_reserveActions = new QWidget;
    auto *reserveLayout = new QHBoxLayout(m_reserveActions);
    reserveLayout->setContentsMargins(0, 0, 0, 0);
    m_reserve = new QPushButton(QString::fromUtf8("预约选中图书"));
    m_reserve->setObjectName("reserveBookButton");
    reserveLayout->addWidget(m_reserve);
    reserveLayout->addStretch();
    ui->contentLayout->insertWidget(7, m_reserveActions);
    m_renewActions = new QWidget;
    auto *renewLayout = new QHBoxLayout(m_renewActions);
    renewLayout->setContentsMargins(0, 0, 0, 0);
    m_renew = new QPushButton(QString::fromUtf8("续借选中图书"));
    m_renew->setObjectName("renewBookButton");
    renewLayout->addWidget(m_renew);
    renewLayout->addStretch();
    ui->contentLayout->insertWidget(8, m_renewActions);
    m_reservationActions = new QWidget;
    auto *reservationLayout = new QHBoxLayout(m_reservationActions);
    reservationLayout->setContentsMargins(0, 0, 0, 0);
    m_cancelReservation = new QPushButton(QString::fromUtf8("取消选中预约"));
    m_cancelReservation->setObjectName("cancelReservationButton");
    m_pickup = new QPushButton(QString::fromUtf8("预约取书"));
    m_pickup->setObjectName("pickupReservationButton");
    reservationLayout->addWidget(m_cancelReservation);
    reservationLayout->addWidget(m_pickup);
    reservationLayout->addStretch();
    ui->contentLayout->insertWidget(9, m_reservationActions);
    connect(m_reserve, &QPushButton::clicked, this, &MainWindow::reserveBook);
    connect(m_renew, &QPushButton::clicked, this, &MainWindow::renewBook);
    connect(m_cancelReservation, &QPushButton::clicked, this, &MainWindow::cancelReservation);
    connect(m_pickup, &QPushButton::clicked, this, &MainWindow::pickupReservation);

    m_reportPanel = new QWidget;
    m_reportPanel->setObjectName("reportFilters");
    auto *reportLayout = new QGridLayout(m_reportPanel);
    reportLayout->setContentsMargins(0, 0, 0, 0);
    reportLayout->setSpacing(8);
    m_reportReaderLabel = new QLabel(QString::fromUtf8("读者"));
    m_reportReader = new QLineEdit;
    m_reportReader->setObjectName("reportReaderEdit");
    m_reportReader->setPlaceholderText(QString::fromUtf8("读者编号、姓名或登录账号"));
    m_reportReader->setMaxLength(150);
    m_reportBookLabel = new QLabel(QString::fromUtf8("图书"));
    m_reportBook = new QLineEdit;
    m_reportBook->setObjectName("reportBookEdit");
    m_reportBook->setPlaceholderText(QString::fromUtf8("图书编号、书名、作者或册条码"));
    m_reportBook->setMaxLength(255);
    reportLayout->addWidget(m_reportReaderLabel, 0, 0);
    reportLayout->addWidget(m_reportReader, 0, 1, 1, 2);
    reportLayout->addWidget(m_reportBookLabel, 0, 3);
    reportLayout->addWidget(m_reportBook, 0, 4, 1, 2);
    m_reportDates = new QCheckBox(QString::fromUtf8("限定日期"));
    m_reportDates->setObjectName("reportDateCheck");
    m_reportFrom = new QDateEdit;
    m_reportFrom->setObjectName("reportFromDate");
    m_reportTo = new QDateEdit;
    m_reportTo->setObjectName("reportToDate");
    for (auto *date : {m_reportFrom, m_reportTo}) {
        date->setCalendarPopup(true);
        date->setDisplayFormat("yyyy-MM-dd");
        date->setDateRange(QDate(1900, 1, 1), QDate(9998, 12, 31));
    }
    m_reportFrom->setToolTip(QString::fromUtf8("开始日期，包含当天"));
    m_reportTo->setToolTip(QString::fromUtf8("结束日期，包含当天"));
    m_reportStatusLabel = new QLabel(QString::fromUtf8("状态"));
    m_reportStatus = new QComboBox;
    m_reportStatus->setObjectName("reportStatusCombo");
    reportLayout->addWidget(m_reportDates, 1, 0);
    reportLayout->addWidget(m_reportFrom, 1, 1);
    reportLayout->addWidget(new QLabel(QString::fromUtf8("至")), 1, 2);
    reportLayout->addWidget(m_reportTo, 1, 3);
    reportLayout->addWidget(m_reportStatusLabel, 1, 4);
    reportLayout->addWidget(m_reportStatus, 1, 5);
    m_statisticsLabel = new QLabel(QString::fromUtf8("统计内容"));
    m_statisticsKind = new QComboBox;
    m_statisticsKind->setObjectName("statisticsKindCombo");
    m_statisticsKind->addItem(QString::fromUtf8("馆藏与业务总览"), "stats_overview");
    m_statisticsKind->addItem(QString::fromUtf8("热门图书 TOP 10"), "stats_popular");
    m_statisticsKind->addItem(QString::fromUtf8("月度借还统计"), "stats_monthly");
    m_statisticsKind->addItem(QString::fromUtf8("分类馆藏统计"), "stats_category");
    auto *apply = new QPushButton(QString::fromUtf8("查询"));
    apply->setObjectName("applyReportButton");
    auto *reset = new QPushButton(QString::fromUtf8("重置"));
    reset->setObjectName("resetReportButton");
    reportLayout->addWidget(m_statisticsLabel, 2, 0);
    reportLayout->addWidget(m_statisticsKind, 2, 1, 1, 3);
    reportLayout->addWidget(apply, 2, 4);
    reportLayout->addWidget(reset, 2, 5);
    ui->contentLayout->insertWidget(10, m_reportPanel);
    connect(apply, &QPushButton::clicked, this, &MainWindow::reload);
    connect(reset, &QPushButton::clicked, this, [this]() {
        configureReports();
        reload();
    });
    connect(m_reportReader, &QLineEdit::returnPressed, this, &MainWindow::reload);
    connect(m_reportBook, &QLineEdit::returnPressed, this, &MainWindow::reload);
    connect(m_reportDates, &QCheckBox::toggled, this, [this]() { updateReportDates(); });
    connect(m_statisticsKind, &QComboBox::currentIndexChanged, this, [this]() {
        updateReportDates();
        reload();
    });
    m_categoryActions = new QWidget;
    m_categoryActions->setObjectName("categoryActions");
    auto *categoryLayout = new QHBoxLayout(m_categoryActions);
    categoryLayout->setContentsMargins(0, 0, 0, 0);
    auto *createCategory = new QPushButton(QString::fromUtf8("新增分类"));
    createCategory->setObjectName("newCategoryButton");
    m_categoryEdit = new QPushButton(QString::fromUtf8("修改分类"));
    m_categoryEdit->setObjectName("editCategoryButton");
    m_categoryDelete = new QPushButton(QString::fromUtf8("删除未使用分类"));
    m_categoryDelete->setObjectName("deleteCategoryButton");
    categoryLayout->addWidget(createCategory);
    categoryLayout->addWidget(m_categoryEdit);
    categoryLayout->addWidget(m_categoryDelete);
    categoryLayout->addStretch();
    ui->contentLayout->insertWidget(11, m_categoryActions);
    connect(createCategory, &QPushButton::clicked, this, [this]() { editCategory(true); });
    connect(m_categoryEdit, &QPushButton::clicked, this, [this]() { editCategory(false); });
    connect(m_categoryDelete, &QPushButton::clicked, this, &MainWindow::deleteCategory);
    auto add = [&](const QString &title, const QString &key) {
        auto *item = new QListWidgetItem(title, ui->navigation);
        item->setData(Qt::UserRole, key);
    };
    add(QString::fromUtf8("图书目录"), "catalog");
    if (session.isAdmin()) {
        add(QString::fromUtf8("读者信息"), "readers");
        add(QString::fromUtf8("当前借阅"), "loans");
        add(QString::fromUtf8("预约队列"), "reservations");
        add(QString::fromUtf8("应用账号"), "accounts");
    } else if (!session.isGuest()) {
        add(QString::fromUtf8("我的借阅"), "myloans");
        add(QString::fromUtf8("我的预约"), "myreservations");
        add(QString::fromUtf8("我的资料"), "profile");
    }
    add(QString::fromUtf8("借阅规则"), "rules");
    if (session.isAdmin()) {
        add(QString::fromUtf8("借阅历史"), "loanhistory");
        add(QString::fromUtf8("超期未还"), "overdue");
        add(QString::fromUtf8("预约历史"), "reservationhistory");
        add(QString::fromUtf8("数据统计"), "statistics");
        add(QString::fromUtf8("图书分类"), "categories");
    }
    m_revision = new RevisionUi(this, session, ui->navigation, ui->table, ui->contentLayout,
                                ui->headerLayout, [this]() { reload(); });
    connect(ui->navigation, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0)
            return;
        m_isHome = false;
        ui->searchEdit->clear();
        configureReports();
        reload();
    });
    connect(ui->refreshButton, &QPushButton::clicked, this, &MainWindow::reload);
    connect(ui->searchButton, &QPushButton::clicked, this, &MainWindow::reload);
    connect(ui->searchEdit, &QLineEdit::returnPressed, this, &MainWindow::reload);
    connect(ui->logoutButton, &QPushButton::clicked, this, &MainWindow::logoutRequested);
    m_pager = new QWidget(this);
    m_pager->setObjectName("paginationBar");
    auto *pagination = new QHBoxLayout(m_pager);
    pagination->setContentsMargins(0, 0, 0, 0);
    m_previous = new QPushButton("上一页");
    m_previous->setObjectName("previousPageButton");
    m_next = new QPushButton("下一页");
    m_next->setObjectName("nextPageButton");
    m_pageLabel = new QLabel;
    m_pageLabel->setObjectName("pageNumberLabel");
    m_pageSize = new QComboBox;
    m_pageSize->setObjectName("pageSizeCombo");
    for (int size : {20, 50, 100})
        m_pageSize->addItem(QString("每页%1条").arg(size), size);
    pagination->addWidget(m_previous);
    pagination->addWidget(m_pageLabel);
    pagination->addWidget(m_next);
    pagination->addStretch();
    pagination->addWidget(m_pageSize);
    ui->contentLayout->addWidget(m_pager);
    m_pager->hide();
    connect(m_previous, &QPushButton::clicked, this, [this]() {
        if (m_pageIndex > 0) {
            --m_pageIndex;
            reload();
        }
    });
    connect(m_next, &QPushButton::clicked, this, [this]() {
        ++m_pageIndex;
        reload();
    });
    connect(m_pageSize, &QComboBox::currentIndexChanged, this, [this]() {
        m_pageIndex = 0;
        reload();
    });
    connect(ui->table, &QTableWidget::cellDoubleClicked, this, [this](int, int) { showDetails(); });
    ui->table->setToolTip("双击一行查看只读详情；使用操作按钮修改资料。");
    for (auto *date : {m_reportFrom, m_reportTo})
        connect(date, &QDateEdit::dateChanged, this, [this]() {
            if (m_reportDates->isChecked() && m_reportFrom->date() > m_reportTo->date())
                ui->statusLabel->setText("日期范围无效：开始日期不能晚于结束日期。");
        });
    setupDashboard();
    showHome();
    auto *timer = new QTimer(this);
    timer->setInterval(60000);
    connect(timer, &QTimer::timeout, this, [this]() {
        if (!QApplication::activeModalWidget())
            reload();
    });
    timer->start();
}

MainWindow::~MainWindow() {
    delete ui;
}

void MainWindow::reload() {
    if (m_isHome && m_dashboard) {
        showHome();
        return;
    }
    const auto *item = ui->navigation->currentItem();
    if (!item)
        return;
    const QString resource = item->data(Qt::UserRole).toString();
    m_queries->invalidate();
    ui->table->setEnabled(false);
    m_export->setEnabled(QStringList{"catalog", "readers", "loans", "myloans", "loanhistory",
                                     "overdue", "reservationhistory", "statistics"}
                             .contains(resource) &&
                         !(resource == "catalog" && m_revision->advancedActive()));
    const int previousRow = ui->table->currentRow();
    QString selected = m_focusKey;
    if (selected.isEmpty() && m_tableResource == resource && previousRow >= 0 &&
        ui->table->item(previousRow, 0))
        selected = ui->table->item(previousRow, 0)->text();
    m_focusKey.clear();
    ui->table->clearSelection();
    updateActions();
    m_tableResource = resource;
    m_pager->hide();
    m_previous->setEnabled(false);
    m_next->setEnabled(false);
    ui->statusLabel->setText("正在加载，请稍候…");
    ui->statusLabel->repaint();
    m_revision->context(resource);
    if (m_revision->isPage(resource)) {
        for (auto *bar : {m_actions, m_readerActions, m_loanActions, m_renewActions,
                          m_reservationActions, m_reserveActions, m_reportPanel, m_categoryActions})
            bar->hide();
        ui->searchBar->hide();
        m_revision->loadPage(resource);
        return;
    }

    ui->pageTitle->setText(item->text());
    const bool catalog = resource == "catalog";
    const bool readers = resource == "readers" && m_session.isAdmin();
    const bool report =
        m_session.isAdmin() && (resource == "loanhistory" || resource == "overdue" ||
                                resource == "reservationhistory" || resource == "statistics");
    m_reportPanel->setVisible(report);
    m_categoryActions->setVisible(resource == "categories" && m_session.isAdmin());
    ui->searchBar->setVisible(catalog || readers);
    ui->searchEdit->setPlaceholderText(
        readers ? QString::fromUtf8("搜索读者编号、姓名、账号、学院或类别")
                : QString::fromUtf8("搜索书名、作者、分类或图书编号"));
    m_actions->setVisible(catalog && m_session.isAdmin());
    m_readerActions->setVisible(readers);
    m_loanActions->setVisible(resource == "loans" && m_session.isAdmin());
    m_reserveActions->setVisible(catalog && !m_session.isAdmin() && !m_session.isGuest());
    m_renewActions->setVisible(resource == "myloans" ||
                               (resource == "loans" && m_session.isAdmin()));
    m_reservationActions->setVisible(resource == "myreservations" ||
                                     (resource == "reservations" && m_session.isAdmin()));
    m_pickup->setVisible(m_session.isAdmin());
    ui->pageDescription->setText(
        catalog
            ? (m_session.isAdmin()
                   ? QString::fromUtf8(
                         "新增图书后登记实体册；选中一行可修改资料、管理实体册或注销。登记册数包含历史注销册。")
                   : QString::fromUtf8(
                         "选中全部借出的图书可提交预约；有可借实体册时请联系管理员直接借书。"))
            : (m_session.isAdmin()
                   ? QString::fromUtf8("全馆信息查询。办理借还请进入「当前借阅」。")
                   : QString::fromUtf8(
                         "仅显示当前登录读者的相关信息；借还请由管理员办理；可在我的借阅中续借，在我的预约中查看或取消预约。")));
    if (catalog && m_session.isGuest())
        ui->pageDescription->setText(
            QString::fromUtf8("游客可查询公开馆藏；借还、续借和预约需登录有效读者账号。"));
    if (resource == "loans")
        ui->pageDescription->setText(QString::fromUtf8(
            "点击办理借书，填写读者编号和实体册条码；选中借阅记录后办理归还。归还后记录保留在读者的我的借阅中。"));
    if (resource == "reservations" || resource == "myreservations")
        ui->pageDescription->setText(QString::fromUtf8(
            "按预约先后排队；队首待取书时保留 3 天。刷新时处理过期与顺延；通知在本系统内查看，取书请联系管理员。"));
    if (resource == "loanhistory")
        ui->pageDescription->setText(QString::fromUtf8(
            "全馆完整借还历史；日期按借出时间筛选，包含开始日和结束日。超期天数按实际超期时长向上取整，已归还记录按归还时间结算。"));
    if (resource == "overdue")
        ui->pageDescription->setText(QString::fromUtf8(
            "只显示超期且尚未归还的图书；日期按借出时间筛选。超期不足一天计 1 天；办理归还请到当前借阅。"));
    if (resource == "reservationhistory")
        ui->pageDescription->setText(QString::fromUtf8(
            "包含排队、待取、已完成、取消与过期记录；日期按预约提交时间筛选，包含首尾两天。历史结束记录不再显示排队位置。"));
    if (resource == "statistics") {
        const auto kind = m_statisticsKind->currentData().toString();
        ui->pageDescription->setText(
            kind == "stats_popular"
                ? QString::fromUtf8(
                      "按借出次数排名，最多显示 10 种；日期筛选借出时间。续借不重复计次，包含历史已注销图书。归还状态截至当前。")
            : kind == "stats_monthly"
                ? QString::fromUtf8(
                      "按实际发生月份分别统计借出与归还事件；日期范围限制事件发生时间。同一借阅可在不同月份各计一次。")
            : kind == "stats_category"
                ? QString::fromUtf8(
                      "当前在馆图书按分类汇总；登记册数包含这些图书历史注销的实体册，可借与借出数量实时计算。此表不按历史日期筛选。")
                : QString::fromUtf8(
                      "当前全馆库存与累计业务数量，各指标口径见表格。此表不按历史日期筛选；可借库存仍需遵守预约优先规则。"));
    }
    if (resource == "categories")
        ui->pageDescription->setText(QString::fromUtf8(
            "新增、改名或删除未使用分类；关联图书数包含已注销图书，仍有关联时不能删除。"));
    if (readers)
        ui->pageDescription->setText(QString::fromUtf8(
            "新增时一起创建账号和资料。暂停后仍可登录查看；注销会停用账号，保留历史记录。"));
    ui->table->clear();
    ui->table->setRowCount(0);
    ui->table->setColumnCount(0);
    for (int i = 0; i < 4; ++i) {
        findChild<QLabel *>(QString("metricValue%1").arg(i))->setText("—");
        findChild<QLabel *>(QString("metricLabel%1").arg(i))->clear();
    }
    const bool paged = (catalog && !m_revision->advancedActive()) || readers ||
                       resource == "loanhistory" || resource == "overdue" ||
                       resource == "reservationhistory" || resource == "myloans";
    const auto filter = reportFilter();
    const QString signature =
        resource + "|" + ui->searchEdit->text() + "|" + filter.readerKeyword + "|" +
        filter.bookKeyword + "|" + filter.status + "|" + filter.from.toString(Qt::ISODate) + "|" +
        filter.to.toString(Qt::ISODate) + "|" + QString::number(m_archived->isChecked()) +
        QString::number(m_closedReaders->isChecked());
    if (signature != m_querySignature) {
        m_querySignature = signature;
        m_pageIndex = 0;
    }
    const PageRequest page =
        paged ? PageRequest{m_pageIndex, m_pageSize->currentData().toInt()} : PageRequest{};
    const auto session = m_session;
    const auto keyword = ui->searchEdit->text();
    const bool withdrawn = catalog && m_session.isAdmin() && m_archived->isChecked(),
               closed = readers && m_closedReaders->isChecked();
    const auto queryResource =
        resource == "statistics" ? m_statisticsKind->currentData().toString() : resource;
    m_export->setEnabled(false);
    m_queries->submit(
        [session, keyword, withdrawn, closed, queryResource, resource, report, filter, page]() {
            DataService service(session);
            auto summary = service.overview();
            if (!summary.success)
                return summary;
            CirculationService circulation(session);
            auto queueUpdate =
                session.isGuest() ? CirculationResult{true, {}, 0} : circulation.refresh();
            auto data = report ? service.report(queryResource, filter, page)
                               : service.load(resource, keyword, withdrawn, closed, page);
            data.metricHeaders = summary.headers;
            if (!summary.rows.isEmpty())
                data.metricValues = summary.rows[0];
            if (!queueUpdate.success)
                data.queueWarning = queueUpdate.message;
            return data;
        },
        [this, selected, paged, page, resource](const TableData &data) {
            ui->table->setEnabled(true);
            m_export->setEnabled(QStringList{"catalog", "readers", "loans", "myloans",
                                             "loanhistory", "overdue", "reservationhistory",
                                             "statistics"}
                                     .contains(resource) &&
                                 !(resource == "catalog" && m_revision->advancedActive()));
            for (int i = 0; i < qMin(4, int(data.metricValues.size())); ++i) {
                findChild<QLabel *>(QString("metricValue%1").arg(i))
                    ->setText(data.metricValues[i].toString());
                findChild<QLabel *>(QString("metricLabel%1").arg(i))
                    ->setText(data.metricHeaders.value(i));
            }
            if (data.success && paged && m_pageIndex > 0 &&
                qint64(m_pageIndex) * page.size >= data.totalRows) {
                m_pageIndex = qMax(0, (data.totalRows - 1) / page.size);
                reload();
                return;
            }
            if (!data.success) {
                updateActions();
                ui->statusLabel->setText("加载失败：" + data.error);
                return;
            }
            ui->table->setColumnCount(data.headers.size());
            ui->table->setHorizontalHeaderLabels(data.headers);
            ui->table->setRowCount(data.rows.size());
            for (int r = 0; r < data.rows.size(); ++r)
                for (int c = 0; c < data.headers.size(); ++c) {
                    const auto value = data.rows[r][c];
                    QString text;
                    if (value.isNull())
                        text = "—";
                    else if (value.metaType().id() == QMetaType::QDateTime)
                        text = value.toDateTime().toString("yyyy-MM-dd HH:mm");
                    else if (value.metaType().id() == QMetaType::QDate)
                        text = value.toDate().toString("yyyy-MM-dd");
                    else
                        text = value.toString();
                    ui->table->setItem(r, c, new QTableWidgetItem(text));
                }
            ui->table->resizeColumnsToContents();
            if (!selected.isEmpty())
                for (int r = 0; r < ui->table->rowCount(); ++r)
                    if (ui->table->item(r, 0)->text() == selected) {
                        ui->table->selectRow(r);
                        ui->table->scrollToItem(ui->table->item(r, 0));
                        break;
                    }
            m_pager->setVisible(paged);
            if (paged) {
                const int pages = qMax(1, (data.totalRows + page.size - 1) / page.size);
                m_pageLabel->setText(QString("第%1/%2页 · 共%3条")
                                         .arg(m_pageIndex + 1)
                                         .arg(pages)
                                         .arg(data.totalRows));
                m_previous->setEnabled(m_pageIndex > 0);
                m_next->setEnabled(m_pageIndex + 1 < pages);
            }

            updateActions();
            if (!data.queueWarning.isEmpty()) {
                ui->statusLabel->setText(data.queueWarning);
                return;
            }
            ui->statusLabel->setText(
                data.rows.isEmpty() ? QString::fromUtf8("暂无符合条件的记录。")
                                    : QString::fromUtf8("共 %1 条记录  ·  更新于 %2")
                                          .arg(data.totalRows)
                                          .arg(QDateTime::currentDateTime().toString("HH:mm:ss")));
            m_revision->afterLoad(resource);
        });
}

void MainWindow::updateActions() {
    const int row = ui->table->currentRow();
    const auto *current = ui->navigation->currentItem();
    const QString resource = current ? current->data(Qt::UserRole).toString() : QString();
    const bool categorySelected =
        m_session.isAdmin() && resource == "categories" && row >= 0 && ui->table->item(row, 0);
    m_categoryEdit->setEnabled(categorySelected);
    m_categoryDelete->setEnabled(categorySelected);
    m_reserve->setEnabled(!m_session.isAdmin() && !m_session.isGuest() && resource == "catalog" &&
                          row >= 0 && ui->table->item(row, 6) &&
                          ui->table->item(row, 6)->text().toInt() == 0);
    m_renew->setEnabled(
        row >= 0 &&
        (resource == "loans" || (resource == "myloans" && ui->table->item(row, 6) &&
                                 ui->table->item(row, 6)->text() != QString::fromUtf8("已归还"))));
    const int stateColumn = resource == "reservations" ? 3 : 2;
    const QString reservationState = row >= 0 && ui->table->item(row, stateColumn)
                                         ? ui->table->item(row, stateColumn)->text()
                                         : QString();
    m_cancelReservation->setEnabled((resource == "reservations" || resource == "myreservations") &&
                                    (reservationState == QString::fromUtf8("排队中") ||
                                     reservationState == QString::fromUtf8("待取书")));
    m_pickup->setEnabled(m_session.isAdmin() && resource == "reservations" &&
                         reservationState == QString::fromUtf8("待取书"));
    m_return->setEnabled(m_session.isAdmin() && ui->navigation->currentItem() &&
                         ui->navigation->currentItem()->data(Qt::UserRole).toString() == "loans" &&
                         row >= 0 && ui->table->item(row, 0));
    const bool selected =
        m_session.isAdmin() && ui->navigation->currentItem() &&
        ui->navigation->currentItem()->data(Qt::UserRole).toString() == "catalog" && row >= 0 &&
        ui->table->item(row, 8);
    const bool active = selected && ui->table->item(row, 8)->text() == QString::fromUtf8("在馆");
    m_edit->setEnabled(active);
    m_copies->setEnabled(selected);
    m_withdraw->setEnabled(active);
    const bool readerSelected =
        m_session.isAdmin() && ui->navigation->currentItem() &&
        ui->navigation->currentItem()->data(Qt::UserRole).toString() == "readers" && row >= 0 &&
        ui->table->item(row, 9);
    const QString status = readerSelected ? ui->table->item(row, 8)->text() : QString();
    const bool enabled =
        readerSelected && ui->table->item(row, 9)->text() == QString::fromUtf8("启用");
    m_readerEdit->setEnabled(readerSelected && status != QString::fromUtf8("已注销"));
    m_readerClose->setEnabled(readerSelected && status != QString::fromUtf8("已注销"));
    m_readerPause->setEnabled(readerSelected && status == QString::fromUtf8("正常"));
    m_readerResume->setEnabled(readerSelected && status == QString::fromUtf8("暂停借阅") &&
                               enabled);
}
