#include "readerdialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QScrollArea>
#include <QLineEdit>
#include <QComboBox>
#include <QDateEdit>
#include <QLabel>
#include <QPushButton>
#include <QCloseEvent>
#include <QSqlQuery>
#include <QtConcurrent/QtConcurrentRun>

ReaderDialog::ReaderDialog(const Session &session, const ReaderRecord &record, QWidget *parent)
    : QDialog(parent), m_session(session), m_record(record),
      m_watcher(new QFutureWatcher<ReaderResult>(this)) {
    setObjectName("ReaderDialog");
    setWindowTitle(record.id ? QString::fromUtf8("修改读者资料") : QString::fromUtf8("登记新读者"));
    resize(660, 680);
    setMinimumSize(580, 590);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 22, 24, 22);
    layout->setSpacing(12);
    auto *note = new QLabel(
        record.id
            ? QString::fromUtf8(
                  "修改读者资料，登录用户名和密码保持不变。类别调整不改变现有借阅的应还日期。")
            : QString::fromUtf8(
                  "一次保存同时创建登录账号和读者资料。请将初始账号和密码告知本人。"));
    note->setWordWrap(true);
    layout->addWidget(note);
    auto *scroll = new QScrollArea;
    scroll->setObjectName("readerScroll");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_fields = new QWidget;
    m_fields->setObjectName("readerFields");
    scroll->setWidget(m_fields);
    auto *form = new QFormLayout(m_fields);
    form->setSpacing(10);
    form->setContentsMargins(0, 4, 12, 4);
    layout->addWidget(scroll, 1);
    auto edit = [&](const char *name, int max, const QString &value) {
        auto *w = new QLineEdit(value, m_fields);
        w->setObjectName(name);
        w->setMaxLength(max);
        return w;
    };
    m_username = edit("readerUsernameEdit", 50, record.username);
    m_username->setReadOnly(record.id > 0);
    m_username->setPlaceholderText("reader_demo01");
    form->addRow(QString::fromUtf8("登录用户名 *"), m_username);
    m_password = edit("initialPasswordEdit", 128, {});
    m_password->setEchoMode(QLineEdit::Password);
    m_confirm = edit("confirmPasswordEdit", 128, {});
    m_confirm->setEchoMode(QLineEdit::Password);
    if (record.id == 0) {
        m_password->setPlaceholderText(QString::fromUtf8("至少 8 位，同时包含字母和数字"));
        form->addRow(QString::fromUtf8("初始密码 *"), m_password);
        form->addRow(QString::fromUtf8("确认密码 *"), m_confirm);
    } else {
        m_password->hide();
        m_confirm->hide();
    }
    m_number = edit("readerNumberEdit", 30, record.readerNo);
    m_number->setPlaceholderText("R0007");
    form->addRow(QString::fromUtf8("读者编号 *"), m_number);
    m_name = edit("readerNameEdit", 50, record.name);
    form->addRow(QString::fromUtf8("姓名 *"), m_name);
    m_department = edit("readerDepartmentEdit", 100, record.department);
    form->addRow(QString::fromUtf8("学院／单位 *"), m_department);
    m_email = edit("readerEmailEdit", 120, record.email);
    m_email->setPlaceholderText(QString::fromUtf8("可留空"));
    form->addRow(QString::fromUtf8("邮箱"), m_email);
    m_type = new QComboBox;
    m_type->setObjectName("readerTypeCombo");
    m_type->addItem(QString::fromUtf8("请选择类别"), 0);
    form->addRow(QString::fromUtf8("读者类别 *"), m_type);
    m_until = new QDateEdit(record.validUntil.isValid() ? record.validUntil
                                                        : QDate::currentDate().addYears(2));
    m_until->setObjectName("readerValidUntilEdit");
    m_until->setDisplayFormat("yyyy-MM-dd");
    m_until->setCalendarPopup(true);
    form->addRow(QString::fromUtf8("有效期至 *"), m_until);
    m_message = new QLabel;
    m_message->setObjectName("readerErrorLabel");
    m_message->setWordWrap(true);
    m_message->setMinimumHeight(44);
    m_message->setStyleSheet("color:#a33c32;");
    layout->addWidget(m_message);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    m_cancel = new QPushButton(QString::fromUtf8("取消"));
    m_cancel->setObjectName("cancelReaderButton");
    m_save = new QPushButton(QString::fromUtf8("保存读者"));
    m_save->setObjectName("saveReaderButton");
    buttons->addWidget(m_cancel);
    buttons->addWidget(m_save);
    layout->addLayout(buttons);
    connect(m_cancel, &QPushButton::clicked, this, &ReaderDialog::reject);
    connect(m_save, &QPushButton::clicked, this, [this]() { save(); });
    ReaderService service(session);
    QVector<QPair<int, QString>> rows;
    QString error;
    if (!service.readerTypes(rows, error)) {
        m_message->setText(error);
        m_save->setEnabled(false);
    } else
        for (const auto &row : rows)
            m_type->addItem(row.second, row.first);
    m_type->setCurrentIndex(qMax(0, m_type->findData(record.typeId)));
    if (record.id == 0)
        connect(m_type, &QComboBox::currentIndexChanged, this, [this]() {
            Database db;
            QString error;
            if (!db.open(&error))
                return;
            QSqlQuery q(db.connection());
            q.prepare("SELECT valid_years FROM reader_types WHERE id=?");
            q.addBindValue(m_type->currentData());
            if (q.exec() && q.next())
                m_until->setDate(QDate::currentDate().addYears(q.value(0).toInt()));
        });
    connect(m_watcher, &QFutureWatcher<ReaderResult>::finished, this, [this]() {
        const auto result = m_watcher->result();
        m_busy = false;
        m_fields->setEnabled(true);
        m_cancel->setEnabled(true);
        m_save->setEnabled(true);
        m_save->setText(QString::fromUtf8("保存读者"));
        if (result.success) {
            savedNumber = m_number->text().trimmed();
            savedMessage = result.message;
            m_password->clear();
            m_confirm->clear();
            accept();
        } else
            m_message->setText(result.message);
    });
}
void ReaderDialog::save() {
    if (m_busy)
        return;
    if (m_record.id == 0 && m_password->text() != m_confirm->text()) {
        m_message->setText(QString::fromUtf8("两次输入的密码不一致。"));
        return;
    }
    auto record = m_record;
    record.username = m_username->text();
    record.readerNo = m_number->text();
    record.name = m_name->text();
    record.department = m_department->text();
    record.email = m_email->text();
    record.typeId = m_type->currentData().toInt();
    record.validUntil = m_until->date();
    const auto password = m_password->text();
    const auto session = m_session;
    m_busy = true;
    m_fields->setEnabled(false);
    m_save->setEnabled(false);
    m_cancel->setEnabled(false);
    m_message->setText(QString::fromUtf8("正在验证并保存，请稍候…"));
    m_save->setText(QString::fromUtf8("正在保存…"));
    m_watcher->setFuture(QtConcurrent::run([session, record, password]() {
        ReaderService service(session);
        return service.saveReader(record, password);
    }));
}
void ReaderDialog::reject() {
    if (!m_busy) {
        m_password->clear();
        m_confirm->clear();
        QDialog::reject();
    }
}
void ReaderDialog::closeEvent(QCloseEvent *event) {
    if (m_busy)
        event->ignore();
    else
        QDialog::closeEvent(event);
}
