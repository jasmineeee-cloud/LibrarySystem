#include "demandservice.h"
#include "../recommendation/recommendationservice.h"
#include <QSqlQuery>
#include <QSqlError>
#include <algorithm>
#include <cmath>

namespace {
bool run(QSqlQuery &q, const QString &sql, const QList<QVariant> &args = {}) {
    if (!q.prepare(sql))
        return false;
    for (const auto &v : args)
        q.addBindValue(v);
    return q.exec();
}
QString money(qint64 cents) {
    return QString::number(cents / 100) + "." + QString::number(cents % 100).rightJustified(2, '0');
}
bool valid(const DemandParameters &p) {
    return p.windowDays >= 7 && p.windowDays <= 365 && p.horizonDays >= 7 && p.horizonDays <= 180 &&
           p.maxPerTitle >= 1 && p.maxPerTitle <= 100 && p.budgetCents >= 0 &&
           p.budgetCents <= 100000000000LL;
}

}
bool DemandService::authorize(QString &error, bool admin) {
    if (!m_database.open(&error))
        return false;
    QSqlQuery q(m_database.connection());
    if (m_session.isGuest() || (admin && !m_session.isAdmin()) ||
        (m_session.role != "reader" && !m_session.isAdmin()) ||
        !run(q, "SELECT role,status FROM users WHERE id=?", {m_session.userId}) || !q.next() ||
        q.value(0).toString() != m_session.role || q.value(1).toString() != "active") {
        error = admin ? "需要有效管理员身份。" : "需要有效的管理员或读者账号。";
        return false;
    }
    q.finish();
    if (!m_session.isAdmin() &&
        (!run(q, "SELECT id FROM readers WHERE id=? AND user_id=? AND status<>'closed'",
              {m_session.readerId, m_session.userId}) ||
         !q.next())) {
        error = "读者身份已失效。";
        return false;
    }
    return true;
}
QString DemandService::authorizeExport() {
    QString error;
    if (!authorize(error, true))
        return error;
    return {};
}
DemandReport DemandService::plan(QVector<DemandRow> rows, const DemandParameters &p) {
    DemandReport result;
    if (!valid(p)) {
        result.error = "统计窗口7～365天，规划期7～180天，单书上限1～100册，预算0～10亿元。";
        return result;
    }
    for (auto &r : rows) {
        const double duration = r.returnedSamples >= 5 ? qBound(1.0, r.averageDays, 180.0) : 30.0;
        r.projectedDemand =
            int(std::ceil(double(qMax(r.loans, r.requests)) * p.horizonDays / p.windowDays));
        const int steady = int(std::ceil(double(r.loans) / p.windowDays * duration * 1.2));
        const int queueTarget = r.borrowed + (r.queue + 1) / 2;
        const int gap = qMax(0, qMax(steady, queueTarget) - r.circulating);
        r.wanted = qMin(p.maxPerTitle, gap);
        r.allocated = 0;
        r.priority = r.queue * 20 + qMin(100, r.loans) * 2 + r.overdue * 10;
        r.idle =
            r.circulating > 0 && r.loans == 0 && r.requests == 0 && r.queue == 0 && r.borrowed == 0;
        QStringList notes;
        if (r.wanted > 0)
            notes << QString("缺口%1册，单书上限后建议%2册").arg(gap).arg(r.wanted);
        else if (r.queue > 0)
            notes << "现有册数可覆盖规则目标，优先周转与队列处理";
        else if (r.idle)
            notes << "窗口内无借阅/非取消预约且无在借，建议调配评估；不自动注销";
        else if (r.circulating == 0)
            notes << "没有可流通实体册，先核对馆藏";
        else
            notes << "当前规则未发现新增采购缺口";
        if (r.overdue > 0)
            notes << "先催还超期图书，再复核采购缺口";
        if (r.staleQueue > 0)
            notes << QString("%1条待取记录已过期或截止缺失，需刷新队列").arg(r.staleQueue);
        if (r.returnedSamples < 5)
            notes << "归还样本不足5条，周转按30天假设";
        r.advice = notes.join("；");
    }
    std::sort(rows.begin(), rows.end(), [](const DemandRow &a, const DemandRow &b) {
        if ((a.wanted > 0) != (b.wanted > 0))
            return a.wanted > 0;
        if (a.priority != b.priority)
            return a.priority > b.priority;
        return a.id < b.id;
    });
    qint64 remaining = p.budgetCents;
    for (auto &r : rows)
        if (r.wanted > 0) {
            if (r.priceCents < 0) {
                ++result.unknownPrices;
                r.advice += "；价格未知，先询价，本轮不计入预算分配";
            } else {
                r.allocated = r.priceCents == 0
                                  ? r.wanted
                                  : int(qMin<qint64>(r.wanted, remaining / r.priceCents));
                const auto cost = r.priceCents * r.allocated;
                remaining -= cost;
                result.costCents += cost;
                r.advice += r.allocated < r.wanted ? "；预算不足以覆盖全部建议册数"
                                                   : "；按参考单价纳入预算草案";
            }
        }
    result.rows = std::move(rows);
    result.success = true;
    result.summary =
        QString(
            "统计%1天，规划%2天；预算%3元，草案金额%4元，余额%5元；%6种采购候选价格未知。仅提供建议，不下单、不修改库存。")
            .arg(p.windowDays)
            .arg(p.horizonDays)
            .arg(money(p.budgetCents), money(result.costCents), money(remaining))
            .arg(result.unknownPrices);
    return result;
}
DemandReport DemandService::analyze(const DemandParameters &p) {
    DemandReport result;
    if (!valid(p))
        return plan({}, p);
    if (!authorize(result.error, true))
        return result;
    auto db = m_database.connection();
    QSqlQuery setup(db);
    if (!setup.exec("SET TRANSACTION ISOLATION LEVEL REPEATABLE READ") || !db.transaction()) {
        result.error = "无法开始一致性查询。";
        return result;
    }
    auto fail = [&]() {
        db.rollback();
        result.error = "供需分析读取失败，未生成不完整采购建议。";
        return result;
    };
    QSqlQuery q(db);
    if (!q.exec("SELECT NOW()") || !q.next())
        return fail();
    const auto snapshot = q.value(0).toDateTime();
    q.finish();
    QString sql = R"(SELECT b.id,b.catalog_no,b.title,bc.name,b.price,
      COALESCE(stock.n,0),COALESCE(stock.available,0),COALESCE(stock.borrowed,0),COALESCE(stock.overdue,0),
      COALESCE(d.loans,0),COALESCE(d.people,0),COALESCE(d.samples,0),COALESCE(d.duration,0),
      COALESCE(rs.queued,0),COALESCE(rs.stale,0),COALESCE(rs.requests,0),COALESCE(rs.cancelled,0)
      FROM books b JOIN book_categories bc ON bc.id=b.category_id
      LEFT JOIN (SELECT c.book_id,COUNT(*) n,SUM(l.id IS NULL) available,SUM(l.id IS NOT NULL) borrowed,SUM(l.id IS NOT NULL AND l.due_at<NOW()) overdue
        FROM book_copies c LEFT JOIN loans l ON l.copy_id=c.id AND l.returned_at IS NULL WHERE c.status='circulating' GROUP BY c.book_id) stock ON stock.book_id=b.id
      LEFT JOIN (SELECT c.book_id,COUNT(*) loans,COUNT(DISTINCT l.reader_id) people,COUNT(l.returned_at) samples,
        AVG(CASE WHEN l.returned_at IS NOT NULL THEN GREATEST(TIMESTAMPDIFF(SECOND,l.borrowed_at,l.returned_at)/86400.0,1) END) duration
        FROM loans l JOIN book_copies c ON c.id=l.copy_id WHERE l.borrowed_at>=DATE_SUB(NOW(),INTERVAL ? DAY) AND l.borrowed_at<=NOW() GROUP BY c.book_id) d ON d.book_id=b.id
      LEFT JOIN (SELECT book_id,SUM(status='waiting' OR (status='notified' AND pickup_deadline>NOW())) queued,
        SUM(status='notified' AND (pickup_deadline IS NULL OR pickup_deadline<=NOW())) stale,
        SUM(reserved_at>=DATE_SUB(NOW(),INTERVAL ? DAY) AND reserved_at<=NOW() AND status<>'cancelled') requests,
        SUM(reserved_at>=DATE_SUB(NOW(),INTERVAL ? DAY) AND reserved_at<=NOW() AND status='cancelled') cancelled FROM reservations GROUP BY book_id) rs ON rs.book_id=b.id
      WHERE b.status='active' ORDER BY b.id LIMIT 20001)";
    if (!run(q, sql, {p.windowDays, p.windowDays, p.windowDays}))
        return fail();
    while (q.next()) {
        if (result.rows.size() >= 20000) {
            db.rollback();
            result.rows.clear();
            result.error = "在馆书目超过2万种，需升级分析策略后再运行，未生成截断建议。";
            return result;
        }
        DemandRow r;
        r.id = q.value(0).toLongLong();
        r.code = q.value(1).toString();
        r.title = q.value(2).toString();
        r.category = q.value(3).toString();
        if (!q.value(4).isNull())
            r.priceCents = qRound64(q.value(4).toDouble() * 100);
        r.circulating = q.value(5).toInt();
        r.available = q.value(6).toInt();
        r.borrowed = q.value(7).toInt();
        r.overdue = q.value(8).toInt();
        r.loans = q.value(9).toInt();
        r.borrowers = q.value(10).toInt();
        r.returnedSamples = q.value(11).toInt();
        r.averageDays = q.value(12).toDouble();
        r.queue = q.value(13).toInt();
        r.staleQueue = q.value(14).toInt();
        r.requests = q.value(15).toInt();
        r.cancelled = q.value(16).toInt();
        result.rows << r;
    }
    if (q.lastError().isValid())
        return fail();
    q.finish();
    if (!db.commit())
        return fail();
    auto planned = plan(std::move(result.rows), p);
    planned.snapshot = snapshot;
    planned.summary += " 数据快照：" + snapshot.toString("yyyy-MM-dd HH:mm:ss");
    return planned;
}
TableData DemandService::table(const DemandReport &r) {
    TableData data;
    data.success = r.success;
    data.error = r.error;
    if (!r.success)
        return data;
    data.headers = {"图书编号",     "书名",           "分类",         "流通册数",       "闲置册数",
                    "在借",         "超期",           "有效排队",     "待刷新过期",     "窗口借阅",
                    "不同借阅人数", "窗口非取消预约", "窗口取消预约", "规划期需求估计", "建议采购",
                    "预算分配册数", "参考单价(元)",   "草案金额(元)", "分析与建议"};
    for (const auto &row : r.rows)
        data.rows << QVector<QVariant>{
            row.code,
            row.title,
            row.category,
            row.circulating,
            row.available,
            row.borrowed,
            row.overdue,
            row.queue,
            row.staleQueue,
            row.loans,
            row.borrowers,
            row.requests,
            row.cancelled,
            row.projectedDemand,
            row.wanted,
            row.allocated,
            row.priceCents < 0 ? QVariant() : QVariant(money(row.priceCents)),
            row.priceCents < 0 ? QVariant() : QVariant(money(row.priceCents * row.allocated)),
            row.advice};
    data.totalRows = data.rows.size();
    return data;
}
QueueInsight DemandService::queue(const QString &input) {
    QueueInsight result;
    const auto code = input.trimmed();
    if (code.isEmpty() || code.size() > 30) {
        result.error = "请输入1～30字的图书编号。";
        return result;
    }
    if (!authorize(result.error))
        return result;
    auto db = m_database.connection();
    QSqlQuery setup(db);
    if (!setup.exec("SET TRANSACTION ISOLATION LEVEL REPEATABLE READ") || !db.transaction()) {
        result.error = "无法开始队列查询。";
        return result;
    }
    auto fail = [&](const QString &error) {
        db.rollback();
        result.error = error;
        result.alternatives.clear();
        return result;
    };
    QSqlQuery q(db);
    if (!run(
            q,
            "SELECT id,title,category_id,keywords FROM books WHERE catalog_no=? AND status='active'",
            {code}) ||
        !q.next())
        return fail("图书不存在或已经注销。");
    result.bookId = q.value(0).toLongLong();
    result.code = code;
    result.title = q.value(1).toString();
    const int category = q.value(2).toInt();
    auto words = RecommendationService::normalizeKeywords(q.value(3).toString());
    q.finish();
    if (!run(q, "SELECT NOW()") || !q.next())
        return fail("读取数据库时间失败。");
    const auto now = q.value(0).toDateTime();
    result.snapshot = now;
    q.finish();
    QVector<double> readyDays;
    if (!run(
            q,
            "SELECT l.id,l.due_at FROM book_copies c LEFT JOIN loans l ON l.copy_id=c.id AND l.returned_at IS NULL WHERE c.book_id=? AND c.status='circulating' ORDER BY c.id",
            {result.bookId}))
        return fail("读取库存失败。");
    while (q.next()) {
        ++result.circulating;
        if (q.value(0).isNull()) {
            ++result.available;
            readyDays << 0.0;
        } else if (q.value(1).toDateTime() < now) {
            ++result.overdue;
        } else
            readyDays << qMax(0.0, now.secsTo(q.value(1).toDateTime()) / 86400.0);
    }
    if (q.lastError().isValid())
        return fail("读取库存中断。");
    q.finish();
    if (!run(
            q,
            "SELECT id,reader_id,status,pickup_deadline FROM reservations WHERE book_id=? AND status IN('waiting','notified') ORDER BY reserved_at,id",
            {result.bookId}))
        return fail("读取预约队列失败。");
    QString ownState;
    QDateTime ownDeadline;
    bool ownStale = false;
    while (q.next()) {
        const auto state = q.value(2).toString();
        const auto deadline = q.value(3).toDateTime();
        const bool stale = state == "notified" && (!deadline.isValid() || deadline <= now);
        if (stale)
            ++result.staleQueue;
        else
            ++result.queue;
        if (!m_session.isAdmin() && q.value(1).toLongLong() == m_session.readerId) {
            result.reservationId = q.value(0).toLongLong();
            ownState = state;
            ownDeadline = deadline;
            ownStale = stale;
            if (!stale)
                result.position = result.queue;
        }
    }
    if (q.lastError().isValid())
        return fail("读取预约队列中断。");
    q.finish();
    bool ownLoan = false;
    if (!m_session.isAdmin()) {
        if (!run(
                q,
                "SELECT l.id FROM loans l JOIN book_copies c ON c.id=l.copy_id WHERE l.reader_id=? AND c.book_id=? AND l.returned_at IS NULL LIMIT 1",
                {m_session.readerId, result.bookId}))
            return fail("读取本人借阅失败。");
        ownLoan = q.next();
        q.finish();
    }
    if (!run(
            q,
            "SELECT COUNT(*),AVG(GREATEST(TIMESTAMPDIFF(SECOND,l.borrowed_at,l.returned_at)/86400.0,1)) FROM loans l JOIN book_copies c ON c.id=l.copy_id WHERE c.book_id=? AND l.returned_at IS NOT NULL AND l.borrowed_at>=DATE_SUB(NOW(),INTERVAL 90 DAY) AND l.borrowed_at<=NOW() AND l.returned_at<=NOW()",
            {result.bookId}) ||
        !q.next())
        return fail("读取周转样本失败。");
    result.samples = q.value(0).toInt();
    const double duration = qBound(1.0, q.value(1).toDouble(), 180.0);
    q.finish();
    result.canReserve = !m_session.isAdmin() && !result.reservationId && !ownLoan &&
                        result.circulating > 0 && result.available == 0;
    result.canCancel = !m_session.isAdmin() && result.reservationId && !ownStale;
    result.state =
        m_session.isAdmin() ? "管理员查看汇总，估算为新加入队列的情景"
        : ownStale          ? "你的待取预约已超过截止，需刷新原预约页面"
        : ownState == "notified"
            ? QString("已轮到你，请在%1前按规则取书").arg(ownDeadline.toString("yyyy-MM-dd HH:mm"))
        : ownState == "waiting"
            ? QString("本人第%1位，前方%2人").arg(result.position).arg(result.position - 1)
        : ownLoan ? "你正在借阅本书，无需预约"
                  : "尚未预约；估算按现在加入队列计算";
    result.assumptions =
        "估算不是承诺：假设现有借阅按期归还，后续占用采用最近90天归还样本平均借期，单次取书周转预留3天；未计提前还书、续借、爽约与新事件。排队仍按原预约时间和编号先进先出。";
    if (ownStale)
        result.estimate = "预约已过待取期限，暂不估计";
    else if (ownState == "notified")
        result.estimate = "当前已待取，请查看截止时间；无需等待估算";
    else if (ownLoan)
        result.estimate = "本人已在借，无需估计";
    else if (result.circulating == 0)
        result.estimate = "没有可流通实体册，暂不能估计";
    else if (result.overdue > 0)
        result.estimate = "存在超期未还，归还时间未知，暂不能可靠估计";
    else {
        const int position = result.position > 0 ? result.position : result.queue + 1;
        if (position > 1000)
            result.estimate = "队列超过1000位，当前模型不估计";
        else if (position > 1 && result.samples < 5)
            result.estimate = "后续轮转的归还样本不足5条，暂不估计";
        else {
            double start = 0;
            for (int i = 0; i < position; ++i) {
                auto next = std::min_element(readyDays.begin(), readyDays.end());
                start = qMax(start, *next);
                *next = start + duration + 3.0;
            }
            result.lowDays = int(std::ceil(start));
            result.highDays = result.lowDays + 3 + qMin(30, 3 * (position - 1));
            result.estimate = QString("模型估计约%1～%2天；归还样本%3条。仅作排队参考。")
                                  .arg(result.lowDays)
                                  .arg(result.highDays)
                                  .arg(result.samples);
        }
    }
    QString alternatives =
        R"(SELECT b.catalog_no,b.title,bc.name,b.category_id,b.keywords,v.available_copies
      FROM books b JOIN book_categories bc ON bc.id=b.category_id JOIN v_book_catalog v ON v.book_id=b.id
      WHERE b.status='active' AND b.id<>? AND v.available_copies>0
      AND NOT EXISTS(SELECT 1 FROM reservations r WHERE r.book_id=b.id AND r.status IN('waiting','notified'))
      AND NOT EXISTS(SELECT 1 FROM loans l JOIN book_copies c ON c.id=l.copy_id WHERE l.reader_id=? AND c.book_id=b.id AND l.returned_at IS NULL)
      ORDER BY b.id LIMIT 20001)";
    if (!run(q, alternatives,
             {result.bookId, m_session.isAdmin() ? qint64(0) : m_session.readerId}))
        return fail("替代书读取失败。");
    int count = 0;
    while (q.next()) {
        if (++count > 20000)
            return fail("替代候选超过2万种，需升级召回策略，未显示截断匹配结果。");
        AlternativeBook b;
        b.code = q.value(0).toString();
        b.title = q.value(1).toString();
        b.category = q.value(2).toString();
        b.available = q.value(5).toInt();
        QStringList reasons;
        if (q.value(3).toInt() == category) {
            b.score += 40;
            reasons << "同一分类";
        }
        auto other = RecommendationService::normalizeKeywords(q.value(4).toString());
        QStringList shared;
        for (const auto &word : words)
            if (other.contains(word))
                shared << word;
        if (!shared.isEmpty()) {
            b.score += qMin(30, int(shared.size()) * 10);
            reasons << "共同关键词：" + shared.join("、");
        }
        if (!b.score)
            continue;
        b.score += 10;
        reasons << "有闲置册且未发现有效预约队列；办理时复核";
        b.reason = reasons.join("；");
        result.alternatives << b;
    }
    if (q.lastError().isValid())
        return fail("替代书读取中断。");
    q.finish();
    std::sort(result.alternatives.begin(), result.alternatives.end(),
              [](const auto &a, const auto &b) {
                  return a.score != b.score ? a.score > b.score : a.code < b.code;
              });
    if (result.alternatives.size() > 10)
        result.alternatives.resize(10);
    if (!db.commit())
        return fail("查询结束失败，请重试。");
    result.success = true;
    return result;
}
