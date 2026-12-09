#include "auditui.h"
#include "../core/audit.h"
#include "../core/asyncquery.h"
#include <QDialog>
#include <QVBoxLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressDialog>
#include <QFutureWatcher>
#include <QEventLoop>
#include <QDateEdit>
#include <QPushButton>
#include <QLabel>
#include <QTableWidget>
namespace AuditUi {
bool confirm(Session &s, const QString &a, const QString &o, QWidget *parent) {
    bool ok = false;
    auto password = QInputDialog::getText(parent, "再次验证身份",
                                          "请输入当前管理员的应用登录密码（不是MySQL密码）",
                                          QLineEdit::Password, {}, &ok);
    if (!ok)
        return false;
    QProgressDialog progress("正在验证管理员身份…", QString(), 0, 0, parent);
    progress.setWindowModality(Qt::WindowModal);
    progress.setCancelButton(nullptr);
    QFutureWatcher<QString> watcher;
    QEventLoop loop;
    QObject::connect(&watcher, &QFutureWatcher<QString>::finished, &loop, &QEventLoop::quit);
    watcher.setFuture(
        QtConcurrent::run([s, password, a, o]() { return Audit::issue(s, password, a, o); }));
    progress.show();
    if (!watcher.isFinished())
        loop.exec();
    progress.close();
    password.clear();
    s.confirmationToken = watcher.result();
    if (s.confirmationToken.isEmpty()) {
        QMessageBox::warning(parent, "验证未通过", "密码不正确或管理员身份已经失效，操作未执行。");
        return false;
    }
    return true;
}
void show(const Session &s, QWidget *parent) {
    QDialog dialog(parent);
    dialog.setWindowTitle("操作审计（只读）");
    dialog.resize(1000, 650);
    auto *layout = new QVBoxLayout(&dialog);
    auto *notice = new QLabel(
        "已有库请先启用审计，再进行管理写操作。只记录事件与对象编号，不存密码或个人资料。查询最多显示200条；无修改删除入口。");
    notice->setWordWrap(true);
    layout->addWidget(notice);
    auto *from = new QDateEdit(QDate::currentDate().addDays(-30)),
         *to = new QDateEdit(QDate::currentDate());
    for (auto *d : {from, to}) {
        d->setCalendarPopup(true);
        d->setDisplayFormat("yyyy-MM-dd");
        layout->addWidget(d);
    }
    auto *action = new QLineEdit;
    action->setPlaceholderText("操作类型精确筛选，例如book.write，留空全部");
    layout->addWidget(action);
    auto *actor = new QLineEdit;
    actor->setPlaceholderText("操作者用户编号，留空全部");
    layout->addWidget(actor);
    auto *enable = new QPushButton("启用审计（仅新增审计表）"), *query = new QPushButton("查询"),
         *close = new QPushButton("关闭");
    layout->addWidget(enable);
    layout->addWidget(query);
    auto *table = new QTableWidget;
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(table, 1);
    auto *status = new QLabel;
    status->setWordWrap(true);
    layout->addWidget(status);
    layout->addWidget(close);
    auto *queue = new AsyncQuery(&dialog);
    QObject::connect(close, &QPushButton::clicked, &dialog, &QDialog::reject);
    QObject::connect(query, &QPushButton::clicked, &dialog, [=]() {
        table->setRowCount(0);
        status->setText("正在查询…");
        const auto f = from->date(), t = to->date();
        const auto a = action->text(), u = actor->text();
        queue->submit(
            [=]() { return Audit::list(s, f, t, a, u); },
            [=](const TableData &data) {
                if (!data.success) {
                    status->setText(data.error);
                    return;
                }
                table->setColumnCount(data.headers.size());
                table->setHorizontalHeaderLabels(data.headers);
                table->setRowCount(data.rows.size());
                for (int r = 0; r < data.rows.size(); ++r)
                    for (int c = 0; c < data.headers.size(); ++c)
                        table->setItem(r, c, new QTableWidgetItem(data.rows[r][c].toString()));
                table->resizeColumnsToContents();
                status->setText(
                    QString("显示最近%1条；时间筛选包含首尾日期。").arg(data.rows.size()));
            });
    });
    QObject::connect(enable, &QPushButton::clicked, &dialog, [=, &dialog]() {
        Session verified = s;
        if (!confirm(verified, "audit.enable", "audit_log", &dialog))
            return;
        enable->setEnabled(false);
        query->setEnabled(false);
        close->setEnabled(false);
        queue->submit(
            [verified]() {
                Database d;
                QString e;
                bool ok = d.open(&e) &&
                          Audit::consume(d.connection(), verified, "audit.enable", "audit_log") &&
                          Audit::install(d.connection(), verified) &&
                          Audit::append(d.connection(), verified, "audit.enabled", "audit_log");
                return TableData{
                    ok, ok ? QString() : QString("启用失败，请核对身份及MySQL建表权限。"), {}, {}};
            },
            [=](const TableData &r) {
                enable->setEnabled(true);
                query->setEnabled(true);
                close->setEnabled(true);
                status->setText(r.success ? QString("审计已启用。查询或重新执行之前未保存的操作。")
                                          : r.error);
            });
    });
    dialog.exec();
}
}
