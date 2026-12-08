#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QPushButton>
#include <QLabel>
#include <QCheckBox>
#include <QLineEdit>
#include <QMessageBox>
#include "loandialog.h"
#include "loanservice.h"
#include "circulationservice.h"

void MainWindow::borrowBook(){
    if(!m_session.isAdmin())return;
    LoanDialog dialog(m_session,this);if(dialog.exec()==QDialog::Accepted){reload();ui->statusLabel->setText(dialog.savedMessage+QString::fromUtf8("；已保留筛选条件，如记录未显示可调整条件或翻页查看。"));}
}

void MainWindow::returnBook(){
    if(!m_session.isAdmin()||!ui->navigation->currentItem()||ui->navigation->currentItem()->data(Qt::UserRole).toString()!="loans")return;
    int row=ui->table->currentRow();if(row<0||!ui->table->item(row,0))return;
    const qint64 id=ui->table->item(row,0)->text().toLongLong();
    if(QMessageBox::question(this,QString::fromUtf8("确认归还"),QString::fromUtf8("确认已收到《%1》（条码 %2）并办理归还？").arg(ui->table->item(row,2)->text(),ui->table->item(row,3)->text()))!=QMessageBox::Yes)return;
    LoanService service(m_session);const auto result=service.returnLoan(id);if(result.success)reload();ui->statusLabel->setText(result.message);
}

void MainWindow::renewBook(){
    const int row=ui->table->currentRow();if(row<0||!ui->table->item(row,0))return;
    if(QMessageBox::question(this,QString::fromUtf8("确认续借"),QString::fromUtf8("确认续借《%1》（借阅编号%2）？系统会检查超期、次数和预约情况。").arg(ui->table->item(row,m_session.isAdmin()?2:1)->text(),ui->table->item(row,0)->text()))!=QMessageBox::Yes)return;
    CirculationService service(m_session);const auto result=service.renew(ui->table->item(row,0)->text().toLongLong());reload();ui->statusLabel->setText(result.message);
}

void MainWindow::reserveBook(){
    if(m_session.isAdmin())return;
    const int row=ui->table->currentRow();if(row<0||!ui->table->item(row,0))return;
    if(QMessageBox::question(this,QString::fromUtf8("确认预约"),QString::fromUtf8("预约《%1》？轮到你后请在 3 天内联系管理员取书。").arg(ui->table->item(row,1)->text()))!=QMessageBox::Yes)return;
    CirculationService service(m_session);const auto result=service.reserve(ui->table->item(row,0)->text());reload();ui->statusLabel->setText(result.message);
}

void MainWindow::cancelReservation(){
    const int row=ui->table->currentRow();if(row<0||!ui->table->item(row,0))return;
    if(QMessageBox::question(this,QString::fromUtf8("确认取消预约"),QString::fromUtf8("确认取消《%1》的预约（编号%2）？取消后会退出原来的排队位置。").arg(ui->table->item(row,m_session.isAdmin()?2:1)->text(),ui->table->item(row,0)->text()))!=QMessageBox::Yes)return;
    CirculationService service(m_session);const auto result=service.cancel(ui->table->item(row,0)->text().toLongLong());reload();ui->statusLabel->setText(result.message);
}

void MainWindow::pickupReservation(){
    if(!m_session.isAdmin())return;
    const int row=ui->table->currentRow();if(row<0||!ui->table->item(row,6))return;
    const auto id=ui->table->item(row,0)->text().toLongLong();LoanDialog dialog(m_session,this,id,ui->table->item(row,6)->text());if(dialog.exec()==QDialog::Accepted){reload();ui->statusLabel->setText(dialog.savedMessage+QString::fromUtf8("；已保留筛选条件，如记录未显示可调整条件或翻页查看。"));}else reload();
}
