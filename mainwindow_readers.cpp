#include "mainwindow.h"
#include "auditui.h"
#include "ui_mainwindow.h"
#include <QPushButton>
#include <QLabel>
#include <QCheckBox>
#include <QLineEdit>
#include <QMessageBox>
#include "readerdialog.h"

bool MainWindow::selectedReader(ReaderRecord &reader){
    const int row=ui->table->currentRow();if(row<0||!ui->table->item(row,0)){ui->statusLabel->setText(QString::fromUtf8("请先选中一行读者。"));return false;}
    QString error;if(!m_readers.findReader(ui->table->item(row,0)->text(),reader,error)){ui->statusLabel->setText(error);return false;}return true;
}

void MainWindow::editReader(bool create){
    if(!m_session.isAdmin())return;
    ReaderRecord reader;if(!create&&!selectedReader(reader))return;
    ReaderDialog dialog(m_session,reader,this);if(dialog.exec()!=QDialog::Accepted)return;
    m_focusKey=dialog.savedNumber;reload();for(int r=0;r<ui->table->rowCount();++r)if(ui->table->item(r,0)->text()==dialog.savedNumber){ui->table->selectRow(r);ui->table->scrollToItem(ui->table->item(r,0));break;}ui->statusLabel->setText(dialog.savedMessage+QString::fromUtf8("；已保留筛选条件，如记录未显示可调整条件或翻页查看。"));
}

void MainWindow::changeReaderState(bool paused){
    ReaderRecord reader;if(!selectedReader(reader))return;
    const auto result=m_readers.setPaused(reader.id,paused);if(result.success){reload();for(int r=0;r<ui->table->rowCount();++r)if(ui->table->item(r,0)->text()==reader.readerNo){ui->table->selectRow(r);break;}}ui->statusLabel->setText(result.message);
}

void MainWindow::closeReader(){
    ReaderRecord reader;if(!selectedReader(reader))return;
    if(QMessageBox::question(this,QString::fromUtf8("确认注销读者"),QString::fromUtf8("注销 %1（%2）并停用其登录账号？历史记录保留，当前版本不提供恢复注销。").arg(reader.name,reader.readerNo))!=QMessageBox::Yes)return;
    Session verified=m_session;if(!AuditUi::confirm(verified,"reader.close",QString::number(reader.id),this))return;const auto result=ReaderService(verified).closeReader(reader.id);if(result.success)reload();ui->statusLabel->setText(result.message);
}
