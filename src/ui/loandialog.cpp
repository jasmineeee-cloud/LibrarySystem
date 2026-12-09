#include "loandialog.h"
#include <QVBoxLayout>
#include <QFormLayout>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
LoanDialog::LoanDialog(const Session &session, QWidget *parent, qint64 reservationId,
                       const QString &readerNo)
    : QDialog(parent) {
    setWindowTitle(QString::fromUtf8("办理借书"));
    resize(540, 310);
    auto *layout = new QVBoxLayout(this);
    auto *help = new QLabel(QString::fromUtf8(
        "读者编号：在「读者信息」中查看（不是登录账号）。\n实体册条码：在「图书目录 → 实体册管理」中查看。\n保存时会检查资格、借阅上限、实体册状态及预约顺序。"));
    help->setWordWrap(true);
    layout->addWidget(help);
    auto *form = new QFormLayout;
    auto *reader = new QLineEdit;
    reader->setObjectName("borrowReaderNoEdit");
    reader->setMaxLength(30);
    auto *barcode = new QLineEdit;
    barcode->setObjectName("borrowBarcodeEdit");
    barcode->setMaxLength(40);
    form->addRow(QString::fromUtf8("读者编号"), reader);
    form->addRow(QString::fromUtf8("实体册条码"), barcode);
    layout->addLayout(form);
    if (reservationId > 0) {
        setWindowTitle(QString::fromUtf8("预约取书"));
        reader->setText(readerNo);
        reader->setReadOnly(true);
        help->setText(QString::fromUtf8(
            "请核对读者身份，填写这本预约图书的实体册条码。\n系统将重新检查队首、取书期限和借阅资格。"));
    }
    auto *error = new QLabel;
    error->setObjectName("borrowMessageLabel");
    error->setWordWrap(true);
    layout->addWidget(error);
    auto *buttons = new QHBoxLayout;
    auto *save = new QPushButton(QString::fromUtf8("确认借书"));
    save->setObjectName("saveBorrowButton");
    auto *cancel = new QPushButton(QString::fromUtf8("取消"));
    buttons->addStretch();
    buttons->addWidget(save);
    buttons->addWidget(cancel);
    layout->addLayout(buttons);
    if (reservationId > 0)
        save->setText(QString::fromUtf8("确认取书并借出"));
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(save, &QPushButton::clicked, this, [=]() {
        save->setEnabled(false);
        LoanService service(session);
        const auto result = reservationId > 0 ? service.pickup(reservationId, barcode->text())
                                              : service.borrow(reader->text(), barcode->text());
        if (result.success) {
            savedMessage = result.message;
            accept();
        } else {
            error->setText(result.message);
            save->setEnabled(true);
        }
    });
}
