#include "readingdiscovery.h"
#include "recommendationservice.h"
#include "../ui/auditui.h"
#include <QDialog>
#include <QCloseEvent>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QListWidget>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QHeaderView>
#include <QMessageBox>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>

namespace {
struct DiscoveryData {
    ReadingPreferences preferences;
    RecommendationResult recommendations;
};
class DiscoveryDialog : public QDialog {
  public:
    DiscoveryDialog(const Session &s, QWidget *parent, std::function<void(const QString &)> open)
        : QDialog(parent), openCatalog(std::move(open)), session(s) {
        setObjectName("readingDiscoveryDialog");
        setWindowTitle("我的阅读发现 · 可解释推荐");
        resize(1100, 760);
        auto *layout = new QVBoxLayout(this);
        auto *intro = new QLabel(
            s.isAdmin()
                ? "管理员启用后，读者可以选择兴趣、查看推荐和提交反馈。请先备份。只新增3张推荐表，不清空业务数据；请先启用操作审计。"
                : "刷新使用已保存的兴趣，请先保存修改。推荐分数表示规则匹配程度，不是借阅成功率；最多展示20本。数据仅使用你的兴趣、近90天借阅/预约和反馈。");
        intro->setWordWrap(true);
        layout->addWidget(intro);
        auto *enable = new QPushButton("启用阅读推荐模块");
        enable->setObjectName("enableReadingDiscoveryButton");
        enable->setVisible(s.isAdmin());
        layout->addWidget(enable);
        buttons << enable;
        auto *settings = new QGroupBox("我的阅读兴趣");
        auto *settingLayout = new QVBoxLayout(settings);
        categories = new QListWidget;
        categories->setObjectName("readingCategoryList");
        categories->setMaximumHeight(130);
        settingLayout->addWidget(categories);
        keywords = new QLineEdit;
        keywords->setObjectName("readingKeywordsEdit");
        keywords->setMaxLength(500);
        keywords->setPlaceholderText(
            "最多10个关键词，用逗号或空格分隔，例如 C++、数据库（请用逗号分开）");
        settingLayout->addWidget(keywords);
        auto *actions = new QHBoxLayout;
        auto *save = new QPushButton("保存兴趣"), *refresh = new QPushButton("刷新推荐"),
             *reset = new QPushButton("恢复全部反馈");
        for (auto *b : {save, refresh, reset}) {
            actions->addWidget(b);
            buttons << b;
        }
        settingLayout->addLayout(actions);
        settings->setVisible(!s.isAdmin());
        layout->addWidget(settings);
        profile = new QLabel;
        profile->setWordWrap(true);
        layout->addWidget(profile);
        table = new QTableWidget;
        table->setObjectName("readingRecommendationsTable");
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        table->setWordWrap(true);
        table->horizontalHeader()->setStretchLastSection(true);
        table->setVisible(!s.isAdmin());
        layout->addWidget(table, 1);
        auto *feedbackBar = new QHBoxLayout;
        like = new QPushButton("感兴趣");
        hide = new QPushButton("不感兴趣");
        catalog = new QPushButton("到馆藏查看 / 借阅预约");
        for (auto *b : {like, hide, catalog}) {
            feedbackBar->addWidget(b);
            buttons << b;
            b->setVisible(!s.isAdmin());
            b->setEnabled(false);
        }
        layout->addLayout(feedbackBar);
        status = new QLabel;
        status->setObjectName("readingDiscoveryStatus");
        status->setWordWrap(true);
        layout->addWidget(status);
        auto *close = new QPushButton("关闭");
        layout->addWidget(close);
        buttons << close;
        auto *readerWatcher = new QFutureWatcher<DiscoveryData>(this);
        auto *operationWatcher = new QFutureWatcher<ReadingResult>(this);
        load = [this, readerWatcher]() {
            setBusy(true);
            status->setText("正在后台计算阅读画像与推荐…");
            const auto snapshot = session;
            readerWatcher->setFuture(QtConcurrent::run([snapshot]() {
                RecommendationService service(snapshot);
                DiscoveryData data;
                data.preferences = service.preferences();
                if (data.preferences.success)
                    data.recommendations = service.recommend();
                return data;
            }));
        };
        connect(readerWatcher, &QFutureWatcher<DiscoveryData>::finished, this,
                [this, readerWatcher, save, reset]() {
                    const auto data = readerWatcher->result();
                    setBusy(false);
                    categories->clear();
                    books = data.recommendations.books;
                    table->setRowCount(0);
                    if (!data.preferences.success) {
                        categories->setEnabled(false);
                        keywords->setEnabled(false);
                        save->setEnabled(false);
                        reset->setEnabled(false);
                        status->setText(data.preferences.error);
                        return;
                    }
                    for (const auto &cat : data.preferences.categories) {
                        auto *item = new QListWidgetItem(cat.second, categories);
                        item->setData(Qt::UserRole, cat.first);
                        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
                        item->setCheckState(data.preferences.selected.contains(cat.first)
                                                ? Qt::Checked
                                                : Qt::Unchecked);
                    }
                    keywords->setText(data.preferences.keywords);
                    profile->setText(data.recommendations.profile);
                    if (!data.recommendations.success) {
                        status->setText(data.recommendations.error);
                        return;
                    }
                    table->setColumnCount(7);
                    table->setHorizontalHeaderLabels(
                        {"图书编号", "书名", "作者", "分类", "可借册数", "分数", "推荐原因"});
                    table->setRowCount(books.size());
                    for (int r = 0; r < books.size(); ++r) {
                        const auto &b = books[r];
                        QStringList values = {b.catalogNo,
                                              b.title,
                                              b.author,
                                              b.category,
                                              QString::number(b.available),
                                              QString::number(b.score),
                                              b.reason};
                        for (int c = 0; c < values.size(); ++c)
                            table->setItem(r, c, new QTableWidgetItem(values[c]));
                    }
                    table->resizeColumnsToContents();
                    table->setColumnWidth(6, 420);
                    table->resizeRowsToContents();
                    status->setText(
                        books.isEmpty()
                            ? "暂无可推荐图书；已排除注销、正在借阅、有效预约及已隐藏的图书。"
                            : QString("已推荐%1本。库存为本次查询快照，借阅条件以办理时检查为准。")
                                  .arg(books.size()));
                    selection();
                });
        auto operate = [this, operationWatcher](std::function<ReadingResult()> job) {
            setBusy(true);
            status->setText("正在后台保存…");
            operationWatcher->setFuture(QtConcurrent::run(std::move(job)));
        };
        connect(operationWatcher, &QFutureWatcher<ReadingResult>::finished, this,
                [this, operationWatcher]() {
                    setBusy(false);
                    auto result = operationWatcher->result();
                    status->setText(result.message);
                    if (result.success && !session.isAdmin())
                        load();
                });
        connect(enable, &QPushButton::clicked, this, [this, operate]() {
            Session verified = session;
            if (!AuditUi::confirm(verified, "recommend.enable", "reading", this))
                return;
            operate([verified]() { return RecommendationService(verified).install(); });
        });
        connect(save, &QPushButton::clicked, this, [this, operate]() {
            QSet<int> selected;
            for (int i = 0; i < categories->count(); ++i)
                if (categories->item(i)->checkState() == Qt::Checked)
                    selected.insert(categories->item(i)->data(Qt::UserRole).toInt());
            const auto text = keywords->text();
            const auto s = session;
            operate([s, selected, text]() {
                return RecommendationService(s).savePreferences(selected, text);
            });
        });
        connect(refresh, &QPushButton::clicked, this, [this]() { load(); });
        auto feedback = [this, operate](const QString &value) {
            const int row = table->currentRow();
            if (row < 0 || row >= books.size())
                return;
            const auto id = books[row].id;
            const auto s = session;
            operate([s, id, value]() { return RecommendationService(s).feedback(id, value); });
        };
        connect(like, &QPushButton::clicked, this, [feedback]() { feedback("interested"); });
        connect(hide, &QPushButton::clicked, this, [feedback]() { feedback("hidden"); });
        connect(reset, &QPushButton::clicked, this, [this, operate]() {
            if (QMessageBox::question(this, "恢复反馈",
                                      "清除你的全部感兴趣和不感兴趣反馈？兴趣分类与关键词保留。") !=
                QMessageBox::Yes)
                return;
            const auto s = session;
            operate([s]() { return RecommendationService(s).resetFeedback(); });
        });
        connect(catalog, &QPushButton::clicked, this, [this]() {
            const auto row = table->currentRow();
            if (row < 0 || row >= books.size())
                return;
            selectedCatalog = books[row].catalogNo;
            accept();
        });
        connect(table, &QTableWidget::itemSelectionChanged, this, [this]() { selection(); });
        connect(close, &QPushButton::clicked, this, &DiscoveryDialog::reject);
        if (!s.isAdmin())
            load();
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
    QString selectedCatalog;
    std::function<void(const QString &)> openCatalog;

  private:
    void selection() {
        const bool selected =
            !busy && table->currentRow() >= 0 && table->currentRow() < books.size();
        for (auto *b : {like, hide, catalog})
            b->setEnabled(selected);
    }
    void setBusy(bool value) {
        busy = value;
        categories->setEnabled(!value);
        keywords->setEnabled(!value);
        table->setEnabled(!value);
        for (auto *b : buttons)
            b->setEnabled(!value);
        selection();
    }
    Session session;
    bool busy = false;
    QListWidget *categories;
    QLineEdit *keywords;
    QLabel *profile, *status;
    QTableWidget *table;
    QPushButton *like, *hide, *catalog;
    QList<QPushButton *> buttons;
    QVector<RecommendedBook> books;
    std::function<void()> load;
};
}
void ReadingDiscovery::show(const Session &s, QWidget *parent,
                            std::function<void(const QString &)> openCatalog) {
    if (s.role != "reader" && !s.isAdmin())
        return;
    DiscoveryDialog dialog(s, parent, std::move(openCatalog));
    dialog.exec();
    if (!dialog.selectedCatalog.isEmpty() && dialog.openCatalog)
        dialog.openCatalog(dialog.selectedCatalog);
}
