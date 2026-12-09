#include "demanddialog.h"
#include "demandservice.h"
#include "../services/circulationservice.h"
#include "reportexport.h"
#include <QDialog>
#include <QCloseEvent>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTabWidget>
#include <QLineEdit>
#include <QLabel>
#include <QSpinBox>
#include <QPushButton>
#include <QComboBox>
#include <QTableWidget>
#include <QHeaderView>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QMessageBox>
#include <QFileDialog>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

namespace {
class SupplyDialog : public QDialog {
  public:
    SupplyDialog(const Session &s, QWidget *parent, const QString &code)
        : QDialog(parent), session(s) {
        setObjectName("supplyDeskDialog");
        setWindowTitle(s.isAdmin() ? "馆藏供需与采购辅助" : "预约与库存助手");
        resize(1240, 800);
        auto *layout = new QVBoxLayout(this);
        tabs = new QTabWidget;
        layout->addWidget(tabs);
        if (s.isAdmin())
            setupDemand();
        setupQueue(code);
        status = new QLabel;
        status->setWordWrap(true);
        status->setObjectName("supplyDeskStatus");
        layout->addWidget(status);
        auto *close = new QPushButton("关闭");
        layout->addWidget(close);
        controls << close;
        connect(close, &QPushButton::clicked, this, &SupplyDialog::reject);
        if (s.isAdmin())
            loadDemand();
        else if (!code.isEmpty())
            loadQueue();
    }
    void reject() override {
        if (!busy)
            QDialog::reject();
    }
    void closeEvent(QCloseEvent *e) override {
        if (busy)
            e->ignore();
        else
            QDialog::closeEvent(e);
    }
    QString chosenCode;

  private:
    void setBusy(bool value) {
        busy = value;
        tabs->setEnabled(!value);
        for (auto *widget : controls)
            widget->setEnabled(!value);
        updateQueueActions();
    }
    void updateQueueActions() {
        if (!reserveButton)
            return;
        reserveButton->setEnabled(!busy && insight.success && insight.canReserve);
        cancelButton->setEnabled(!busy && insight.success && insight.canCancel);
        alternativeButton->setEnabled(!busy && alternativeTable->currentRow() >= 0 &&
                                      alternativeTable->currentRow() < insight.alternatives.size());
        sourceButton->setEnabled(!busy && insight.success);
    }
    void setupQueue(const QString &code) {
        auto *page = new QWidget;
        auto *layout = new QVBoxLayout(page);
        tabs->addTab(page, "预约与替代图书");
        auto *intro = new QLabel(
            "输入图书编号，查看库存、有效排队与本人位置。估算是附带假设的情景区间，不保证取书时间；不会调整先进先出的预约顺序。过期待取记录需到原预约页面刷新处理。");
        intro->setWordWrap(true);
        layout->addWidget(intro);
        auto *search = new QHBoxLayout;
        catalogCode = new QLineEdit(code);
        catalogCode->setObjectName("supplyCatalogCode");
        catalogCode->setMaxLength(30);
        catalogCode->setPlaceholderText("图书编号，例如 BOOK-0001；在馆藏选中图书后打开可自动带入");
        auto *query = new QPushButton("分析排队与替代书");
        search->addWidget(catalogCode);
        search->addWidget(query);
        layout->addLayout(search);
        controls << catalogCode << query;
        queueSummary = new QLabel;
        queueSummary->setWordWrap(true);
        layout->addWidget(queueSummary);
        queueEstimate = new QLabel;
        queueEstimate->setWordWrap(true);
        layout->addWidget(queueEstimate);
        auto *actions = new QHBoxLayout;
        reserveButton = new QPushButton("预约本书");
        cancelButton = new QPushButton("取消本人预约");
        sourceButton = new QPushButton("到馆藏查看本书");
        for (auto *b : {reserveButton, cancelButton, sourceButton}) {
            actions->addWidget(b);
            controls << b;
        }
        reserveButton->setVisible(!session.isAdmin());
        cancelButton->setVisible(!session.isAdmin());
        layout->addLayout(actions);
        layout->addWidget(new QLabel("同分类或有共同关键词、当前闲置且无排队的替代书（最多10本）"));
        alternativeTable = new QTableWidget;
        alternativeTable->setObjectName("supplyAlternativesTable");
        configure(alternativeTable);
        layout->addWidget(alternativeTable, 1);
        alternativeButton = new QPushButton("到馆藏查看选中替代书");
        layout->addWidget(alternativeButton);
        controls << alternativeButton;
        connect(catalogCode, &QLineEdit::textChanged, this, [this]() {
            insight = QueueInsight{};
            alternativeTable->setRowCount(0);
            queueSummary->clear();
            queueEstimate->clear();
            updateQueueActions();
            if (status)
                status->setText("图书编号已变更，请重新分析。");
        });
        connect(query, &QPushButton::clicked, this, [this]() { loadQueue(); });
        connect(catalogCode, &QLineEdit::returnPressed, this, [this]() {
            if (!busy)
                loadQueue();
        });
        connect(reserveButton, &QPushButton::clicked, this, [this]() { queueOperation(false); });
        connect(cancelButton, &QPushButton::clicked, this, [this]() { queueOperation(true); });
        connect(sourceButton, &QPushButton::clicked, this, [this]() {
            chosenCode = insight.code;
            accept();
        });
        connect(alternativeButton, &QPushButton::clicked, this, [this]() {
            int row = alternativeTable->currentRow();
            if (row >= 0 && row < insight.alternatives.size()) {
                chosenCode = insight.alternatives[row].code;
                accept();
            }
        });
        connect(alternativeTable, &QTableWidget::itemSelectionChanged, this,
                [this]() { updateQueueActions(); });
        updateQueueActions();
    }
    void loadQueue() {
        if (busy)
            return;
        setBusy(true);
        status->setText("正在后台读取队列、周转样本和替代图书…");
        const auto code = catalogCode->text();
        const auto s = session;
        auto *watcher = new QFutureWatcher<QueueInsight>(this);
        connect(watcher, &QFutureWatcher<QueueInsight>::finished, this, [this, watcher]() {
            insight = watcher->result();
            watcher->deleteLater();
            alternativeTable->setRowCount(0);
            setBusy(false);
            if (!insight.success) {
                queueSummary->clear();
                queueEstimate->clear();
                status->setText(insight.error);
                return;
            }
            queueSummary->setText(
                QString(
                    "《%1》 · %2\n流通%3册 / 闲置%4册 / 有效排队%5人 / 超期%6册 / 待刷新过期待取%7条\n%8")
                    .arg(insight.title, insight.code)
                    .arg(insight.circulating)
                    .arg(insight.available)
                    .arg(insight.queue)
                    .arg(insight.overdue)
                    .arg(insight.staleQueue)
                    .arg(insight.state));
            queueEstimate->setText(insight.estimate + "\n" + insight.assumptions + "\n数据快照：" +
                                   insight.snapshot.toString("yyyy-MM-dd HH:mm:ss"));
            alternativeTable->setColumnCount(5);
            alternativeTable->setHorizontalHeaderLabels(
                {"图书编号", "书名", "分类", "闲置册数", "替代理由"});
            alternativeTable->setRowCount(insight.alternatives.size());
            for (int r = 0; r < insight.alternatives.size(); ++r) {
                const auto &b = insight.alternatives[r];
                QStringList values = {b.code, b.title, b.category, QString::number(b.available),
                                      b.reason};
                for (int c = 0; c < values.size(); ++c)
                    alternativeTable->setItem(r, c, new QTableWidgetItem(values[c]));
            }
            alternativeTable->resizeColumnsToContents();
            alternativeTable->setColumnWidth(4, 450);
            alternativeTable->resizeRowsToContents();
            status->setText("分析完成。库存为查询快照；点击预约后会重新验证资格和库存。");
            updateQueueActions();
        });
        watcher->setFuture(QtConcurrent::run([s, code]() { return DemandService(s).queue(code); }));
    }
    void queueOperation(bool cancel) {
        if (busy || !insight.success)
            return;
        if (cancel && QMessageBox::question(this, "取消本人预约",
                                            "确定取消你对这本书的有效预约？") != QMessageBox::Yes)
            return;
        const auto s = session;
        const auto code = insight.code;
        const auto id = insight.reservationId;
        setBusy(true);
        status->setText("正在验证并处理预约…");
        auto *watcher = new QFutureWatcher<CirculationResult>(this);
        connect(watcher, &QFutureWatcher<CirculationResult>::finished, this, [this, watcher]() {
            const auto result = watcher->result();
            watcher->deleteLater();
            setBusy(false);
            if (!result.success) {
                status->setText(result.message);
                return;
            }
            loadQueue();
        });
        watcher->setFuture(QtConcurrent::run([s, code, id, cancel]() {
            CirculationService service(s);
            return cancel ? service.cancel(id) : service.reserve(code);
        }));
    }
    void setupDemand() {
        auto *page = new QWidget;
        auto *layout = new QVBoxLayout(page);
        tabs->addTab(page, "需求与采购草案");
        auto *intro = new QLabel(
            "分析借阅、非取消预约、库存和周转，生成采购/调配建议。未知价格先询价，不当成0元；超期图书先催还。预算仅用于本次草案，不生成订单、不改变库存。默认每新增1册分担2名排队者，周转目标含20%余量。");
        intro->setWordWrap(true);
        layout->addWidget(intro);
        auto *options = new QHBoxLayout;
        windowDays = new QSpinBox;
        windowDays->setRange(7, 365);
        windowDays->setValue(90);
        horizon = new QSpinBox;
        horizon->setRange(7, 180);
        horizon->setValue(30);
        cap = new QSpinBox;
        cap->setRange(1, 100);
        cap->setValue(20);
        budget = new QLineEdit("10000.00");
        budget->setMaxLength(13);
        budget->setObjectName("procurementBudget");
        auto *run = new QPushButton("重新分析 / 预算试算");
        options->addWidget(new QLabel("统计天数"));
        options->addWidget(windowDays);
        options->addWidget(new QLabel("规划天数"));
        options->addWidget(horizon);
        options->addWidget(new QLabel("单书上限"));
        options->addWidget(cap);
        options->addWidget(new QLabel("预算(元)"));
        options->addWidget(budget);
        options->addWidget(run);
        layout->addLayout(options);
        controls << windowDays << horizon << cap << budget << run;
        auto *filters = new QHBoxLayout;
        filter = new QComboBox;
        filter->addItems({"全部馆藏", "有采购缺口", "低流通可调配", "有效排队", "超期需催还"});
        keyword = new QLineEdit;
        keyword->setPlaceholderText("筛选图书编号、书名或分类");
        auto *exportButton = new QPushButton("导出当前筛选CSV");
        filters->addWidget(filter);
        filters->addWidget(keyword);
        filters->addWidget(exportButton);
        layout->addLayout(filters);
        controls << filter << keyword << exportButton;
        demandSummary = new QLabel;
        demandSummary->setWordWrap(true);
        layout->addWidget(demandSummary);
        demandTable = new QTableWidget;
        demandTable->setObjectName("procurementAnalysisTable");
        configure(demandTable);
        layout->addWidget(demandTable, 1);
        auto *inspect = new QPushButton("分析选中图书的排队与替代书");
        layout->addWidget(inspect);
        controls << inspect;
        connect(run, &QPushButton::clicked, this, [this]() { loadDemand(); });
        connect(filter, &QComboBox::currentIndexChanged, this, [this]() { renderDemand(); });
        connect(keyword, &QLineEdit::textChanged, this, [this]() { renderDemand(); });
        connect(exportButton, &QPushButton::clicked, this, [this]() { exportDemand(); });
        connect(inspect, &QPushButton::clicked, this, [this]() {
            int row = demandTable->currentRow();
            if (row < 0 || !demandTable->item(row, 0)) {
                status->setText("请先选中一行馆藏。");
                return;
            }
            catalogCode->setText(demandTable->item(row, 0)->text());
            tabs->setCurrentIndex(1);
            loadQueue();
        });
    }
    void loadDemand() {
        if (busy)
            return;
        const auto text = budget->text().trimmed();
        if (!QRegularExpression("^[0-9]{1,10}(\\.[0-9]{1,2})?$").match(text).hasMatch()) {
            status->setText("预算请输入非负金额，最多两位小数。");
            return;
        }
        DemandParameters p;
        p.windowDays = windowDays->value();
        p.horizonDays = horizon->value();
        p.maxPerTitle = cap->value();
        p.budgetCents = qRound64(text.toDouble() * 100);
        const auto s = session;
        setBusy(true);
        status->setText("正在后台生成供需分析和采购草案…");
        auto *watcher = new QFutureWatcher<DemandReport>(this);
        connect(watcher, &QFutureWatcher<DemandReport>::finished, this, [this, watcher, p]() {
            report = watcher->result();
            applied = p;
            watcher->deleteLater();
            setBusy(false);
            renderDemand();
        });
        watcher->setFuture(QtConcurrent::run([s, p]() { return DemandService(s).analyze(p); }));
    }
    DemandReport filtered() const {
        auto result = report;
        result.rows.clear();
        const auto word = keyword->text().trimmed();
        for (const auto &row : report.rows) {
            if (!word.isEmpty() && !(row.code + " " + row.title + " " + row.category)
                                        .contains(word, Qt::CaseInsensitive))
                continue;
            const int kind = filter->currentIndex();
            if ((kind == 1 && row.wanted == 0) || (kind == 2 && !row.idle) ||
                (kind == 3 && row.queue == 0) || (kind == 4 && row.overdue == 0))
                continue;
            result.rows << row;
        }
        return result;
    }
    void renderDemand() {
        if (!demandTable)
            return;
        demandTable->setRowCount(0);
        if (!report.success) {
            demandSummary->clear();
            status->setText(report.error);
            return;
        }
        const auto all = filtered();
        auto display = all;
        if (display.rows.size() > 500)
            display.rows.resize(500);
        const auto data = DemandService::table(display);
        demandSummary->setText(
            report.summary +
            QString(
                "\n当前筛选%1种，表格最多展示500种。草案金额按完整馆藏分配，筛选仅用于查看，不重新分配预算。")
                .arg(all.rows.size()));
        demandTable->setColumnCount(data.headers.size());
        demandTable->setHorizontalHeaderLabels(data.headers);
        demandTable->setRowCount(data.rows.size());
        for (int r = 0; r < data.rows.size(); ++r)
            for (int c = 0; c < data.headers.size(); ++c)
                demandTable->setItem(r, c,
                                     new QTableWidgetItem(ReportExport::display(data.rows[r][c])));
        demandTable->resizeColumnsToContents();
        demandTable->setColumnWidth(data.headers.size() - 1, 480);
        demandTable->resizeRowsToContents();
        status->setText("分析完成。表格和导出使用上一次已应用的参数；修改上方参数后请重新分析。");
    }
    void exportDemand() {
        if (!report.success) {
            status->setText("请先成功完成分析。");
            return;
        }
        const auto s = session;
        setBusy(true);
        status->setText("正在重新校验导出权限…");
        auto *watcher = new QFutureWatcher<QString>(this);
        connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher]() {
            const auto error = watcher->result();
            watcher->deleteLater();
            setBusy(false);
            if (!error.isEmpty()) {
                status->setText(error);
                return;
            }
            saveExport();
        });
        watcher->setFuture(QtConcurrent::run([s]() { return DemandService(s).authorizeExport(); }));
    }
    void saveExport() {
        if (!report.success) {
            status->setText("请先成功完成分析。");
            return;
        }
        const auto data = DemandService::table(filtered());
        if (data.rows.isEmpty() || data.rows.size() > 5000) {
            status->setText("导出需有1～5000条记录，请调整筛选，不会截断导出。");
            return;
        }
        QDir().mkpath("D:/LibraryExports");
        auto path = QFileDialog::getSaveFileName(
            this, "导出采购与调配草案", "D:/LibraryExports/馆藏供需草案.csv", "CSV (*.csv)");
        if (path.isEmpty())
            return;
        if (!path.endsWith(".csv", Qt::CaseInsensitive)) {
            path += ".csv";
            if (QFileInfo::exists(path) &&
                QMessageBox::question(this, "覆盖文件", "补齐扩展名后的文件已存在，确认覆盖？") !=
                    QMessageBox::Yes)
                return;
        }
        QString error;
        const auto conditions =
            QString("已应用统计%1天，规划%2天，单书上限%3册，预算%4元；筛选：%5；关键词：%6；%7")
                .arg(applied.windowDays)
                .arg(applied.horizonDays)
                .arg(applied.maxPerTitle)
                .arg(applied.budgetCents / 100.0, 0, 'f', 2)
                .arg(filter->currentText(), keyword->text(), report.summary);
        if (ReportExport::saveCsv(path, data, "馆藏供需与采购辅助草案", conditions,
                                  "完整筛选结果；非正式采购订单", error))
            status->setText("已导出：" + path);
        else
            status->setText(error);
    }
    static void configure(QTableWidget *table) {
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        table->horizontalHeader()->setStretchLastSection(true);
        table->setAlternatingRowColors(true);
    }
    Session session;
    bool busy = false;
    QTabWidget *tabs;
    QLabel *status = nullptr, *queueSummary, *queueEstimate, *demandSummary = nullptr;
    QLineEdit *catalogCode, *budget = nullptr, *keyword = nullptr;
    QSpinBox *windowDays = nullptr, *horizon = nullptr, *cap = nullptr;
    QComboBox *filter = nullptr;
    QTableWidget *alternativeTable, *demandTable = nullptr;
    QPushButton *reserveButton = nullptr, *cancelButton = nullptr, *sourceButton = nullptr,
                *alternativeButton = nullptr;
    QList<QWidget *> controls;
    QueueInsight insight;
    DemandReport report;
    DemandParameters applied;
};
}
void SupplyDesk::show(const Session &session, QWidget *parent, const QString &code,
                      std::function<void(const QString &)> openCatalog) {
    if (session.role != "reader" && !session.isAdmin())
        return;
    SupplyDialog dialog(session, parent, code);
    dialog.exec();
    if (!dialog.chosenCode.isEmpty() && openCatalog)
        openCatalog(dialog.chosenCode);
}
