#include "mainwindow.h"
#include "auditui.h"
#include "ui_mainwindow.h"
#include <QPushButton>
#include <QLabel>
#include <QCheckBox>
#include <QLineEdit>
#include <QMessageBox>
#include "bookdialogs.h"

bool MainWindow::selectedBook(BookRecord &book){
    const int row=ui->table->currentRow();if(row<0||!ui->table->item(row,0)){ui->statusLabel->setText(QString::fromUtf8("请先选中一行图书。"));return false;}
    QString error;if(!m_books.findBook(ui->table->item(row,0)->text(),book,error)){ui->statusLabel->setText(error);return false;}return true;
}

void MainWindow::editBook(bool create){
    if(!m_session.isAdmin())return;
    BookRecord book;
    if(!create&&!selectedBook(book))return;
    BookDialog dialog(m_books,book,this);if(dialog.exec()!=QDialog::Accepted)return;
    const auto code=dialog.findChild<QLineEdit*>("catalogNoEdit")->text().trimmed();m_focusKey=code;reload();
    for(int r=0;r<ui->table->rowCount();++r)if(ui->table->item(r,0)->text()==code){ui->table->selectRow(r);ui->table->scrollToItem(ui->table->item(r,0));break;}
    ui->statusLabel->setText(dialog.savedMessage+QString::fromUtf8("；已保留筛选条件，如记录未显示可调整条件或翻页查看。"));
}

void MainWindow::manageCopies(){BookRecord book;if(!selectedBook(book))return;CopiesDialog dialog(m_books,book,this);dialog.exec();reload();}

void MainWindow::withdrawBook(){
    BookRecord book;if(!selectedBook(book))return;
    if(QMessageBox::question(this,QString::fromUtf8("确认注销图书"),QString::fromUtf8("注销《%1》及其实体册？注销后不再向读者显示，资料与借阅历史保留。").arg(book.title))!=QMessageBox::Yes)return;
    Session verified=m_session;if(!AuditUi::confirm(verified,"book.withdraw",QString::number(book.id),this))return;const auto result=BookService(verified).withdrawBook(book.id);if(result.success)reload();ui->statusLabel->setText(result.message);
}
