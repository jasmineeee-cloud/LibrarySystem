#include "mainwindow.h"
#include "auditui.h"
#include "ui_mainwindow.h"
#include <QPushButton>
#include <QLabel>
#include <QCheckBox>
#include <QLineEdit>
#include <QMessageBox>
#include "bookdialogs.h"
#include "readerdialog.h"
#include "loandialog.h"
#include "../services/loanservice.h"
#include "../services/circulationservice.h"
#include "managementdialogs.h"
#include "../services/categoryservice.h"

bool MainWindow::selectedBook(BookRecord &book) {
    const int row = ui->table->currentRow();
    if (row < 0 || !ui->table->item(row, 0)) {
        ui->statusLabel->setText(QString::fromUtf8("请先选中一行图书。"));
        return false;
    }
    QString error;
    if (!m_books.findBook(ui->table->item(row, 0)->text(), book, error)) {
        ui->statusLabel->setText(error);
        return false;
    }
    return true;
}

void MainWindow::editBook(bool create) {
    if (!m_session.isAdmin())
        return;
    BookRecord book;
    if (!create && !selectedBook(book))
        return;
    BookDialog dialog(m_books, book, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const auto code = dialog.findChild<QLineEdit *>("catalogNoEdit")->text().trimmed();
    m_focusKey = code;
    reload();
    for (int r = 0; r < ui->table->rowCount(); ++r)
        if (ui->table->item(r, 0)->text() == code) {
            ui->table->selectRow(r);
            ui->table->scrollToItem(ui->table->item(r, 0));
            break;
        }
    ui->statusLabel->setText(
        dialog.savedMessage +
        QString::fromUtf8("；已保留筛选条件，如记录未显示可调整条件或翻页查看。"));
}

void MainWindow::manageCopies() {
    BookRecord book;
    if (!selectedBook(book))
        return;
    CopiesDialog dialog(m_books, book, this);
    dialog.exec();
    reload();
}

void MainWindow::withdrawBook() {
    BookRecord book;
    if (!selectedBook(book))
        return;
    if (QMessageBox::question(
            this, QString::fromUtf8("确认注销图书"),
            QString::fromUtf8("注销《%1》及其实体册？注销后不再向读者显示，资料与借阅历史保留。")
                .arg(book.title)) != QMessageBox::Yes)
        return;
    Session verified = m_session;
    if (!AuditUi::confirm(verified, "book.withdraw", QString::number(book.id), this))
        return;
    const auto result = BookService(verified).withdrawBook(book.id);
    if (result.success)
        reload();
    ui->statusLabel->setText(result.message);
}

bool MainWindow::selectedReader(ReaderRecord &reader) {
    const int row = ui->table->currentRow();
    if (row < 0 || !ui->table->item(row, 0)) {
        ui->statusLabel->setText(QString::fromUtf8("请先选中一行读者。"));
        return false;
    }
    QString error;
    if (!m_readers.findReader(ui->table->item(row, 0)->text(), reader, error)) {
        ui->statusLabel->setText(error);
        return false;
    }
    return true;
}

void MainWindow::editReader(bool create) {
    if (!m_session.isAdmin())
        return;
    ReaderRecord reader;
    if (!create && !selectedReader(reader))
        return;
    ReaderDialog dialog(m_session, reader, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_focusKey = dialog.savedNumber;
    reload();
    for (int r = 0; r < ui->table->rowCount(); ++r)
        if (ui->table->item(r, 0)->text() == dialog.savedNumber) {
            ui->table->selectRow(r);
            ui->table->scrollToItem(ui->table->item(r, 0));
            break;
        }
    ui->statusLabel->setText(
        dialog.savedMessage +
        QString::fromUtf8("；已保留筛选条件，如记录未显示可调整条件或翻页查看。"));
}

void MainWindow::changeReaderState(bool paused) {
    ReaderRecord reader;
    if (!selectedReader(reader))
        return;
    const auto result = m_readers.setPaused(reader.id, paused);
    if (result.success) {
        reload();
        for (int r = 0; r < ui->table->rowCount(); ++r)
            if (ui->table->item(r, 0)->text() == reader.readerNo) {
                ui->table->selectRow(r);
                break;
            }
    }
    ui->statusLabel->setText(result.message);
}

void MainWindow::closeReader() {
    ReaderRecord reader;
    if (!selectedReader(reader))
        return;
    if (QMessageBox::question(
            this, QString::fromUtf8("确认注销读者"),
            QString::fromUtf8(
                "注销 %1（%2）并停用其登录账号？历史记录保留，当前版本不提供恢复注销。")
                .arg(reader.name, reader.readerNo)) != QMessageBox::Yes)
        return;
    Session verified = m_session;
    if (!AuditUi::confirm(verified, "reader.close", QString::number(reader.id), this))
        return;
    const auto result = ReaderService(verified).closeReader(reader.id);
    if (result.success)
        reload();
    ui->statusLabel->setText(result.message);
}

void MainWindow::borrowBook() {
    if (!m_session.isAdmin())
        return;
    LoanDialog dialog(m_session, this);
    if (dialog.exec() == QDialog::Accepted) {
        reload();
        ui->statusLabel->setText(
            dialog.savedMessage +
            QString::fromUtf8("；已保留筛选条件，如记录未显示可调整条件或翻页查看。"));
    }
}

void MainWindow::returnBook() {
    if (!m_session.isAdmin() || !ui->navigation->currentItem() ||
        ui->navigation->currentItem()->data(Qt::UserRole).toString() != "loans")
        return;
    int row = ui->table->currentRow();
    if (row < 0 || !ui->table->item(row, 0))
        return;
    const qint64 id = ui->table->item(row, 0)->text().toLongLong();
    if (QMessageBox::question(this, QString::fromUtf8("确认归还"),
                              QString::fromUtf8("确认已收到《%1》（条码 %2）并办理归还？")
                                  .arg(ui->table->item(row, 2)->text(),
                                       ui->table->item(row, 3)->text())) != QMessageBox::Yes)
        return;
    LoanService service(m_session);
    const auto result = service.returnLoan(id);
    if (result.success)
        reload();
    ui->statusLabel->setText(result.message);
}

void MainWindow::renewBook() {
    const int row = ui->table->currentRow();
    if (row < 0 || !ui->table->item(row, 0))
        return;
    if (QMessageBox::question(
            this, QString::fromUtf8("确认续借"),
            QString::fromUtf8("确认续借《%1》（借阅编号%2）？系统会检查超期、次数和预约情况。")
                .arg(ui->table->item(row, m_session.isAdmin() ? 2 : 1)->text(),
                     ui->table->item(row, 0)->text())) != QMessageBox::Yes)
        return;
    CirculationService service(m_session);
    const auto result = service.renew(ui->table->item(row, 0)->text().toLongLong());
    reload();
    ui->statusLabel->setText(result.message);
}

void MainWindow::reserveBook() {
    if (m_session.isAdmin())
        return;
    const int row = ui->table->currentRow();
    if (row < 0 || !ui->table->item(row, 0))
        return;
    if (QMessageBox::question(this, QString::fromUtf8("确认预约"),
                              QString::fromUtf8("预约《%1》？轮到你后请在 3 天内联系管理员取书。")
                                  .arg(ui->table->item(row, 1)->text())) != QMessageBox::Yes)
        return;
    CirculationService service(m_session);
    const auto result = service.reserve(ui->table->item(row, 0)->text());
    reload();
    ui->statusLabel->setText(result.message);
}

void MainWindow::cancelReservation() {
    const int row = ui->table->currentRow();
    if (row < 0 || !ui->table->item(row, 0))
        return;
    if (QMessageBox::question(
            this, QString::fromUtf8("确认取消预约"),
            QString::fromUtf8("确认取消《%1》的预约（编号%2）？取消后会退出原来的排队位置。")
                .arg(ui->table->item(row, m_session.isAdmin() ? 2 : 1)->text(),
                     ui->table->item(row, 0)->text())) != QMessageBox::Yes)
        return;
    CirculationService service(m_session);
    const auto result = service.cancel(ui->table->item(row, 0)->text().toLongLong());
    reload();
    ui->statusLabel->setText(result.message);
}

void MainWindow::pickupReservation() {
    if (!m_session.isAdmin())
        return;
    const int row = ui->table->currentRow();
    if (row < 0 || !ui->table->item(row, 6))
        return;
    const auto id = ui->table->item(row, 0)->text().toLongLong();
    LoanDialog dialog(m_session, this, id, ui->table->item(row, 6)->text());
    if (dialog.exec() == QDialog::Accepted) {
        reload();
        ui->statusLabel->setText(
            dialog.savedMessage +
            QString::fromUtf8("；已保留筛选条件，如记录未显示可调整条件或翻页查看。"));
    } else
        reload();
}

void MainWindow::changePassword() {
    PasswordDialog dialog(m_session, this);
    if (dialog.exec() == QDialog::Accepted)
        emit logoutRequested();
}

void MainWindow::editCategory(bool create) {
    if (!m_session.isAdmin())
        return;
    qint64 id = 0;
    QString name;
    if (!create) {
        const int row = ui->table->currentRow();
        if (row < 0 || !ui->table->item(row, 0))
            return;
        id = ui->table->item(row, 0)->text().toLongLong();
        name = ui->table->item(row, 1)->text();
    }
    CategoryDialog dialog(m_session, id, name, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    reload();
    for (int r = 0; r < ui->table->rowCount(); ++r)
        if (ui->table->item(r, 0)->text().toLongLong() == dialog.savedId) {
            ui->table->selectRow(r);
            break;
        }
    ui->statusLabel->setText(
        dialog.savedMessage +
        QString::fromUtf8("；已保留筛选条件，如记录未显示可调整条件或翻页查看。"));
}

void MainWindow::deleteCategory() {
    if (!m_session.isAdmin())
        return;
    const int row = ui->table->currentRow();
    if (row < 0 || !ui->table->item(row, 0))
        return;
    const auto id = ui->table->item(row, 0)->text().toLongLong();
    if (QMessageBox::question(
            this, QString::fromUtf8("确认删除分类"),
            QString::fromUtf8("删除分类「%1」？仅未被任何图书使用的分类可以删除。")
                .arg(ui->table->item(row, 1)->text())) != QMessageBox::Yes)
        return;
    CategoryService service(m_session);
    const auto result = service.remove(id);
    reload();
    ui->statusLabel->setText(result.message);
}
