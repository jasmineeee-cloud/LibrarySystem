#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QPushButton>
#include <QLabel>
#include <QCheckBox>
#include <QLineEdit>
#include <QMessageBox>
#include "managementdialogs.h"
#include "categoryservice.h"

void MainWindow::changePassword(){
    PasswordDialog dialog(m_session,this);if(dialog.exec()==QDialog::Accepted)emit logoutRequested();
}

void MainWindow::editCategory(bool create){
    if(!m_session.isAdmin())return;
    qint64 id=0;QString name;if(!create){const int row=ui->table->currentRow();if(row<0||!ui->table->item(row,0))return;id=ui->table->item(row,0)->text().toLongLong();name=ui->table->item(row,1)->text();}
    CategoryDialog dialog(m_session,id,name,this);if(dialog.exec()!=QDialog::Accepted)return;reload();for(int r=0;r<ui->table->rowCount();++r)if(ui->table->item(r,0)->text().toLongLong()==dialog.savedId){ui->table->selectRow(r);break;}ui->statusLabel->setText(dialog.savedMessage+QString::fromUtf8("；已保留筛选条件，如记录未显示可调整条件或翻页查看。"));
}

void MainWindow::deleteCategory(){
    if(!m_session.isAdmin())return;
    const int row=ui->table->currentRow();if(row<0||!ui->table->item(row,0))return;const auto id=ui->table->item(row,0)->text().toLongLong();
    if(QMessageBox::question(this,QString::fromUtf8("确认删除分类"),QString::fromUtf8("删除分类「%1」？仅未被任何图书使用的分类可以删除。").arg(ui->table->item(row,1)->text()))!=QMessageBox::Yes)return;
    CategoryService service(m_session);const auto result=service.remove(id);reload();ui->statusLabel->setText(result.message);
}
