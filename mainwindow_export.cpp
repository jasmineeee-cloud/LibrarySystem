#include "mainwindow.h"
#include <QFutureWatcher>
#include <QEventLoop>
#include <QProgressDialog>
#include <QtConcurrent/QtConcurrentRun>
#include "ui_mainwindow.h"
#include "revisionui.h"
#include "reportexport.h"
#include <QDialog>
#include <QVBoxLayout>
#include <QComboBox>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QFileDialog>
#include <QMessageBox>
#include <QPrinter>
#include <QPrintPreviewDialog>
#include <QFileInfo>
#include <QDir>

void MainWindow::exportReport(){
 auto *item=ui->navigation->currentItem();if(!item)return;
 const auto key=item->data(Qt::UserRole).toString();
 const QStringList supported={"catalog","readers","loans","myloans","loanhistory","overdue","reservationhistory","statistics"};
 if(!supported.contains(key)||(key=="catalog"&&m_revision->advancedActive())){QMessageBox::information(this,"报表导出","此页面或高级查询暂不支持导出，请清除高级条件后使用普通检索。");return;}
 QDialog options(this);options.setWindowTitle("导出与打印");options.setObjectName("exportOptionsDialog");auto *layout=new QVBoxLayout(&options);
 auto *note=new QLabel("按当前填写的筛选条件重新查询并检查权限。全部结果单次最多5000条，超过时不会截断导出。CSV为UTF-8，前5行为报表说明，第7行为表头。");note->setWordWrap(true);layout->addWidget(note);
 auto *scope=new QComboBox;scope->setObjectName("exportScopeCombo");scope->addItems({"当前页","全部符合条件的记录"});layout->addWidget(scope);
 auto *format=new QComboBox;format->setObjectName("exportFormatCombo");format->addItems({"CSV文件","PDF文件","打印预览"});layout->addWidget(format);
 auto *go=new QPushButton("继续"),*cancel=new QPushButton("取消");layout->addWidget(go);layout->addWidget(cancel);
 connect(go,&QPushButton::clicked,&options,&QDialog::accept);connect(cancel,&QPushButton::clicked,&options,&QDialog::reject);
 if(options.exec()!=QDialog::Accepted)return;
 const bool wasPaged=m_pager->isVisible();
 reload();
 const bool report=key=="statistics"||key=="loanhistory"||key=="overdue"||key=="reservationhistory";
 const auto filter=reportFilter();const auto resource=key=="statistics"?m_statisticsKind->currentData().toString():key;
 const auto page=(scope->currentIndex()==0&&wasPaged)?PageRequest{m_pageIndex,m_pageSize->currentData().toInt()}:PageRequest{};
 const auto session=m_session;const auto keyword=ui->searchEdit->text();const bool archived=key=="catalog"&&session.isAdmin()&&m_archived->isChecked(),closed=key=="readers"&&m_closedReaders->isChecked();
 QFutureWatcher<TableData> watcher;QEventLoop loop;QProgressDialog progress("正在后台查询导出数据…",QString(),0,0,this);progress.setWindowModality(Qt::ApplicationModal);connect(&watcher,&QFutureWatcher<TableData>::finished,&loop,&QEventLoop::quit);watcher.setFuture(QtConcurrent::run([=](){DataService service(session);return service.exportData(resource,keyword,archived,closed,filter,page);}));progress.show();if(!watcher.isFinished())loop.exec();progress.close();const auto data=watcher.result();
 if(!data.success||data.rows.isEmpty()){QMessageBox::warning(this,"未生成报表",data.success?QString("没有符合条件的记录。"):data.error);return;}
 const QString conditions=QString("关键词：%1；读者：%2；图书：%3；状态：%4；日期：%5 至 %6；包含注销图书：%7；包含注销读者：%8。%9")
  .arg(ui->searchEdit->text(),filter.readerKeyword,filter.bookKeyword,filter.status,filter.from.isValid()?filter.from.toString(Qt::ISODate):"不限",filter.to.isValid()?filter.to.toString(Qt::ISODate):"不限",(key=="catalog"&&m_session.isAdmin()&&m_archived->isChecked())?"是":"否",(key=="readers"&&m_closedReaders->isChecked())?"是":"否",ui->pageDescription->text());
 const QString range=scope->currentIndex()==0?(page.size?QString("当前第%1页，每页%2条").arg(m_pageIndex+1).arg(page.size):"当前页面（未分页）"):"全部符合条件的记录";
 const QString title=item->text()+(key=="statistics"?" / "+m_statisticsKind->currentText():QString());
 if(format->currentIndex()==2){QPrinter printer(QPrinter::HighResolution);printer.setPageSize(QPageSize(data.headers.size()>8?QPageSize::A3:QPageSize::A4));printer.setPageOrientation(QPageLayout::Landscape);QPrintPreviewDialog preview(&printer,this);preview.setWindowTitle("报表打印预览");connect(&preview,&QPrintPreviewDialog::paintRequested,this,[&](QPrinter *p){ReportExport::print(p,data,title,conditions,range);});preview.exec();return;}
 const bool pdf=format->currentIndex()==1;
 QDir().mkpath("D:/LibraryExports");
 auto path=QFileDialog::getSaveFileName(this,"保存报表",pdf?"D:/LibraryExports/图书馆报表.pdf":"D:/LibraryExports/图书馆报表.csv",pdf?"PDF (*.pdf)":"CSV (*.csv)");if(path.isEmpty())return;
 if(!path.endsWith(pdf?".pdf":".csv",Qt::CaseInsensitive)){
  path+=pdf?".pdf":".csv";
  if(QFileInfo::exists(path)&&QMessageBox::question(this,"确认覆盖文件","补齐扩展名后的文件已存在：\n"+path+"\n确认覆盖？",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
 }
 QString error;bool ok=pdf?ReportExport::savePdf(path,data,title,conditions,range,error):ReportExport::saveCsv(path,data,title,conditions,range,error);
 if(ok)ui->statusLabel->setText(QString("已导出%1条记录：%2").arg(data.rows.size()).arg(path));else QMessageBox::warning(this,"保存失败",error);
}
