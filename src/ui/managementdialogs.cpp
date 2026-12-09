#include "managementdialogs.h"
#include "../services/categoryservice.h"
#include <QVBoxLayout>
#include <QFormLayout>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QCloseEvent>
#include <QtConcurrent/QtConcurrentRun>

PasswordDialog::PasswordDialog(const Session &session, QWidget *parent)
    : QDialog(parent), m_watcher(new QFutureWatcher<PasswordResult>(this)) {
    setObjectName("PasswordDialog");
    setWindowTitle(QString::fromUtf8("修改密码"));
    resize(550, 390);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(12);
    auto *note = new QLabel(
        QString::fromUtf8(
            "修改当前应用账号 %1 的密码。新密码需为 8～128 位，包含英文字母和数字。成功后会返回登录页，请使用新密码登录。")
            .arg(session.username));
    note->setWordWrap(true);
    layout->addWidget(note);
    auto *form = new QFormLayout;
    auto edit = [&](const char *name, int length) {
        auto *field = new QLineEdit;
        field->setObjectName(name);
        field->setEchoMode(QLineEdit::Password);
        field->setMaxLength(length);
        return field;
    };
    m_old = edit("oldPasswordEdit", 256);
    m_new = edit("newPasswordEdit", 128);
    m_confirm = edit("confirmNewPasswordEdit", 128);
    form->addRow(QString::fromUtf8("原密码"), m_old);
    form->addRow(QString::fromUtf8("新密码"), m_new);
    form->addRow(QString::fromUtf8("确认新密码"), m_confirm);
    layout->addLayout(form);
    m_message = new QLabel;
    m_message->setObjectName("passwordMessageLabel");
    m_message->setWordWrap(true);
    layout->addWidget(m_message);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    m_save = new QPushButton(QString::fromUtf8("保存并重新登录"));
    m_save->setObjectName("savePasswordButton");
    m_cancel = new QPushButton(QString::fromUtf8("取消"));
    m_cancel->setObjectName("cancelPasswordButton");
    buttons->addWidget(m_cancel);
    buttons->addWidget(m_save);
    layout->addLayout(buttons);
    connect(m_cancel, &QPushButton::clicked, this, &PasswordDialog::reject);
    auto save = [this, session]() {
        if (m_busy)
            return;
        if (m_new->text() != m_confirm->text()) {
            m_message->setText(QString::fromUtf8("两次输入的新密码不一致。"));
            return;
        }
        const auto old = m_old->text(), next = m_new->text(), confirmation = m_confirm->text();
        m_busy = true;
        for (auto *field : {m_old, m_new, m_confirm})
            field->setEnabled(false);
        m_save->setEnabled(false);
        m_cancel->setEnabled(false);
        m_message->setText(QString::fromUtf8("正在验证并保存，请稍候…"));
        m_watcher->setFuture(QtConcurrent::run(
            [=]() { return AuthService::changePassword(session, old, next, confirmation); }));
    };
    connect(m_save, &QPushButton::clicked, this, save);
    connect(m_confirm, &QLineEdit::returnPressed, this, save);
    connect(m_watcher, &QFutureWatcher<PasswordResult>::finished, this, [this]() {
        const auto result = m_watcher->result();
        m_busy = false;
        m_old->clear();
        for (auto *field : {m_old, m_new, m_confirm})
            field->setEnabled(true);
        m_save->setEnabled(true);
        m_cancel->setEnabled(true);
        if (result.success) {
            m_new->clear();
            m_confirm->clear();
            accept();
        } else
            m_message->setText(result.message);
    });
}
void PasswordDialog::reject() {
    if (!m_busy) {
        m_old->clear();
        m_new->clear();
        m_confirm->clear();
        QDialog::reject();
    }
}
void PasswordDialog::closeEvent(QCloseEvent *event) {
    if (m_busy)
        event->ignore();
    else
        QDialog::closeEvent(event);
}

CategoryDialog::CategoryDialog(const Session &session, qint64 id, const QString &name,
                               QWidget *parent)
    : QDialog(parent) {
    setObjectName("CategoryDialog");
    setWindowTitle(id ? QString::fromUtf8("修改图书分类") : QString::fromUtf8("新增图书分类"));
    resize(490, 240);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 20, 24, 20);
    auto *note = new QLabel(
        id ? QString::fromUtf8("改名后，相关图书会显示新的分类名称，分类编号与关联保持不变。")
           : QString::fromUtf8("新增分类后，即可在新增或修改图书时选择。"));
    note->setWordWrap(true);
    layout->addWidget(note);
    auto *form = new QFormLayout;
    auto *field = new QLineEdit(name);
    field->setObjectName("categoryNameEdit");
    field->setMaxLength(50);
    form->addRow(QString::fromUtf8("分类名称"), field);
    layout->addLayout(form);
    auto *message = new QLabel;
    message->setObjectName("categoryMessageLabel");
    message->setWordWrap(true);
    layout->addWidget(message);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    auto *save = new QPushButton(QString::fromUtf8("保存分类"));
    save->setObjectName("saveCategoryButton");
    auto *cancel = new QPushButton(QString::fromUtf8("取消"));
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    layout->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(save, &QPushButton::clicked, this, [=]() {
        CategoryService service(session);
        const auto result = service.save(id, field->text());
        if (result.success) {
            savedId = result.id;
            savedMessage = result.message;
            accept();
        } else
            message->setText(result.message);
    });
}
