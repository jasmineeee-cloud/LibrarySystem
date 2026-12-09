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
#include <QFutureWatcher>
#include <QEventLoop>
#include <QProgressDialog>
#include <QtConcurrent/QtConcurrentRun>
#include "revisionui.h"
#include "../analytics/reportexport.h"
#include <QDialog>
#include <QVBoxLayout>
#include <QFileDialog>
#include <QPrinter>
#include <QPrintPreviewDialog>
#include <QFileInfo>
#include <QDir>
#include <QPlainTextEdit>

void MainWindow::configureReports() {
    const QString resource = ui->navigation->currentItem()
                                 ? ui->navigation->currentItem()->data(Qt::UserRole).toString()
                                 : QString();
    const bool statistics = resource == "statistics";
    const bool history =
        resource == "loanhistory" || resource == "overdue" || resource == "reservationhistory";
    QSignalBlocker block(m_reportStatus), blockKind(m_statisticsKind), blockDates(m_reportDates);
    m_reportReader->clear();
    m_reportBook->clear();
    m_reportDates->setChecked(false);
    m_reportFrom->setDate(QDate::currentDate().addDays(-30));
    m_reportTo->setDate(QDate::currentDate());
    m_statisticsKind->setCurrentIndex(0);
    m_reportReaderLabel->setVisible(history);
    m_reportReader->setVisible(history);
    m_reportBookLabel->setVisible(history);
    m_reportBook->setVisible(history);
    m_statisticsLabel->setVisible(statistics);
    m_statisticsKind->setVisible(statistics);
    m_reportStatus->clear();
    m_reportStatus->addItem(QString::fromUtf8("全部状态"), "all");
    if (resource == "reservationhistory") {
        m_reportStatus->addItem(QString::fromUtf8("排队中"), "waiting");
        m_reportStatus->addItem(QString::fromUtf8("待取书"), "notified");
        m_reportStatus->addItem(QString::fromUtf8("已完成"), "fulfilled");
        m_reportStatus->addItem(QString::fromUtf8("已取消"), "cancelled");
        m_reportStatus->addItem(QString::fromUtf8("已过期"), "expired");
    } else {
        m_reportStatus->addItem(QString::fromUtf8("借阅中（含超期）"), "current");
        m_reportStatus->addItem(QString::fromUtf8("已归还"), "returned");
        m_reportStatus->addItem(QString::fromUtf8("超期未还"), "overdue");
    }
    m_reportStatusLabel->setVisible(resource == "loanhistory" || resource == "reservationhistory");
    m_reportStatus->setVisible(resource == "loanhistory" || resource == "reservationhistory");
    m_reportBook->setPlaceholderText(resource == "reservationhistory"
                                         ? QString::fromUtf8("图书编号、书名或作者")
                                         : QString::fromUtf8("图书编号、书名、作者或册条码"));
    updateReportDates();
}

void MainWindow::updateReportDates() {
    const QString resource = ui->navigation->currentItem()
                                 ? ui->navigation->currentItem()->data(Qt::UserRole).toString()
                                 : QString();
    const QString kind = m_statisticsKind->currentData().toString();
    const bool enabled =
        resource != "statistics" || kind == "stats_popular" || kind == "stats_monthly";
    if (!enabled) {
        QSignalBlocker block(m_reportDates);
        m_reportDates->setChecked(false);
    }
    m_reportDates->setEnabled(enabled);
    m_reportFrom->setEnabled(enabled && m_reportDates->isChecked());
    m_reportTo->setEnabled(enabled && m_reportDates->isChecked());
    m_reportDates->setText(!enabled ? QString::fromUtf8("当前统计不按日期")
                           : resource == "reservationhistory" ? QString::fromUtf8("限定预约日期")
                           : resource == "statistics" && kind == "stats_monthly"
                               ? QString::fromUtf8("限定发生日期")
                               : QString::fromUtf8("限定借出日期"));
}

ReportFilter MainWindow::reportFilter() const {
    ReportFilter filter;
    const auto resource = ui->navigation->currentItem()->data(Qt::UserRole).toString();
    if (resource != "statistics") {
        filter.readerKeyword = m_reportReader->text();
        filter.bookKeyword = m_reportBook->text();
        if (resource != "overdue")
            filter.status = m_reportStatus->currentData().toString();
    }
    if (m_reportDates->isEnabled() && m_reportDates->isChecked()) {
        filter.from = m_reportFrom->date();
        filter.to = m_reportTo->date();
    }
    return filter;
}

void MainWindow::exportReport() {
    auto *item = ui->navigation->currentItem();
    if (!item)
        return;
    const auto key = item->data(Qt::UserRole).toString();
    const QStringList supported = {
        "catalog",   "readers", "loans", "myloans", "loanhistory", "overdue", "reservationhistory",
        "statistics"};
    if (!supported.contains(key) || (key == "catalog" && m_revision->advancedActive())) {
        QMessageBox::information(this, "报表导出",
                                 "此页面或高级查询暂不支持导出，请清除高级条件后使用普通检索。");
        return;
    }
    QDialog options(this);
    options.setWindowTitle("导出与打印");
    options.setObjectName("exportOptionsDialog");
    auto *layout = new QVBoxLayout(&options);
    auto *note = new QLabel(
        "按当前填写的筛选条件重新查询并检查权限。全部结果单次最多5000条，超过时不会截断导出。CSV为UTF-8，前5行为报表说明，第7行为表头。");
    note->setWordWrap(true);
    layout->addWidget(note);
    auto *scope = new QComboBox;
    scope->setObjectName("exportScopeCombo");
    scope->addItems({"当前页", "全部符合条件的记录"});
    layout->addWidget(scope);
    auto *format = new QComboBox;
    format->setObjectName("exportFormatCombo");
    format->addItems({"CSV文件", "PDF文件", "打印预览"});
    layout->addWidget(format);
    auto *go = new QPushButton("继续"), *cancel = new QPushButton("取消");
    layout->addWidget(go);
    layout->addWidget(cancel);
    connect(go, &QPushButton::clicked, &options, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, &options, &QDialog::reject);
    if (options.exec() != QDialog::Accepted)
        return;
    const bool wasPaged = m_pager->isVisible();
    reload();
    const bool report = key == "statistics" || key == "loanhistory" || key == "overdue" ||
                        key == "reservationhistory";
    const auto filter = reportFilter();
    const auto resource = key == "statistics" ? m_statisticsKind->currentData().toString() : key;
    const auto page = (scope->currentIndex() == 0 && wasPaged)
                          ? PageRequest{m_pageIndex, m_pageSize->currentData().toInt()}
                          : PageRequest{};
    const auto session = m_session;
    const auto keyword = ui->searchEdit->text();
    const bool archived = key == "catalog" && session.isAdmin() && m_archived->isChecked(),
               closed = key == "readers" && m_closedReaders->isChecked();
    QFutureWatcher<TableData> watcher;
    QEventLoop loop;
    QProgressDialog progress("正在后台查询导出数据…", QString(), 0, 0, this);
    progress.setWindowModality(Qt::ApplicationModal);
    connect(&watcher, &QFutureWatcher<TableData>::finished, &loop, &QEventLoop::quit);
    watcher.setFuture(QtConcurrent::run([=]() {
        DataService service(session);
        return service.exportData(resource, keyword, archived, closed, filter, page);
    }));
    progress.show();
    if (!watcher.isFinished())
        loop.exec();
    progress.close();
    const auto data = watcher.result();
    if (!data.success || data.rows.isEmpty()) {
        QMessageBox::warning(this, "未生成报表",
                             data.success ? QString("没有符合条件的记录。") : data.error);
        return;
    }
    const QString conditions =
        QString(
            "关键词：%1；读者：%2；图书：%3；状态：%4；日期：%5 至 %6；包含注销图书：%7；包含注销读者：%8。%9")
            .arg(ui->searchEdit->text(), filter.readerKeyword, filter.bookKeyword, filter.status,
                 filter.from.isValid() ? filter.from.toString(Qt::ISODate) : "不限",
                 filter.to.isValid() ? filter.to.toString(Qt::ISODate) : "不限",
                 (key == "catalog" && m_session.isAdmin() && m_archived->isChecked()) ? "是" : "否",
                 (key == "readers" && m_closedReaders->isChecked()) ? "是" : "否",
                 ui->pageDescription->text());
    const QString range =
        scope->currentIndex() == 0
            ? (page.size ? QString("当前第%1页，每页%2条").arg(m_pageIndex + 1).arg(page.size)
                         : "当前页面（未分页）")
            : "全部符合条件的记录";
    const QString title =
        item->text() + (key == "statistics" ? " / " + m_statisticsKind->currentText() : QString());
    if (format->currentIndex() == 2) {
        QPrinter printer(QPrinter::HighResolution);
        printer.setPageSize(QPageSize(data.headers.size() > 8 ? QPageSize::A3 : QPageSize::A4));
        printer.setPageOrientation(QPageLayout::Landscape);
        QPrintPreviewDialog preview(&printer, this);
        preview.setWindowTitle("报表打印预览");
        connect(&preview, &QPrintPreviewDialog::paintRequested, this,
                [&](QPrinter *p) { ReportExport::print(p, data, title, conditions, range); });
        preview.exec();
        return;
    }
    const bool pdf = format->currentIndex() == 1;
    QDir().mkpath("D:/LibraryExports");
    auto path = QFileDialog::getSaveFileName(this, "保存报表",
                                             pdf ? "D:/LibraryExports/图书馆报表.pdf"
                                                 : "D:/LibraryExports/图书馆报表.csv",
                                             pdf ? "PDF (*.pdf)" : "CSV (*.csv)");
    if (path.isEmpty())
        return;
    if (!path.endsWith(pdf ? ".pdf" : ".csv", Qt::CaseInsensitive)) {
        path += pdf ? ".pdf" : ".csv";
        if (QFileInfo::exists(path) &&
            QMessageBox::question(
                this, "确认覆盖文件", "补齐扩展名后的文件已存在：\n" + path + "\n确认覆盖？",
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;
    }
    QString error;
    bool ok = pdf ? ReportExport::savePdf(path, data, title, conditions, range, error)
                  : ReportExport::saveCsv(path, data, title, conditions, range, error);
    if (ok)
        ui->statusLabel->setText(QString("已导出%1条记录：%2").arg(data.rows.size()).arg(path));
    else
        QMessageBox::warning(this, "保存失败", error);
}

void MainWindow::showDetails() {
    const int row = ui->table->currentRow();
    if (row < 0 || !ui->table->item(row, 0))
        return;
    const auto *current = ui->navigation->currentItem();
    if (!current)
        return;
    const auto key = current->data(Qt::UserRole).toString();
    if (key == "announcements" || key == "messages") {
        auto *read = findChild<QPushButton *>("readNoticeButton");
        if (read && read->isEnabled())
            read->click();
        return;
    }
    QStringList fields;
    for (int c = 0; c < ui->table->columnCount(); ++c) {
        if (ui->table->isColumnHidden(c))
            continue;
        const auto *header = ui->table->horizontalHeaderItem(c), *cell = ui->table->item(row, c);
        fields << QString("%1\n%2").arg(header ? header->text() : QString::number(c + 1),
                                        cell ? cell->text() : QString("—"));
    }
    QDialog dialog(this);
    dialog.setObjectName("recordDetailsDialog");
    dialog.setWindowTitle(current->text() + " · 记录详情");
    dialog.resize(700, 620);
    auto *layout = new QVBoxLayout(&dialog);
    auto *text = new QPlainTextEdit;
    text->setObjectName("recordDetailsText");
    text->setReadOnly(true);
    text->setPlainText(fields.join("\n\n"));
    layout->addWidget(text);
    auto *close = new QPushButton("关闭");
    layout->addWidget(close);
    connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}
