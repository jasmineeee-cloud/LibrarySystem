#include "loginwindow.h"
#include "ui_loginwindow.h"
#include "authservice.h"
#include "revisionui.h"
#include <QPushButton>
#include <QtConcurrent/QtConcurrentRun>

LoginWindow::LoginWindow(QWidget *parent) : QWidget(parent),ui(new Ui::LoginWindow),m_watcher(new QFutureWatcher<AuthResult>(this)) {
    ui->setupUi(this);
    ui->loginFootnote->setText(QString::fromUtf8("用户名和密码都留空可进入游客模式；任意页面按F1查看帮助。"));
    auto *helpButton=new QPushButton(QString::fromUtf8("操作帮助 F1"));helpButton->setObjectName("loginHelpButton");ui->loginFootnote->parentWidget()->layout()->addWidget(helpButton);connect(helpButton,&QPushButton::clicked,this,[this](){RevisionUi::help(this);});
    ui->passwordEdit->setEchoMode(QLineEdit::Password);
    ui->usernameEdit->setMaxLength(50);
    ui->passwordEdit->setMaxLength(256);
    connect(ui->loginButton,&QPushButton::clicked,this,&LoginWindow::submit);
    connect(ui->passwordEdit,&QLineEdit::returnPressed,this,&LoginWindow::submit);
    connect(ui->usernameEdit,&QLineEdit::returnPressed,ui->passwordEdit,qOverload<>(&QLineEdit::setFocus));
    connect(ui->showPasswordCheck,&QCheckBox::toggled,this,[this](bool show){ui->passwordEdit->setEchoMode(show?QLineEdit::Normal:QLineEdit::Password);});
    connect(m_watcher,&QFutureWatcher<AuthResult>::finished,this,[this](){
        const auto result=m_watcher->result();
        m_busy=false;
        ui->usernameEdit->setEnabled(true);ui->passwordEdit->setEnabled(true);ui->loginButton->setEnabled(true);ui->showPasswordCheck->setEnabled(true);
        ui->loginButton->setText(QString::fromUtf8("登 录"));
        ui->passwordEdit->clear();
        if(result.success){ui->errorLabel->clear();emit authenticated(result.session);}
        else {ui->errorLabel->setText(result.message);ui->passwordEdit->setFocus();}
    });
}
LoginWindow::~LoginWindow(){delete ui;}
void LoginWindow::reset(){ui->passwordEdit->clear();ui->showPasswordCheck->setChecked(false);ui->errorLabel->clear();ui->usernameEdit->setFocus();}
void LoginWindow::submit(){
    if(m_busy)return;
    const QString username=ui->usernameEdit->text().trimmed();
    const QString password=ui->passwordEdit->text();
    if(username.isEmpty() != password.isEmpty()){ui->errorLabel->setText(QString::fromUtf8("请输入用户名和密码。"));return;}
    m_busy=true;
    ui->errorLabel->setText(QString::fromUtf8("正在连接数据库并验证账号，请稍候…"));
    ui->usernameEdit->setEnabled(false);ui->passwordEdit->setEnabled(false);ui->loginButton->setEnabled(false);ui->showPasswordCheck->setEnabled(false);
    ui->loginButton->setText(QString::fromUtf8("正在验证…"));
    m_watcher->setFuture(QtConcurrent::run([username,password](){return AuthService::authenticate(username,password);}));
}
