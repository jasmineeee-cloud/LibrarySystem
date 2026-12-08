#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QPushButton>
#include <QLabel>
#include <QCheckBox>
#include <QLineEdit>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QDateEdit>
#include <QComboBox>

void MainWindow::configureReports(){
    const QString resource=ui->navigation->currentItem()?ui->navigation->currentItem()->data(Qt::UserRole).toString():QString();
    const bool statistics=resource=="statistics";const bool history=resource=="loanhistory"||resource=="overdue"||resource=="reservationhistory";
    QSignalBlocker block(m_reportStatus),blockKind(m_statisticsKind),blockDates(m_reportDates);
    m_reportReader->clear();m_reportBook->clear();m_reportDates->setChecked(false);m_reportFrom->setDate(QDate::currentDate().addDays(-30));m_reportTo->setDate(QDate::currentDate());m_statisticsKind->setCurrentIndex(0);
    m_reportReaderLabel->setVisible(history);m_reportReader->setVisible(history);m_reportBookLabel->setVisible(history);m_reportBook->setVisible(history);m_statisticsLabel->setVisible(statistics);m_statisticsKind->setVisible(statistics);
    m_reportStatus->clear();m_reportStatus->addItem(QString::fromUtf8("全部状态"),"all");
    if(resource=="reservationhistory"){m_reportStatus->addItem(QString::fromUtf8("排队中"),"waiting");m_reportStatus->addItem(QString::fromUtf8("待取书"),"notified");m_reportStatus->addItem(QString::fromUtf8("已完成"),"fulfilled");m_reportStatus->addItem(QString::fromUtf8("已取消"),"cancelled");m_reportStatus->addItem(QString::fromUtf8("已过期"),"expired");}
    else {m_reportStatus->addItem(QString::fromUtf8("借阅中（含超期）"),"current");m_reportStatus->addItem(QString::fromUtf8("已归还"),"returned");m_reportStatus->addItem(QString::fromUtf8("超期未还"),"overdue");}
    m_reportStatusLabel->setVisible(resource=="loanhistory"||resource=="reservationhistory");m_reportStatus->setVisible(resource=="loanhistory"||resource=="reservationhistory");
    m_reportBook->setPlaceholderText(resource=="reservationhistory"?QString::fromUtf8("图书编号、书名或作者"):QString::fromUtf8("图书编号、书名、作者或册条码"));
    updateReportDates();
}

void MainWindow::updateReportDates(){
    const QString resource=ui->navigation->currentItem()?ui->navigation->currentItem()->data(Qt::UserRole).toString():QString();
    const QString kind=m_statisticsKind->currentData().toString();const bool enabled=resource!="statistics"||kind=="stats_popular"||kind=="stats_monthly";
    if(!enabled){QSignalBlocker block(m_reportDates);m_reportDates->setChecked(false);}
    m_reportDates->setEnabled(enabled);m_reportFrom->setEnabled(enabled&&m_reportDates->isChecked());m_reportTo->setEnabled(enabled&&m_reportDates->isChecked());
    m_reportDates->setText(!enabled?QString::fromUtf8("当前统计不按日期"):resource=="reservationhistory"?QString::fromUtf8("限定预约日期"):resource=="statistics"&&kind=="stats_monthly"?QString::fromUtf8("限定发生日期"):QString::fromUtf8("限定借出日期"));
}

ReportFilter MainWindow::reportFilter() const{
    ReportFilter filter;const auto resource=ui->navigation->currentItem()->data(Qt::UserRole).toString();
    if(resource!="statistics"){filter.readerKeyword=m_reportReader->text();filter.bookKeyword=m_reportBook->text();if(resource!="overdue")filter.status=m_reportStatus->currentData().toString();}
    if(m_reportDates->isEnabled()&&m_reportDates->isChecked()){filter.from=m_reportFrom->date();filter.to=m_reportTo->date();}
    return filter;
}
