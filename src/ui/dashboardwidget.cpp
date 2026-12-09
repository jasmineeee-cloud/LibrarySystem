#include "dashboardwidget.h"
#include <QScrollArea>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QFrame>
#include <QPushButton>
#include <QLabel>
#include <QTableWidget>
#include <QHeaderView>
#include <QPainter>
#include <QDate>
#include <QMap>
#include <QtConcurrent/QtConcurrentRun>

class DashboardChart : public QWidget {
  public:
    explicit DashboardChart(bool admin, QWidget *p = nullptr) : QWidget(p), admin(admin) {
        setMinimumHeight(180);
        setMinimumWidth(240);
    }
    void setData(const DashboardData &value) {
        data = value;
        update();
    }

  protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QColor("#88a4b6"));
        if (!data.success) {
            p.drawText(rect(), Qt::AlignCenter, "暂无可展示数据");
            return;
        }
        if (!admin) {
            const auto side = qMin(width() - 35, height() - 45);
            const QRectF ring((width() - side) / 2.0, 8, side, side);
            QPen pen(QColor("#19394b"), 11);
            p.setPen(pen);
            p.drawArc(ring, 0, 360 * 16);
            pen.setColor(QColor("#22b6e8"));
            p.setPen(pen);
            const double ratio =
                data.limit > 0 ? qBound(0.0, double(data.current) / data.limit, 1.0) : 0;
            p.drawArc(ring, 90 * 16, -int(360 * 16 * ratio));
            p.setPen(QColor("#e8f2f8"));
            QFont f = font();
            f.setPixelSize(23);
            f.setBold(true);
            p.setFont(f);
            p.drawText(ring, Qt::AlignCenter, QString("%1 / %2").arg(data.current).arg(data.limit));
            return;
        }
        QMap<QString, QPair<int, int>> months;
        int maximum = 1;
        for (const auto &r : data.monthly.rows) {
            months[r[0].toString()] = {r[1].toInt(), r[2].toInt()};
            maximum = qMax(maximum, qMax(r[1].toInt(), r[2].toInt()));
        }
        const int left = 10, top = 32, bottom = height() - 29;
        const double step = double(width() - 20) / 6;
        p.setPen(QColor("#88a4b6"));
        p.drawText(8, 18, "借出");
        p.drawText(90, 18, "归还");
        p.fillRect(47, 8, 15, 9, QColor("#22b6e8"));
        p.fillRect(130, 8, 15, 9, QColor("#365c75"));
        for (int j = 0; j < 4; ++j) {
            const auto y = top + (bottom - top) * j / 3;
            p.setPen(QColor("#19394b"));
            p.drawLine(left, y, width() - 10, y);
        }
        auto date =
            QDate(data.snapshot.date().year(), data.snapshot.date().month(), 1).addMonths(-5);
        for (int i = 0; i < 6; ++i) {
            const auto m = date.addMonths(i);
            auto v = months.value(m.toString("yyyy-MM"));
            const double x = left + i * step;
            const auto bw = qMax(6.0, qMin(16.0, step / 4));
            p.fillRect(QRectF(x + step * .18, bottom - double(v.first) / maximum * (bottom - top),
                              bw, double(v.first) / maximum * (bottom - top)),
                       QColor("#22b6e8"));
            p.fillRect(QRectF(x + step * .18 + bw + 4,
                              bottom - double(v.second) / maximum * (bottom - top), bw,
                              double(v.second) / maximum * (bottom - top)),
                       QColor("#365c75"));
            p.setPen(QColor("#88a4b6"));
            p.drawText(QRectF(x, bottom + 6, step, 22), Qt::AlignCenter, m.toString("M月"));
        }
    }

  private:
    bool admin;
    DashboardData data;
};
namespace {
QLabel *label(const QString &text, const char *name = nullptr) {
    auto *l = new QLabel(text);
    l->setTextFormat(Qt::PlainText);
    l->setWordWrap(true);
    if (name)
        l->setObjectName(name);
    return l;
}
QFrame *card(QVBoxLayout *&layout, const QString &title) {
    auto *frame = new QFrame;
    frame->setObjectName("dashboardCard");
    layout = new QVBoxLayout(frame);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(14);
    layout->addWidget(label(title, "dashboardSectionTitle"));
    return frame;
}
}
DashboardWidget::DashboardWidget(const Session &s, std::function<void(const QString &)> route,
                                 QWidget *parent)
    : QWidget(parent), session(s), action(std::move(route)),
      watcher(new QFutureWatcher<DashboardData>(this)) {
    setObjectName("dashboardRoot");
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    outer->addWidget(scroll);
    auto *body = new QWidget;
    body->setObjectName("dashboardBody");
    scroll->setWidget(body);
    auto *layout = new QVBoxLayout(body);
    layout->setContentsMargins(2, 4, 2, 8);
    layout->setSpacing(18);
    auto *heading = new QHBoxLayout;
    auto *text = new QVBoxLayout;
    text->addWidget(label(s.isAdmin()   ? "图书馆工作台"
                          : s.isGuest() ? "欢迎访问校园图书馆"
                                        : "你好，" + s.displayName,
                          "dashboardTitle"));
    text->addWidget(
        label(s.isAdmin() ? "集中处理借还、预约与馆藏需求" : "借阅、预约与馆藏服务，一处掌握",
              "dashboardMuted"));
    heading->addLayout(text, 1);
    auto addAction = [this](QLayout *target, const QString &text, const QString &key) {
        auto *b = new QPushButton(text);
        b->setProperty("routeKey", key);
        b->setCursor(Qt::PointingHandCursor);
        target->addWidget(b);
        connect(b, &QPushButton::clicked, this, [this, key]() { action(key); });
        return b;
    };
    if (s.isAdmin()) {
        addAction(heading, "新增图书", "action:newBook");
        addAction(heading, "办理借还", "loans");
    } else
        addAction(heading, "浏览全部馆藏", "catalog");
    auto *refresh = addAction(heading, "刷新首页", "home");
    refresh->setObjectName("refreshDashboardButton");
    layout->addLayout(heading);
    auto *metrics = new QGridLayout;
    metrics->setHorizontalSpacing(14);
    for (int i = 0; i < 4; ++i) {
        QVBoxLayout *v;
        auto *frame = card(v, " ");
        auto *n = qobject_cast<QLabel *>(v->itemAt(0)->widget());
        n->setObjectName("dashboardMuted");
        auto *value = label("--", "dashboardMetric");
        value->setObjectName(QString("dashboardMetric%1").arg(i));
        value->setProperty("dashboardMetric", true);
        v->addWidget(value);
        frame->setMinimumHeight(96);
        names << n;
        values << value;
        metrics->addWidget(frame, 0, i);
    }
    layout->addLayout(metrics);
    auto *columns = new QHBoxLayout;
    columns->setSpacing(18);
    auto *left = new QVBoxLayout, *right = new QVBoxLayout;
    left->setSpacing(18);
    right->setSpacing(18);
    columns->addLayout(left, 3);
    columns->addLayout(right, 2);
    layout->addLayout(columns);
    QVBoxLayout *quick;
    auto *quickCard = card(quick, s.isAdmin() ? "常用办理" : "常用功能");
    auto *tiles = new QGridLayout;
    tiles->setSpacing(10);
    QVector<QPair<QString, QString>> actions =
        s.isAdmin()   ? QVector<QPair<QString, QString>>{{"办理借书", "action:borrow"},
                                                         {"办理归还", "loans"},
                                                         {"新增读者", "action:newReader"},
                                                         {"馆藏检索", "catalog"},
                                                         {"馆藏供需", "action:supply"},
                                                         {"账号维护", "accounts_full"}}
        : s.isGuest() ? QVector<QPair<QString, QString>>{{"馆藏检索", "catalog"},
                                                         {"通知公告", "announcements"},
                                                         {"借阅规则", "rules"},
                                                         {"跨馆查询", "sources"}}
                      : QVector<QPair<QString, QString>>{
                            {"馆藏检索", "catalog"},       {"阅读发现", "action:discovery"},
                            {"预约助手", "action:supply"}, {"我的借阅", "myloans"},
                            {"我的资料", "profile"},       {"借阅规则", "rules"}};
    for (int i = 0; i < actions.size(); ++i) {
        auto *b = new QPushButton(actions[i].first + "  >");
        b->setProperty("dashboardTile", true);
        b->setMinimumHeight(61);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        const auto key = actions[i].second;
        b->setProperty("routeKey", key);
        connect(b, &QPushButton::clicked, this, [this, key]() { action(key); });
        tiles->addWidget(b, i / 3, i % 3);
    }
    quick->addLayout(tiles);
    left->addWidget(quickCard);
    QVBoxLayout *todo;
    auto *todoCard = card(todo, s.isAdmin() ? "待处理事项" : "我的待办");
    noticeOne = label("正在读取…", "dashboardNotice");
    noticeTwo = label("正在读取…", "dashboardNotice");
    todo->addWidget(noticeOne);
    todo->addWidget(noticeTwo);
    auto *todoButtons = new QHBoxLayout;
    if (!s.isGuest()) {
        addAction(todoButtons, s.isAdmin() ? "查看超期记录" : "我的借阅",
                  s.isAdmin() ? "overdue" : "myloans");
        addAction(todoButtons, s.isAdmin() ? "预约队列" : "我的预约",
                  s.isAdmin() ? "reservations" : "myreservations");
    }
    todo->addLayout(todoButtons);
    left->addWidget(todoCard);
    QVBoxLayout *recentLayout;
    auto *recentCard = card(recentLayout, s.isAdmin() ? "业务概况" : "最近借还记录");
    monthBorrow = label("--");
    monthReturn = label("--");
    idle = label("--");
    monthBorrow->setParent(this);
    monthReturn->setParent(this);
    idle->setParent(this);
    if (!s.isAdmin()) {
        monthBorrow->hide();
        monthReturn->hide();
        idle->hide();
    }
    if (s.isAdmin()) {
        recentLayout->addWidget(monthBorrow);
        recentLayout->addWidget(monthReturn);
        recentLayout->addWidget(idle);
        auto *row = new QHBoxLayout;
        addAction(row, "数据统计", "statistics");
        recentLayout->addLayout(row);
    }
    recent = new QTableWidget;
    recent->setObjectName("dashboardRecentTable");
    recent->setColumnCount(3);
    recent->setHorizontalHeaderLabels({"时间", "业务", "结果"});
    recent->setEditTriggers(QAbstractItemView::NoEditTriggers);
    recent->setSelectionMode(QAbstractItemView::NoSelection);
    recent->verticalHeader()->hide();
    recent->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    recent->setMinimumHeight(176);
    recent->setMaximumHeight(210);
    recentLayout->addWidget(recent);
    if (s.isGuest()) {
        recent->hide();
        recentLayout->addWidget(label("登录读者账号后可查看本人借阅、预约与阅读推荐。"));
    }
    left->addWidget(recentCard);
    left->addStretch();
    QVBoxLayout *chartLayout;
    auto *chartCard = card(chartLayout, s.isAdmin() ? "月度借还概览" : "借阅额度");
    chart = new DashboardChart(s.isAdmin());
    chartLayout->addWidget(chart);
    quota = label("正在读取…", "dashboardMuted");
    chartLayout->addWidget(quota);
    right->addWidget(chartCard);
    QVBoxLayout *supplyLayout;
    auto *supply = card(supplyLayout, s.isAdmin() ? "馆藏供需提示" : "服务提示");
    pressure = label("--");
    missing = label("--");
    supplyLayout->addWidget(pressure);
    supplyLayout->addWidget(missing);
    auto *supplyButtons = new QHBoxLayout;
    addAction(supplyButtons, s.isAdmin() ? "查看采购与调配建议" : "查看借阅规则",
              s.isAdmin() ? "action:supply" : "rules");
    supplyLayout->addLayout(supplyButtons);
    right->addWidget(supply);
    auto *noticeCard = card(announcements, "通知公告");
    auto *noticeButtons = new QHBoxLayout;
    addAction(noticeButtons, "查看全部公告", "announcements");
    announcements->addLayout(noticeButtons);
    right->addWidget(noticeCard);
    right->addStretch();
    status = label("正在读取首页数据…", "dashboardMuted");
    status->setObjectName("dashboardStatus");
    layout->addWidget(status);
    connect(watcher, &QFutureWatcher<DashboardData>::finished, this, [this]() {
        const auto data = watcher->result();
        running = false;
        if (active && runningGeneration == generation)
            render(data);
        if (active && pending) {
            pending = false;
            start();
        }
    });
}
void DashboardWidget::invalidate() {
    active = false;
    pending = false;
    ++generation;
}
void DashboardWidget::refresh() {
    active = true;
    ++generation;
    if (running) {
        pending = true;
        return;
    }
    start();
}
void DashboardWidget::start() {
    running = true;
    runningGeneration = generation;
    status->setText("正在后台读取首页概况…");
    const auto s = session;
    watcher->setFuture(QtConcurrent::run([s]() {
        try {
            return DashboardService(s).load();
        } catch (...) {
            DashboardData d;
            d.error = "首页查询异常，请刷新重试。";
            return d;
        }
    }));
}
void DashboardWidget::render(const DashboardData &data) {
    for (int i = 0; i < 4; ++i) {
        names[i]->setText(data.metricNames.value(i));
        values[i]->setText(data.success ? data.metricValues.value(i, "0") : "--");
    }
    chart->setData(data);
    recent->setRowCount(0);
    while (announcements->count() > 2) {
        auto *item = announcements->takeAt(1);
        delete item->widget();
        delete item;
    }
    if (!data.success) {
        noticeOne->setText("首页数据暂不可用");
        noticeTwo->setText("请检查连接和账号状态，再刷新首页。");
        quota->clear();
        pressure->clear();
        missing->clear();
        monthBorrow->clear();
        monthReturn->clear();
        idle->clear();
        status->setText(data.error);
        return;
    }
    noticeOne->setText(
        session.isAdmin()   ? QString("超期未还 %1 册，请核对后催还。").arg(data.overdue)
        : session.isGuest() ? "游客模式：可以查看公开馆藏、借阅规则与公告。"
        : data.overdue > 0  ? QString("你有 %1 册超期未还，请先办理归还。").arg(data.overdue)
                            : QString("有 %1 册图书将在 3 天内到期。").arg(data.nearDue));
    noticeTwo->setText(
        session.isGuest()
            ? "借阅、预约及个人资料需要登录读者账号。"
            : QString("有 %1 条有效待取书记录，请及时查看截止时间。").arg(data.pickup));
    quota->setText(session.isAdmin()   ? "最近六个自然月；蓝色为借出，灰蓝色为归还。"
                   : session.isGuest() ? "游客没有个人借阅额度。"
                                       : QString("还可借 %1 册；额度与借阅资格以办理时检查为准。")
                                             .arg(qMax(0, data.limit - data.current)));
    pressure->setText(session.isAdmin()
                          ? QString("当前闲置为零且有有效预约的书目：%1 种").arg(data.pressure)
                          : "预约待取一般保留 3 天，请查看实际截止时间。");
    missing->setText(
        session.isAdmin()
            ? QString("在馆书目中参考价格待补充：%1 种\n规则分析只作辅助，不自动下单。")
                  .arg(data.missingPrices)
            : "有排队时按队列办理，闲置册数不等于可越过队列借阅。");
    monthBorrow->setText(QString("本月借出：%1 次").arg(data.monthBorrow));
    monthReturn->setText(QString("本月归还：%1 次").arg(data.monthReturn));
    idle->setText(QString("近90天低流通、无在借及有效排队：%1 种，建议人工评估。").arg(data.idle));
    recent->setRowCount(data.recent.rows.size());
    for (int r = 0; r < data.recent.rows.size(); ++r)
        for (int c = 0; c < 3; ++c) {
            const auto value = data.recent.rows[r][c];
            recent->setItem(r, c,
                            new QTableWidgetItem(c == 0 ? value.toDateTime().toString("MM-dd HH:mm")
                                                        : value.toString()));
        }
    int index = 1;
    if (data.announcements.rows.isEmpty())
        announcements->insertWidget(index, label("暂无可见公告", "dashboardMuted"));
    else
        for (const auto &row : data.announcements.rows) {
            auto *entry =
                label(row[0].toString() + "\n" + row[1].toDateTime().toString("yyyy-MM-dd"));
            announcements->insertWidget(index++, entry);
        }
    status->setText("数据快照：" + data.snapshot.toString("yyyy-MM-dd HH:mm:ss") +
                    "  |  数字来自当前数据库，详细操作请进入对应业务页面。");
}
