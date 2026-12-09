#include "backupdialog.h"
#include "../ui/auditui.h"
#include "backupservice.h"
#include <QVBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QFileDialog>
#include <QMessageBox>
#include <QDateTime>
#include <QDir>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QCloseEvent>

BackupDialog::BackupDialog(const Session &session, QWidget *parent) : QDialog(parent) {
    setObjectName("backupDialog");
    setWindowTitle("数据库备份与恢复");
    resize(700, 450);
    auto *layout = new QVBoxLayout(this);
    auto *note = new QLabel(
        "备份包含账号哈希及个人资料，请勿上传GitHub。\n恢复只创建新的library_restore_数据库，绝不覆盖现有库。\n此功能保存12张业务表；启用阅读推荐后同时保存3张兴趣与反馈表。视图及结构使用内置版本2模板；不包含MySQL用户、服务器配置、额外自建表或触发器。\n请在无结构修改的维护时段备份。恢复后先验证，再手动切换连接。");
    note->setWordWrap(true);
    layout->addWidget(note);
    auto *file = new QLineEdit;
    file->setObjectName("backupFilePath");
    file->setPlaceholderText("选择本机备份文件");
    layout->addWidget(file);
    auto *choose = new QPushButton("选择备份文件");
    layout->addWidget(choose);
    auto *target = new QLineEdit("library_restore_" +
                                 QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss"));
    target->setObjectName("restoreDatabaseName");
    layout->addWidget(new QLabel("恢复到全新数据库名称"));
    layout->addWidget(target);
    auto *backup = new QPushButton("创建备份"), *inspect = new QPushButton("校验文件"),
         *restore = new QPushButton("恢复到新库"), *close = new QPushButton("关闭");
    backup->setObjectName("createBackupButton");
    inspect->setObjectName("inspectBackupButton");
    restore->setObjectName("restoreBackupButton");
    for (auto *b : {backup, inspect, restore, close})
        layout->addWidget(b);
    auto *status = new QLabel;
    status->setObjectName("backupStatus");
    status->setWordWrap(true);
    status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(status);
    auto *watcher = new QFutureWatcher<BackupResult>(this);
    connect(choose, &QPushButton::clicked, this, [=]() {
        auto path =
            QFileDialog::getOpenFileName(this, "选择备份", file->text(), "图书馆备份 (*.json)");
        if (!path.isEmpty())
            file->setText(path);
    });
    auto run = [=](int action) {
        if (m_busy)
            return;
        QString path = file->text();
        if (action == 0) {
            QDir().mkpath("D:/LibraryBackups");
            path = QFileDialog::getSaveFileName(
                this, "保存敏感备份文件",
                "D:/LibraryBackups/library-" +
                    QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".json",
                "图书馆备份 (*.json)");
            if (path.isEmpty())
                return;
            file->setText(path);
        }
        if (path.isEmpty()) {
            status->setText("请先选择备份文件。");
            return;
        }
        const auto database = target->text().trimmed();
        if (action == 2 && QMessageBox::question(
                               this, "确认恢复到新库",
                               "确认将选中文件恢复到新库“" + database +
                                   "”？\n不会覆盖旧库。失败可能保留部分新库结构，需要人工检查。") !=
                               QMessageBox::Yes)
            return;
        Session operationSession = session;
        if (action == 2 && !AuditUi::confirm(operationSession, "database.restore", database, this))
            return;
        m_busy = true;
        for (auto *b : {backup, inspect, restore, choose, close})
            b->setEnabled(false);
        file->setEnabled(false);
        target->setEnabled(false);
        status->setText("正在处理，请勿关闭程序…");
        watcher->setFuture(QtConcurrent::run([=]() {
            BackupService service(operationSession);
            return action == 0   ? service.backup(path)
                   : action == 1 ? service.inspect(path)
                                 : service.restore(path, database);
        }));
    };
    connect(backup, &QPushButton::clicked, this, [=]() { run(0); });
    connect(inspect, &QPushButton::clicked, this, [=]() { run(1); });
    connect(restore, &QPushButton::clicked, this, [=]() { run(2); });
    connect(close, &QPushButton::clicked, this, &BackupDialog::reject);
    connect(watcher, &QFutureWatcher<BackupResult>::finished, this, [=]() {
        m_busy = false;
        for (auto *b : {backup, inspect, restore, choose, close})
            b->setEnabled(true);
        file->setEnabled(true);
        target->setEnabled(true);
        const auto result = watcher->result();
        status->setText(result.message +
                        (result.target.isEmpty() ? QString() : "\n新库：" + result.target));
    });
}
void BackupDialog::reject() {
    if (!m_busy)
        QDialog::reject();
}
