#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QPushButton>
#include <QLabel>
#include <QCheckBox>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QVBoxLayout>
#include <QDialog>

void MainWindow::showDetails(){
    const int row=ui->table->currentRow();if(row<0||!ui->table->item(row,0))return;
    const auto *current=ui->navigation->currentItem();if(!current)return;
    const auto key=current->data(Qt::UserRole).toString();
    if(key=="announcements"||key=="messages"){
        auto *read=findChild<QPushButton*>("readNoticeButton");if(read&&read->isEnabled())read->click();return;
    }
    QStringList fields;
    for(int c=0;c<ui->table->columnCount();++c){
        if(ui->table->isColumnHidden(c))continue;
        const auto *header=ui->table->horizontalHeaderItem(c),*cell=ui->table->item(row,c);
        fields<<QString("%1\n%2").arg(header?header->text():QString::number(c+1),cell?cell->text():QString("¡ª"));
    }
    QDialog dialog(this);dialog.setObjectName("recordDetailsDialog");dialog.setWindowTitle(current->text()+" ¡¤ ¼ÇÂ¼ÏêÇé");dialog.resize(700,620);
    auto *layout=new QVBoxLayout(&dialog);auto *text=new QPlainTextEdit;text->setObjectName("recordDetailsText");text->setReadOnly(true);text->setPlainText(fields.join("\n\n"));layout->addWidget(text);
    auto *close=new QPushButton("¹Ø±Õ");layout->addWidget(close);connect(close,&QPushButton::clicked,&dialog,&QDialog::accept);dialog.exec();
}
