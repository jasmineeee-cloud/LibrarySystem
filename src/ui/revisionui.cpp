#include "revisionui.h"
#include "../core/asyncquery.h"
#include "auditui.h"
#include "../services/bookservice.h"
#include "../services/readerservice.h"
#include "../services/loanservice.h"
#include <QMainWindow>
#include <QListWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QMessageBox>
#include <QDateTime>
#include <QHeaderView>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QCloseEvent>
#include <QApplication>
#include <QKeyEvent>
#include <QTextBrowser>
#include <QSqlQuery>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QNetworkInterface>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QInputDialog>
#include <QHostAddress>
#include <QRegularExpression>

namespace {
QList<QPair<QString, QString>> specs(const QString &kind) {
    if (kind == "book_extra")
        return {{"price", "价格（元，未知留空）"},
                {"page_count", "页数（未知留空）"},
                {"remarks", "图书备注"}};
    if (kind == "reader_extra")
        return {{"gender", "性别"},
                {"phone", "联系电话"},
                {"address", "家庭住址"},
                {"card_date", "办证日期 yyyy-MM-dd（可空）"},
                {"remarks", "备注"}};
    if (kind == "contact")
        return {{"gender", "性别"},
                {"phone", "联系电话"},
                {"address", "家庭住址"},
                {"email", "邮箱"},
                {"remarks", "备注"}};
    if (kind == "loan_extra")
        return {{"remarks", "借还登记备注"}};
    if (kind == "category_extra")
        return {{"keywords", "分类关键字"}, {"remarks", "分类备注"}};
    if (kind == "reader_type")
        return {{"name", "类别名称"},
                {"max_loans", "借阅上限（册）"},
                {"loan_days", "借期（天）"},
                {"max_renewals", "续借上限（次）"},
                {"renewal_days", "每次续借延长（天）"},
                {"max_reservations", "有效预约上限"},
                {"valid_years", "新证默认有效期（年）"},
                {"fine_rate", "每日演示罚金（元）"},
                {"remarks", "备注"}};
    if (kind == "account")
        return {{"username", "用户名"},
                {"password", "新密码（修改时留空不重置）"},
                {"confirmation", "再次确认新密码"},
                {"status", "账号状态"}};
    if (kind == "announcement")
        return {{"title", "公告标题"},
                {"department", "学院范围（留空为全馆公开）"},
                {"body", "公告内容"}};
    if (kind == "source")
        return {{"name", "外馆名称"},
                {"url", "HTTP/HTTPS JSON接口"},
                {"allowed_users", "允许用户名（逗号分隔，*全部）"},
                {"allowed_ips", "本机允许IP（逗号分隔，*全部）"},
                {"enabled", "是否启用"}};
    return {{"keyword", "书名／编号／作者／关键词"},
            {"publisher", "出版社"},
            {"category", "分类名称"},
            {"min_price", "最低价格（可空）"},
            {"max_price", "最高价格（可空）"},
            {"published_from", "出版起始日期 yyyy-MM-dd"},
            {"published_to", "出版结束日期 yyyy-MM-dd"}};
}
QString inputError(const QVariantMap &v) {
    for (const auto &key : QStringList{"price", "fine_rate", "min_price", "max_price"}) {
        auto s = v.value(key).toString().trimmed();
        if (!s.isEmpty() && !QRegularExpression("^[0-9]{1,8}(\\.[0-9]{1,2})?$").match(s).hasMatch())
            return "金额必须非负，最多两位小数、八位整数。";
    }
    for (const auto &key : QStringList{"page_count", "max_loans", "loan_days", "max_renewals",
                                       "renewal_days", "max_reservations", "valid_years"}) {
        auto s = v.value(key).toString().trimmed();
        bool ok = false;
        auto number = s.toLongLong(&ok);
        if (!s.isEmpty() && (!ok || number < 0 || number > 2147483647LL))
            return "数量与天数必须是范围内的非负整数。";
        if (key == "page_count" && !s.isEmpty() && number == 0)
            return "页数必须大于0，未知请留空。";
    }
    for (const auto &key : QStringList{"card_date", "published_from", "published_to"}) {
        auto s = v.value(key).toString().trimmed();
        if (!s.isEmpty() && (!QDate::fromString(s, Qt::ISODate).isValid() ||
                             QDate::fromString(s, Qt::ISODate).toString(Qt::ISODate) != s))
            return "日期请填写有效的yyyy-MM-dd格式。";
    }
    auto from = v.value("published_from").toString(), to = v.value("published_to").toString();
    if (!from.isEmpty() && !to.isEmpty() && from > to)
        return "出版开始日期不能晚于结束日期。";
    if (!v.value("min_price").toString().trimmed().isEmpty() &&
        !v.value("max_price").toString().trimmed().isEmpty() &&
        v.value("min_price").toDouble() > v.value("max_price").toDouble())
        return "最低价格不能大于最高价格。";
    return {};
}
class FormDialog : public QDialog {
  public:
    bool busy = false;
    RevisionResult result;
    QVariantMap values;
    FormDialog(const QString &kind, const QVariantMap &initial, const Session &session, qint64 id,
               QWidget *parent)
        : QDialog(parent) {
        setObjectName("RevisionFormDialog");
        setWindowTitle(kind == "advanced"      ? "馆藏高级查询"
                       : kind == "account"     ? (id ? "维护账号" : "新增管理员账号")
                       : kind == "reader_type" ? "读者类别规则"
                       : kind == "contact"     ? "修改我的联系资料"
                                               : "资料维护");
        resize(650, 620);
        auto *layout = new QVBoxLayout(this);
        auto *note = new QLabel(
            kind == "contact" ? "可修改个人联系方式；学院、身份类别、有效期等由管理员维护。"
            : kind == "account"
                ? "新增时创建管理员；读者账号请通过新增读者登记。修改已有账号时密码留空则保留。"
                : "金额、日期和数量会在保存时校验。空的价格表示未知，不会自动当成0元。");
        note->setWordWrap(true);
        layout->addWidget(note);
        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        auto *panel = new QWidget;
        panel->setObjectName("readerFields");
        scroll->setWidget(panel);
        auto *form = new QFormLayout(panel);
        QMap<QString, QWidget *> widgets;
        for (const auto &field : specs(kind)) {
            QWidget *widget = nullptr;
            if (field.first == "gender" || field.first == "status" || field.first == "enabled") {
                auto *combo = new QComboBox;
                QStringList labels = field.first == "gender"
                                         ? QStringList{"未填写", "男", "女", "其他"}
                                     : field.first == "status" ? QStringList{"active", "disabled"}
                                                               : QStringList{"1", "0"};
                for (const auto &value : labels)
                    combo->addItem(value == "active"     ? "启用"
                                   : value == "disabled" ? "锁定"
                                                         : value,
                                   value);
                combo->setCurrentIndex(
                    qMax(0, combo->findData(initial.value(field.first).toString())));
                widget = combo;
            } else if (field.first == "body" || field.first == "remarks") {
                auto *edit = new QPlainTextEdit(initial.value(field.first).toString());
                edit->setMinimumHeight(85);
                widget = edit;
            } else {
                auto *edit = new QLineEdit(initial.value(field.first).toString());
                edit->setMaxLength(1000);
                if (field.first == "password" || field.first == "confirmation")
                    edit->setEchoMode(QLineEdit::Password);
                widget = edit;
            }
            widget->setObjectName("revision_" + field.first);
            widgets[field.first] = widget;
            form->addRow(field.second, widget);
        }
        layout->addWidget(scroll, 1);
        auto *message = new QLabel;
        message->setObjectName("revisionMessage");
        message->setWordWrap(true);
        layout->addWidget(message);
        auto *buttons = new QHBoxLayout;
        buttons->addStretch();
        auto *cancel = new QPushButton("取消"),
             *save = new QPushButton(kind == "advanced" ? "查询" : "保存");
        save->setObjectName("revisionSave");
        buttons->addWidget(cancel);
        buttons->addWidget(save);
        layout->addLayout(buttons);
        connect(cancel, &QPushButton::clicked, this, &FormDialog::reject);
        auto *watcher = new QFutureWatcher<RevisionResult>(this);
        auto preview = [=]() {
            if (busy)
                return;
            QVariantMap snapshot;
            for (auto it = widgets.cbegin(); it != widgets.cend(); ++it)
                if (auto *edit = qobject_cast<QLineEdit *>(it.value()))
                    snapshot[it.key()] = edit->text();
            message->setText(inputError(snapshot));
        };
        for (auto *widget : widgets)
            if (auto *edit = qobject_cast<QLineEdit *>(widget))
                connect(edit, &QLineEdit::textChanged, this, preview);
        connect(save, &QPushButton::clicked, this, [=]() {
            if (busy)
                return;
            values.clear();
            for (auto it = widgets.cbegin(); it != widgets.cend(); ++it) {
                if (auto *edit = qobject_cast<QLineEdit *>(it.value()))
                    values[it.key()] = edit->text();
                else if (auto *combo = qobject_cast<QComboBox *>(it.value()))
                    values[it.key()] = combo->currentData();
                else
                    values[it.key()] = qobject_cast<QPlainTextEdit *>(it.value())->toPlainText();
            }
            const auto validation = inputError(values);
            if (!validation.isEmpty()) {
                message->setText(validation);
                return;
            }
            if (kind == "advanced") {
                accept();
                return;
            }
            Session operationSession = session;
            if (kind == "account" && id > 0 &&
                (!values.value("password").toString().isEmpty() ||
                 values.value("status").toString() == "disabled") &&
                !AuditUi::confirm(operationSession, "account.protect", QString::number(id), this))
                return;
            busy = true;
            panel->setEnabled(false);
            save->setEnabled(false);
            cancel->setEnabled(false);
            message->setText("正在验证和保存…");
            const auto snapshot = values;
            watcher->setFuture(QtConcurrent::run([=]() {
                RevisionService service(operationSession);
                return service.save(kind, id, snapshot);
            }));
        });
        connect(watcher, &QFutureWatcher<RevisionResult>::finished, this, [=]() {
            result = watcher->result();
            busy = false;
            if (result.success)
                accept();
            else {
                message->setText(result.message);
                panel->setEnabled(true);
                save->setEnabled(true);
                cancel->setEnabled(true);
            }
        });
    }
    void reject() override {
        if (!busy)
            QDialog::reject();
    }
    void closeEvent(QCloseEvent *event) override {
        if (busy)
            event->ignore();
        else
            QDialog::closeEvent(event);
    }
};
class HelpFilter : public QObject {
  public:
    using QObject::QObject;
    bool eventFilter(QObject *, QEvent *event) override {
        if (event->type() == QEvent::KeyPress &&
            static_cast<QKeyEvent *>(event)->key() == Qt::Key_F1) {
            RevisionUi::help(QApplication::activeModalWidget() ? QApplication::activeModalWidget()
                                                               : QApplication::activeWindow());
            return true;
        }
        return false;
    }
};
void startDemo() {
    static QTcpServer *server = nullptr;
    if (server)
        return;
    server = new QTcpServer(qApp);
    if (!server->listen(QHostAddress::LocalHost, 18765)) {
        delete server;
        server = nullptr;
        return;
    }
    QObject::connect(server, &QTcpServer::newConnection, server, [=]() {
        while (server->hasPendingConnections()) {
            auto *socket = server->nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket]() {
                const auto request = socket->readAll();
                if (!request.contains("\r\n\r\n"))
                    return;
                const auto body =
                    QJsonDocument(
                        QJsonArray{QJsonObject{
                            {"id", "DEMO-001"},
                            {"title", "跨馆检索演示图书"},
                            {"author", "演示作者"},
                            {"publisher", "演示出版社"},
                            {"available", 2},
                            {"summary",
                             "这是本地虚构数据，用于演示HTTP跨馆目录查询，不是实际外馆数据。"}}})
                        .toJson(QJsonDocument::Compact);
                socket->write(
                    "HTTP/1.1 200 OK\r\nContent-Type: application/json; charset=utf-8\r\nConnection: close\r\nContent-Length: " +
                    QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
            QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        }
    });
}
}
void installInlineHelp(QObject *app) {
    app->installEventFilter(new HelpFilter(app));
}
void RevisionUi::help(QWidget *parent) {
    QDialog dialog(parent);
    dialog.setWindowTitle("图书系统操作帮助 F1");
    dialog.resize(820, 670);
    auto *layout = new QVBoxLayout(&dialog);
    auto *browser = new QTextBrowser;
    browser->setHtml(QString::fromUtf8(
        R"(<h2>图书系统即时帮助</h2><p>任何页面或表单按 F1 可打开此帮助。所有帮助随程序离线提供。</p>
<p><a href='#login'>登录与游客</a> · <a href='#books'>图书和分类</a> · <a href='#reader'>读者与账号</a> · <a href='#loan'>借还续借预约</a> · <a href='#reports'>查询与罚金</a> · <a href='#notice'>消息公告</a> · <a href='#external'>跨馆查询</a></p>
<h3 id='login'>登录与游客</h3><p>用户名与密码都留空点击登录，进入游客只读模式。仅填写其中一个会提示补全。游客可查看公开馆藏、规则、公开公告和授权外馆；不能借还或查看个人资料。右上修改密码修改当前应用账号，成功返回登录。</p>
<h3 id='books'>图书和分类</h3><p>管理员先新增图书，再登记实体册，实体册条码唯一。选中图书点击补充资料可填写价格、页数、备注；价格未知留空。高级馆藏查询支持出版社、分类、价格范围、出版日期，日期填写 yyyy-MM-dd；清除高级条件恢复普通查询。分类可改名，仍被历史图书引用时不能删除；分类补充资料可维护关键字和备注。注销保留历史。</p>
<h3 id='reader'>读者与账号</h3><p>管理员登记读者时同时创建账号；读者资料可补充性别、电话、住址、办证日期、备注。读者在我的资料点击修改联系资料，不能自行修改学院、类别、有效期。读者类别维护可设置数量、借期、续借、预约、默认有效期、演示罚金费率。新证默认有效期由类别决定，旧证及已发生借阅不自动改期。</p><p>账号维护可新增管理员，读者账号通过新增读者创建。编辑可改用户名、重置密码、启用或锁定；注销停用账号并保留历史。不能锁定或注销当前管理员，必须保留启用管理员。密码8～128位，含英文字母数字。</p>
<h3 id='loan'>借还续借预约</h3><p>读者可在图书目录选中图书自助借阅，在我的借阅选中自己的未还记录自助归还；请按馆内要求交回实体书。管理员仍可用条码代办。超期、证件失效、暂停、达到上限不能再借。续借从原应还时间延长，有其他人预约时拒绝。全部借出时可预约；取消退出排队。归还后队首待取3天，管理员核对身份和条码办理预约取书。刷新时处理过期，未刷新也不能超时取书。</p>
<h3 id='reports'>查询统计与罚金</h3><p>管理员查询借阅历史、超期未还、预约历史；日期须勾选后生效，包含首尾全天，查询或回车应用，重置清除。表格底部可横向滚动。罚金为课程演示规则：超期不足一天按一天，各借阅按借出时费率计至归还时间；不是学校真实收费或在线支付。累计统计、热门、月度、分类可切换。</p>
<h3 id='notice'>消息与学院通报</h3><p>管理员在超期未还选中一行发送站内催还或锁定超期账号；解锁在账号维护中完成。读者在我的消息查看并标记已读，不发送邮件或短信。学院超期通报可以发布当前汇总快照；同院读者和管理员能查看，游客只看全馆公开公告。公告可新增、修改、删除，选中后查看全文。</p>
<h3 id='external'>跨馆目录</h3><p>跨馆查询先选择外馆，再输入关键词。内置演示馆提供虚构本地数据，真实外馆需要管理员配置兼容JSON接口。外馆接口配置支持允许用户名及本机IP白名单（逗号分隔，*全部），更名账号后请同步修改白名单；真实外馆还须在服务端配置访问控制。8秒超时，无服务时会提示，不声称已接入任何实际学校。接口返回JSON数组，字段 id/title/author/publisher/available/summary。</p>)"));
    layout->addWidget(browser);
    auto *close = new QPushButton("关闭帮助");
    QObject::connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    layout->addWidget(close);
    dialog.exec();
}

RevisionUi::RevisionUi(QMainWindow *window, const Session &session, QListWidget *nav,
                       QTableWidget *table, QVBoxLayout *layout, QHBoxLayout *header,
                       std::function<void()> refresh)
    : QObject(window), m_window(window), m_session(session), m_nav(nav), m_table(table),
      m_refresh(refresh), m_network(new QNetworkAccessManager(this)) {
    m_status = window->findChild<QLabel *>("statusLabel");
    auto *helpButton = new QPushButton("帮助 F1");
    helpButton->setObjectName("helpButton");
    header->addWidget(helpButton);
    connect(helpButton, &QPushButton::clicked, this, [=]() { help(window); });
    auto add = [&](const QString &name, const QString &key) {
        auto *item = new QListWidgetItem(name, nav);
        item->setData(Qt::UserRole, key);
    };
    if (session.isAdmin()) {
        add("读者类别", "reader_types");
        add("账号维护", "accounts_full");
        add("学院超期通报", "department");
        add("外馆接口配置", "sources_manage");
    }
    add("通知公告", "announcements");
    if (!session.isGuest())
        add("我的消息", "messages");
    add("跨馆查询", "sources");
    m_bar = new QWidget;
    m_bar->setObjectName("revisionActions");
    auto *bar = new QHBoxLayout(m_bar);
    bar->setContentsMargins(0, 0, 0, 0);
    bar->setSpacing(5);
    auto button = [&](const QString &label, const char *name) {
        auto *b = new QPushButton(label);
        b->setObjectName(name);
        bar->addWidget(b);
        return b;
    };
    m_new = button("新增", "revisionNew");
    m_edit = button("修改", "revisionEdit");
    m_remove = button("注销／删除", "revisionRemove");
    m_extra = button("补充资料", "extraFieldsButton");
    m_selfBorrow = button("自助借阅", "selfBorrowButton");
    m_selfReturn = button("自助归还", "selfReturnButton");
    m_contact = button("修改联系资料", "contactButton");
    m_advanced = button("馆藏高级查询", "advancedCatalogButton");
    m_clear = button("清除高级条件", "clearAdvancedButton");
    m_remind = button("站内催还", "remindButton");
    m_lock = button("锁定超期账号", "lockOverdueButton");
    m_publish = button("发布本院通报", "publishDepartmentButton");
    m_read = button("查看全文／已读", "readNoticeButton");
    m_external = button("查询外馆", "externalQueryButton");
    bar->addStretch();
    layout->insertWidget(12, m_bar);
    connect(m_new, &QPushButton::clicked, this, [this]() {
        edit(m_key == "reader_types"     ? "reader_type"
             : m_key == "accounts_full"  ? "account"
             : m_key == "sources_manage" ? "source"
                                         : "announcement",
             true);
    });
    connect(m_edit, &QPushButton::clicked, this, [this]() {
        edit(m_key == "reader_types"     ? "reader_type"
             : m_key == "accounts_full"  ? "account"
             : m_key == "sources_manage" ? "source"
                                         : "announcement");
    });
    connect(m_remove, &QPushButton::clicked, this, &RevisionUi::remove);
    connect(m_extra, &QPushButton::clicked, this, [this]() {
        edit(m_key == "catalog"      ? "book_extra"
             : m_key == "readers"    ? "reader_extra"
             : m_key == "categories" ? "category_extra"
                                     : "loan_extra");
    });
    connect(m_contact, &QPushButton::clicked, this, [this]() { edit("contact"); });
    connect(m_advanced, &QPushButton::clicked, this, [this]() {
        FormDialog dialog("advanced", m_filter, m_session, 0, m_window);
        if (dialog.exec() == QDialog::Accepted) {
            m_filter = dialog.values;
            m_refresh();
        }
    });
    connect(m_clear, &QPushButton::clicked, this, [this]() {
        m_filter.clear();
        m_refresh();
    });
    connect(m_selfBorrow, &QPushButton::clicked, this, [this]() {
        int row = m_table->currentRow();
        if (row < 0)
            return;
        if (QMessageBox::question(m_window, "确认自助借阅",
                                  QString("为当前登录读者借阅《%1》？系统自动选择可借实体册。")
                                      .arg(m_table->item(row, 1)->text())) != QMessageBox::Yes)
            return;
        LoanService loans(m_session);
        auto result = loans.selfBorrow(m_table->item(row, 0)->text());
        m_refresh();
        m_status->setText(result.message);
    });
    connect(m_selfReturn, &QPushButton::clicked, this, [this]() {
        int row = m_table->currentRow();
        if (row < 0)
            return;
        if (QMessageBox::question(m_window, "确认自助归还",
                                  QString("确认归还《%1》（条码%2）？请按馆内要求交回实体书。")
                                      .arg(m_table->item(row, 1)->text(),
                                           m_table->item(row, 2)->text())) != QMessageBox::Yes)
            return;
        LoanService loans(m_session);
        auto result = loans.returnLoan(m_table->item(row, 0)->text().toLongLong());
        m_refresh();
        m_status->setText(result.message);
    });
    connect(m_remind, &QPushButton::clicked, this, [this]() {
        int row = m_table->currentRow();
        if (row < 0)
            return;
        RevisionService service(m_session);
        auto result = service.remind(m_table->item(row, 0)->text().toLongLong());
        m_status->setText(result.message);
    });
    connect(m_lock, &QPushButton::clicked, this, [this]() {
        int row = m_table->currentRow();
        if (row < 0 || QMessageBox::question(m_window, "锁定超期账号",
                                             "锁定选中超期读者的登录账号？可由账号维护恢复。") !=
                           QMessageBox::Yes)
            return;
        const auto id = m_table->item(row, 0)->text().toLongLong();
        Session verified = m_session;
        if (!AuditUi::confirm(verified, "account.lockoverdue", QString::number(id), m_window))
            return;
        RevisionService service(verified);
        auto result = service.lockOverdue(id);
        m_status->setText(result.message);
    });
    connect(m_publish, &QPushButton::clicked, this, [this]() {
        int row = m_table->currentRow();
        if (row < 0)
            return;
        RevisionService service(m_session);
        auto result = service.publishDepartment(m_table->item(row, 0)->text());
        m_status->setText(result.message);
    });
    connect(m_read, &QPushButton::clicked, this, [this]() {
        int row = m_table->currentRow();
        if (row < 0)
            return;
        QDialog dialog(m_window);
        dialog.setWindowTitle("公告／站内消息");
        dialog.resize(700, 500);
        auto *layout = new QVBoxLayout(&dialog);
        auto *text = new QPlainTextEdit;
        text->setReadOnly(true);
        text->setPlainText(m_table->item(row, m_key == "announcements" ? 4 : 2)->text());
        layout->addWidget(text);
        auto *close = new QPushButton("关闭");
        layout->addWidget(close);
        connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
        dialog.exec();
        if (m_key == "messages") {
            RevisionService service(m_session);
            service.markRead(m_table->item(row, 0)->text().toLongLong());
            loadPage(m_key);
        }
    });
    connect(m_external, &QPushButton::clicked, this, &RevisionUi::requestExternal);
    connect(table, &QTableWidget::itemSelectionChanged, this, [this]() {
        const bool selected = m_table->currentRow() >= 0;
        for (auto *b : {m_edit, m_remove, m_extra, m_selfBorrow, m_selfReturn, m_remind, m_lock,
                        m_publish, m_read, m_external})
            b->setEnabled(selected);
        if (m_key == "sources")
            m_external->setEnabled(selected && m_table->columnCount() == 2);
        if (m_key == "myloans" && selected && m_table->item(m_table->currentRow(), 6))
            m_selfReturn->setEnabled(m_table->item(m_table->currentRow(), 6)->text() != "已归还");
    });
}
bool RevisionUi::isPage(const QString &key) const {
    return QStringList{"reader_types", "accounts_full",  "announcements", "messages",
                       "department",   "sources_manage", "sources"}
        .contains(key);
}
void RevisionUi::context(const QString &key) {
    if (!m_queries)
        m_queries = new AsyncQuery(this);
    m_queries->invalidate();
    ++m_generation;
    m_key = key;
    for (auto *b : {m_new, m_edit, m_remove, m_extra, m_selfBorrow, m_selfReturn, m_contact,
                    m_advanced, m_clear, m_remind, m_lock, m_publish, m_read, m_external})
        b->hide();
    const bool admin = m_session.isAdmin(), reader = m_session.role == "reader";
    bool manage = admin && (key == "reader_types" || key == "accounts_full" ||
                            key == "sources_manage" || key == "announcements");
    m_new->setVisible(manage);
    m_edit->setVisible(manage);
    m_remove->setVisible(manage);
    m_extra->setVisible(admin && (key == "catalog" || key == "readers" || key == "categories" ||
                                  key == "loans" || key == "loanhistory" || key == "overdue"));
    m_selfBorrow->setVisible(reader && key == "catalog");
    m_selfReturn->setVisible(reader && key == "myloans");
    m_contact->setVisible(reader && key == "profile");
    m_advanced->setVisible(key == "catalog");
    m_clear->setVisible(key == "catalog" && !m_filter.isEmpty());
    m_remind->setVisible(admin && key == "overdue");
    m_lock->setVisible(admin && key == "overdue");
    m_publish->setVisible(admin && key == "department");
    m_read->setVisible(key == "messages" || key == "announcements");
    m_external->setVisible(key == "sources");
    m_bar->show();
}
void RevisionUi::display(const TableData &data) {
    m_table->setEnabled(true);
    m_table->clear();
    m_table->setRowCount(0);
    m_table->setColumnCount(data.headers.size());
    m_table->setHorizontalHeaderLabels(data.headers);
    if (!data.success) {
        m_status->setText(data.error);
        return;
    }
    m_table->setRowCount(data.rows.size());
    for (int r = 0; r < data.rows.size(); ++r)
        for (int c = 0; c < data.headers.size(); ++c) {
            const auto value = data.rows[r][c];
            QString text = value.isNull() ? "—"
                           : value.metaType().id() == QMetaType::QDateTime
                               ? value.toDateTime().toString("yyyy-MM-dd HH:mm")
                           : value.metaType().id() == QMetaType::QDate
                               ? value.toDate().toString(Qt::ISODate)
                               : value.toString();
            m_table->setItem(r, c, new QTableWidgetItem(text));
        }
    m_table->resizeColumnsToContents();
    m_status->setText(QString("共%1条记录；按F1查看帮助。").arg(data.rows.size()));
}
void RevisionUi::loadPage(const QString &key) {
    context(key);
    m_window->findChild<QLabel *>("pageTitle")->setText(m_nav->currentItem()->text());
    m_window->findChild<QLabel *>("pageDescription")
        ->setText(
            key == "sources"
                ? "选择外馆后查询；演示馆是本地虚构数据。真实外馆须先配置兼容JSON接口与访问范围。"
            : key == "department"
                ? "按学院汇总超期情况；发布的是当前统计快照，仅同院读者及管理员可见。"
                : "选中一行后操作；补充资料、权限、锁定和历史保护说明可按F1查看。");
    const auto session = m_session;
    const int generation = m_generation;
    m_table->setEnabled(false);
    m_queries->submit(
        [session, key]() {
            RevisionService service(session);
            return service.list(key);
        },
        [this, generation](const TableData &data) {
            if (generation == m_generation)
                display(data);
        });
}
void RevisionUi::afterLoad(const QString &key) {
    context(key);
    if (key == "catalog" && !m_filter.isEmpty()) {
        const auto session = m_session;
        const auto filter = m_filter;
        const int generation = m_generation;
        m_table->setEnabled(false);
        m_queries->submit(
            [session, filter]() {
                RevisionService service(session);
                return service.advancedCatalog(filter);
            },
            [this, generation](const TableData &data) {
                if (generation == m_generation)
                    display(data);
            });
    }
}
void RevisionUi::edit(const QString &kind, bool create) {
    qint64 id = 0;
    const int row = m_table->currentRow();
    if (kind == "contact")
        id = m_session.readerId;
    else if (!create) {
        if (row < 0)
            return;
        id = m_table->item(row, 0)->text().toLongLong();
        if (kind == "book_extra") {
            BookService service(m_session);
            BookRecord book;
            QString error;
            if (!service.findBook(m_table->item(row, 0)->text(), book, error)) {
                m_status->setText(error);
                return;
            }
            id = book.id;
        }
        if (kind == "reader_extra") {
            ReaderService service(m_session);
            ReaderRecord reader;
            QString error;
            if (!service.findReader(m_table->item(row, 0)->text(), reader, error)) {
                m_status->setText(error);
                return;
            }
            id = reader.id;
        }
    }
    RevisionService service(m_session);
    QString error;
    const auto initial = service.form(kind, id, error);
    if (!error.isEmpty()) {
        m_status->setText(error);
        return;
    }
    FormDialog dialog(kind, initial, m_session, id, m_window);
    if (dialog.exec() == QDialog::Accepted) {
        if (kind == "account" && id == m_session.userId) {
            m_window->findChild<QPushButton *>("logoutButton")->click();
            return;
        }
        m_refresh();
        m_status->setText(dialog.result.message);
    }
}
void RevisionUi::remove() {
    int row = m_table->currentRow();
    if (row < 0)
        return;
    if (QMessageBox::question(m_window, "确认操作",
                              QString("确认注销或删除“%1”（编号%2）？账号保留历史，不删除借阅。")
                                  .arg(m_table->item(row, 1)->text(),
                                       m_table->item(row, 0)->text())) != QMessageBox::Yes)
        return;
    const auto kind = m_key == "reader_types"     ? "reader_type"
                      : m_key == "accounts_full"  ? "account"
                      : m_key == "sources_manage" ? "source"
                                                  : "announcement";
    const auto id = m_table->item(row, 0)->text().toLongLong();
    Session verified = m_session;
    if (kind == "account" &&
        !AuditUi::confirm(verified, "account.remove", QString::number(id), m_window))
        return;
    RevisionService service(verified);
    auto result = service.remove(kind, id);
    m_refresh();
    m_status->setText(result.message);
}
void RevisionUi::requestExternal() {
    int row = m_table->currentRow();
    if (row < 0)
        return;
    const auto id = m_table->item(row, 0)->text().toLongLong();
    RevisionService permission(m_session);
    QString error;
    if (!permission.authorize(error)) {
        m_status->setText(error);
        return;
    }
    Database database;
    if (!database.open(&error)) {
        m_status->setText(error);
        return;
    }
    QSqlQuery q(database.connection());
    q.prepare("SELECT url,allowed_users,allowed_ips FROM library_sources WHERE id=? AND enabled=1");
    q.addBindValue(id);
    if (!q.exec() || !q.next()) {
        m_status->setText("接口已关闭或不存在。");
        return;
    }
    const QUrl endpoint(q.value(0).toString());
    const auto names = q.value(1).toString().split(',', Qt::SkipEmptyParts),
               ips = q.value(2).toString().split(',', Qt::SkipEmptyParts);
    QString actual = "guest";
    if (!m_session.isGuest()) {
        QSqlQuery user(database.connection());
        user.prepare("SELECT username FROM users WHERE id=?");
        user.addBindValue(m_session.userId);
        if (user.exec() && user.next())
            actual = user.value(0).toString();
    }
    bool userAllowed = false, ipAllowed = false;
    for (auto value : names)
        if (value.trimmed() == "*" || value.trimmed() == actual)
            userAllowed = true;
    for (auto value : ips)
        if (value.trimmed() == "*")
            ipAllowed = true;
        else
            for (const auto &address : QNetworkInterface::allAddresses())
                if (address == QHostAddress(value.trimmed()))
                    ipAllowed = true;
    if (!userAllowed || !ipAllowed) {
        m_status->setText("当前账号或本机IP不在此外馆访问范围内。");
        return;
    }
    bool ok = false;
    const QString keyword = QInputDialog::getText(m_window, "跨馆查询",
                                                  "输入书名、作者或编号（留空查看接口提供的目录）",
                                                  QLineEdit::Normal, {}, &ok);
    if (!ok)
        return;
    if (endpoint.host() == "127.0.0.1" && endpoint.port() == 18765)
        startDemo();
    QNetworkRequest request(endpoint);
    request.setTransferTimeout(8000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    const int generation = m_generation;
    auto *reply = m_network->get(request);
    reply->setReadBufferSize(2 * 1024 * 1024);
    m_external->setEnabled(false);
    m_status->setText("正在查询外馆，最多等待8秒…");
    auto *deadline = new QTimer(reply);
    deadline->setSingleShot(true);
    connect(deadline, &QTimer::timeout, reply, &QNetworkReply::abort);
    deadline->start(8000);
    connect(reply, &QNetworkReply::finished, this, [=]() {
        if (generation != m_generation) {
            reply->deleteLater();
            return;
        }
        m_external->setEnabled(true);
        TableData result;
        result.headers = {"外馆图书编号", "书名", "作者", "出版社", "可借数量", "资料说明"};
        if (reply->error() != QNetworkReply::NoError)
            result.error = "外馆查询失败或超时，请检查接口和网络。";
        else {
            auto document = QJsonDocument::fromJson(reply->readAll());
            QJsonArray rows =
                document.isArray() ? document.array() : document.object().value("books").toArray();
            if (!document.isArray() && !document.object().contains("books"))
                result.error = "外馆未返回兼容JSON目录。";
            else {
                result.success = true;
                for (const auto &value : rows) {
                    const auto item = value.toObject();
                    if (!keyword.isEmpty() &&
                        !(item.value("title").toString() + item.value("author").toString() +
                          item.value("id").toString())
                             .contains(keyword, Qt::CaseInsensitive))
                        continue;
                    result.rows << QVector<QVariant>{
                        item.value("id").toVariant(),        item.value("title").toVariant(),
                        item.value("author").toVariant(),    item.value("publisher").toVariant(),
                        item.value("available").toVariant(), item.value("summary").toVariant()};
                }
            }
        }
        display(result);
        m_external->setEnabled(false);
        m_status->setText(result.success
                              ? QString("外馆返回%1条结果；重新进入跨馆查询页面可更换外馆。")
                                    .arg(result.rows.size())
                              : result.error);
        reply->deleteLater();
    });
}
