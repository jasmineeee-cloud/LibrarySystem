#include "loginwindow.h"
#include "ui_loginwindow.h"
#include "../core/authservice.h"
#include "revisionui.h"
#include <QPushButton>
#include "connectiondialog.h"
#include "../core/connectionsettings.h"
#include <QTimer>
#include "../core/applog.h"
#include <QDesktopServices>
#include <QUrl>
#include <QFileInfo>
#include <QMessageBox>
#include <QtConcurrent/QtConcurrentRun>

LoginWindow::LoginWindow(QWidget *parent)
    : QWidget(parent), ui(new Ui::LoginWindow), m_watcher(new QFutureWatcher<AuthResult>(this)) {
    ui->setupUi(this);
    auto *logsButton = new QPushButton(QString::fromUtf8("打开诊断日志"), this);
    logsButton->setObjectName("openDiagnosticsButton");
    ui->loginFootnote->parentWidget()->layout()->addWidget(logsButton);
    connect(logsButton, &QPushButton::clicked, this, [this]() {
        if (!QFileInfo::exists(AppLog::file())) {
            QMessageBox::warning(this, "诊断日志",
                                 "日志未能写入，请检查当前用户应用数据目录的写入权限。");
            return;
        }
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(AppLog::directory())))
            QMessageBox::information(this, "诊断日志位置", AppLog::directory());
    });
    auto *connectionButton = new QPushButton(QString::fromUtf8("数据库连接设置"), this);
    connectionButton->setObjectName("connectionSettingsButton");
    ui->loginFootnote->parentWidget()->layout()->addWidget(connectionButton);
    connect(connectionButton, &QPushButton::clicked, this, [this]() {
        if (!m_busy) {
            ConnectionDialog dialog(this);
            dialog.exec();
        }
    });
    connect(m_watcher, &QFutureWatcher<AuthResult>::started, connectionButton,
            [connectionButton]() { connectionButton->setEnabled(false); });
    connect(m_watcher, &QFutureWatcher<AuthResult>::finished, connectionButton,
            [connectionButton]() { connectionButton->setEnabled(true); });
    if (!ConnectionSettings::configured() && !ConnectionSettings::overridden())
        QTimer::singleShot(0, this, [this]() {
            ConnectionDialog dialog(this);
            dialog.exec();
        });
    ui->loginFootnote->setText(
        QString::fromUtf8("用户名和密码都留空可进入游客模式；任意页面按F1查看帮助。"));
    auto *helpButton = new QPushButton(QString::fromUtf8("操作帮助 F1"));
    helpButton->setObjectName("loginHelpButton");
    ui->loginFootnote->parentWidget()->layout()->addWidget(helpButton);
    connect(helpButton, &QPushButton::clicked, this, [this]() { RevisionUi::help(this); });
    ui->passwordEdit->setEchoMode(QLineEdit::Password);
    ui->usernameEdit->setMaxLength(50);
    ui->passwordEdit->setMaxLength(256);
    connect(ui->loginButton, &QPushButton::clicked, this, &LoginWindow::submit);
    connect(ui->passwordEdit, &QLineEdit::returnPressed, this, &LoginWindow::submit);
    connect(ui->usernameEdit, &QLineEdit::returnPressed, ui->passwordEdit,
            qOverload<>(&QLineEdit::setFocus));
    connect(ui->showPasswordCheck, &QCheckBox::toggled, this, [this](bool show) {
        ui->passwordEdit->setEchoMode(show ? QLineEdit::Normal : QLineEdit::Password);
    });
    connect(m_watcher, &QFutureWatcher<AuthResult>::finished, this, [this]() {
        const auto result = m_watcher->result();
        m_busy = false;
        ui->usernameEdit->setEnabled(true);
        ui->passwordEdit->setEnabled(true);
        ui->loginButton->setEnabled(true);
        ui->showPasswordCheck->setEnabled(true);
        ui->loginButton->setText(QString::fromUtf8("登 录"));
        ui->passwordEdit->clear();
        if (result.success) {
            ui->errorLabel->clear();
            emit authenticated(result.session);
        } else {
            ui->errorLabel->setText(result.message);
            ui->passwordEdit->setFocus();
        }
    });
}
LoginWindow::~LoginWindow() {
    delete ui;
}
void LoginWindow::reset() {
    ui->passwordEdit->clear();
    ui->showPasswordCheck->setChecked(false);
    ui->errorLabel->clear();
    ui->usernameEdit->setFocus();
}
void LoginWindow::submit() {
    if (m_busy)
        return;
    const QString username = ui->usernameEdit->text().trimmed();
    const QString password = ui->passwordEdit->text();
    if (username.isEmpty() != password.isEmpty()) {
        ui->errorLabel->setText(QString::fromUtf8("请输入用户名和密码。"));
        return;
    }
    m_busy = true;
    ui->errorLabel->setText(QString::fromUtf8("正在连接数据库并验证账号，请稍候…"));
    ui->usernameEdit->setEnabled(false);
    ui->passwordEdit->setEnabled(false);
    ui->loginButton->setEnabled(false);
    ui->showPasswordCheck->setEnabled(false);
    ui->loginButton->setText(QString::fromUtf8("正在验证…"));
    m_watcher->setFuture(QtConcurrent::run(
        [username, password]() { return AuthService::authenticate(username, password); }));
}
