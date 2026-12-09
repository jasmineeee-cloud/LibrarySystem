#include "connectiondialog.h"
#include "../core/connectionsettings.h"
#include <QFormLayout>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>

ConnectionDialog::ConnectionDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle(QString::fromUtf8("数据库连接设置"));
    resize(620, 320);
    auto *layout = new QFormLayout(this);
    const auto current = ConnectionSettings::load();
    auto *info = new QLabel(QString::fromUtf8(
        "先在Windows的64位ODBC管理器创建数据源。此处不填写密码。\n测试仅检查连接和结构版本，不会建库、改表或升级数据。"));
    info->setWordWrap(true);
    layout->addRow(info);
    auto *dsn = new QLineEdit(current.dsn);
    dsn->setObjectName("connectionDsn");
    auto *database = new QLineEdit(current.database);
    database->setObjectName("connectionDatabase");
    database->setMaxLength(64);
    layout->addRow(QString::fromUtf8("数据源名称"), dsn);
    layout->addRow(QString::fromUtf8("数据库名称"), database);
    auto *status = new QLabel;
    status->setWordWrap(true);
    status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addRow(status);
    auto *test = new QPushButton(QString::fromUtf8("测试连接"));
    test->setObjectName("testConnectionButton");
    auto *save = new QPushButton(QString::fromUtf8("保存并返回"));
    save->setObjectName("saveConnectionButton");
    save->setEnabled(false);
    auto *cancel = new QPushButton(QString::fromUtf8("取消"));
    layout->addRow(test, save);
    layout->addRow(cancel);
    auto *watcher = new QFutureWatcher<QString>(this);
    auto invalidate = [save, status]() {
        save->setEnabled(false);
        status->clear();
    };
    connect(dsn, &QLineEdit::textChanged, this, invalidate);
    connect(database, &QLineEdit::textChanged, this, invalidate);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(test, &QPushButton::clicked, this, [=]() {
        ConnectionSettings candidate;
        candidate.dsn = dsn->text().trimmed();
        candidate.database = database->text().trimmed();
        QString error;
        if (!candidate.validate(&error)) {
            status->setText(error);
            return;
        }
        test->setEnabled(false);
        save->setEnabled(false);
        dsn->setEnabled(false);
        database->setEnabled(false);
        status->setText(QString::fromUtf8("正在检查连接和结构版本…"));
        watcher->setFuture(QtConcurrent::run([candidate]() { return candidate.probe(); }));
    });
    connect(watcher, &QFutureWatcher<QString>::finished, this, [=]() {
        const auto error = watcher->result();
        test->setEnabled(true);
        dsn->setEnabled(true);
        database->setEnabled(true);
        status->setText(error.isEmpty() ? QString::fromUtf8("连接成功，结构版本为2，可以保存。")
                                        : error);
        save->setEnabled(error.isEmpty());
    });
    connect(save, &QPushButton::clicked, this, [=]() {
        ConnectionSettings candidate;
        candidate.dsn = dsn->text().trimmed();
        candidate.database = database->text().trimmed();
        QString error;
        if (candidate.save(&error))
            accept();
        else
            status->setText(error);
    });
    if (ConnectionSettings::overridden()) {
        info->setText(QString::fromUtf8(
            "当前连接由环境变量指定。请退出并清除LIBRARY_DSN和LIBRARY_DATABASE后再修改本机设置。"));
        test->setEnabled(false);
        dsn->setEnabled(false);
        database->setEnabled(false);
    }
}
