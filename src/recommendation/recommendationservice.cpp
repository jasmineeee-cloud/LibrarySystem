#include "recommendationservice.h"
#include "../core/audit.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QRegularExpression>
#include <algorithm>

namespace {
bool run(QSqlQuery &q, const QString &sql, const QList<QVariant> &args = {}) {
    if (!q.prepare(sql))
        return false;
    for (const auto &v : args)
        q.addBindValue(v);
    return q.exec();
}
const QString readFailure = QStringLiteral("阅读推荐读取失败，请检查连接后重试。");
}

bool RecommendationService::authorize(QString &error, bool admin, bool lock) {
    if (!m_database.open(&error))
        return false;
    QSqlQuery q(m_database.connection());
    if (admin) {
        if (!m_session.isAdmin() ||
            !run(q,
                 "SELECT id FROM users WHERE id=? AND role='admin' AND status='active'" +
                     QString(lock ? " FOR UPDATE" : ""),
                 {m_session.userId}) ||
            !q.next()) {
            error = "需要有效管理员身份。";
            return false;
        }
    } else if (
        m_session.role != "reader" ||
        !run(
            q,
            "SELECT r.id FROM readers r JOIN users u ON u.id=r.user_id WHERE r.id=? AND u.id=? AND u.role='reader' AND u.status='active' AND r.status<>'closed'" +
                QString(lock ? " FOR UPDATE" : ""),
            {m_session.readerId, m_session.userId}) ||
        !q.next()) {
        error = "此功能仅限有效读者查看自己的阅读兴趣。";
        return false;
    }
    return true;
}
bool RecommendationService::ready(QString &error) {
    QSqlQuery q(m_database.connection());
    if (!q.exec(
            "SELECT COUNT(*) FROM information_schema.TABLES WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME IN('reading_settings','reading_categories','reading_feedback')") ||
        !q.next()) {
        error = readFailure;
        return false;
    }
    if (q.value(0).toInt() != 3) {
        error = "阅读推荐模块尚未启用，请管理员在‘阅读发现’中启用。";
        return false;
    }
    return true;
}
ReadingResult RecommendationService::rollback(const QString &error) {
    m_database.connection().rollback();
    return {false, error};
}
// 关键词统一大小写并去重；推荐依据业务记录计算，不调用大模型。
QStringList RecommendationService::normalizeKeywords(const QString &text) {
    QStringList result;
    for (auto word : text.split(QRegularExpression("[,，、;；\\s]+"), Qt::SkipEmptyParts)) {
        word = word.trimmed().toCaseFolded();
        if (!result.contains(word))
            result << word;
    }
    return result;
}
ReadingResult RecommendationService::install() {
    QString error;
    if (!authorize(error, true))
        return {false, error};
    auto db = m_database.connection();
    if (!Audit::consume(db, m_session, "recommend.enable", "reading"))
        return {false, "请再次验证管理员身份。"};
    // DDL commits implicitly. The three idempotent statements can safely be retried.
    const QStringList ddl = {
        "CREATE TABLE IF NOT EXISTS reading_settings(reader_id BIGINT NOT NULL PRIMARY KEY,keywords VARCHAR(500) NOT NULL DEFAULT '',FOREIGN KEY(reader_id) REFERENCES readers(id)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        "CREATE TABLE IF NOT EXISTS reading_categories(reader_id BIGINT NOT NULL,category_id INT NOT NULL,PRIMARY KEY(reader_id,category_id),FOREIGN KEY(reader_id) REFERENCES readers(id),FOREIGN KEY(category_id) REFERENCES book_categories(id) ON DELETE CASCADE) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4",
        "CREATE TABLE IF NOT EXISTS reading_feedback(reader_id BIGINT NOT NULL,book_id BIGINT NOT NULL,verdict ENUM('interested','hidden') NOT NULL,updated_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,PRIMARY KEY(reader_id,book_id),FOREIGN KEY(reader_id) REFERENCES readers(id),FOREIGN KEY(book_id) REFERENCES books(id)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4"};
    if (!Audit::append(db, m_session, "recommend.enable.started", "reading", "started"))
        return {false, "请先启用操作审计，尚未创建推荐表。"};
    for (const auto &sql : ddl) {
        QSqlQuery q(db);
        if (!q.exec(sql))
            return {false, "推荐表启用未完成，请检查建表权限后重试；已有业务表未清空。"};
    }
    if (!Audit::append(db, m_session, "recommend.enabled", "reading"))
        return {false, "推荐表已创建，但完成审计失败，请检查后重试。"};
    return {true, "阅读推荐模块已启用，读者可打开‘阅读发现’设置兴趣。"};
}
ReadingPreferences RecommendationService::preferences() {
    ReadingPreferences p;
    if (!authorize(p.error) || !ready(p.error))
        return p;
    QSqlQuery q(m_database.connection());
    if (!q.exec("SELECT id,name FROM book_categories ORDER BY id")) {
        p.error = readFailure;
        return p;
    }
    while (q.next())
        p.categories << qMakePair(q.value(0).toInt(), q.value(1).toString());
    if (!run(q, "SELECT keywords FROM reading_settings WHERE reader_id=?", {m_session.readerId})) {
        p.error = readFailure;
        return p;
    }
    if (q.next())
        p.keywords = q.value(0).toString();
    if (!run(q, "SELECT category_id FROM reading_categories WHERE reader_id=?",
             {m_session.readerId})) {
        p.error = readFailure;
        return p;
    }
    while (q.next())
        p.selected.insert(q.value(0).toInt());
    p.success = true;
    return p;
}
ReadingResult RecommendationService::savePreferences(const QSet<int> &categories,
                                                     const QString &text) {
    auto words = normalizeKeywords(text);
    if (categories.size() > 20 || text.size() > 500 || words.size() > 10)
        return {false, "最多选择20个分类、10个关键词；输入总长不超过500字。"};
    for (const auto &w : words)
        if (w.size() > 40)
            return {false, "每个关键词最多40字。"};
    QString error;
    if (!authorize(error) || !ready(error))
        return {false, error};
    auto db = m_database.connection();
    if (!db.transaction())
        return {false, "无法开始保存。"};
    if (!authorize(error, false, true))
        return rollback(error);
    QSqlQuery q(db);
    // Serialize writes for this reader, including first-time preference creation.
    if (!run(q, "SELECT id FROM readers WHERE id=? FOR UPDATE", {m_session.readerId}) || !q.next())
        return rollback("无法锁定读者资料。");
    q.finish();
    for (auto id : categories) {
        if (!run(q, "SELECT id FROM book_categories WHERE id=? FOR SHARE", {id}) || !q.next())
            return rollback("所选分类已不存在，请刷新后重选。");
        q.finish();
    }
    if (!run(
            q,
            "INSERT INTO reading_settings(reader_id,keywords) VALUES(?,?) ON DUPLICATE KEY UPDATE keywords=VALUES(keywords)",
            {m_session.readerId, (words.isEmpty() ? QStringLiteral("") : words.join(", "))}))
        return rollback("兴趣保存失败。");
    if (!run(q, "DELETE FROM reading_categories WHERE reader_id=?", {m_session.readerId}))
        return rollback("分类保存失败。");
    for (auto id : categories)
        if (!run(q, "INSERT INTO reading_categories(reader_id,category_id) VALUES(?,?)",
                 {m_session.readerId, id}))
            return rollback("分类保存失败。");
    q.finish();
    if (!Audit::append(db, m_session, "reading.preferences", QString::number(m_session.readerId)) ||
        !db.commit())
        return rollback("审计或提交失败，本次兴趣未保存。");
    return {true, "阅读兴趣已保存。"};
}
ReadingResult RecommendationService::feedback(qint64 bookId, const QString &verdict) {
    if (bookId <= 0 || !QStringList{"interested", "hidden", "clear"}.contains(verdict))
        return {false, "反馈参数无效。"};
    QString error;
    if (!authorize(error) || !ready(error))
        return {false, error};
    auto db = m_database.connection();
    if (!db.transaction())
        return {false, "无法开始反馈。"};
    if (!authorize(error, false, true))
        return rollback(error);
    QSqlQuery q(db);
    if (!run(q, "SELECT id FROM books WHERE id=? AND status='active' FOR SHARE", {bookId}) ||
        !q.next())
        return rollback("图书不存在或已经注销。");
    q.finish();
    bool ok =
        verdict == "clear"
            ? run(q, "DELETE FROM reading_feedback WHERE reader_id=? AND book_id=?",
                  {m_session.readerId, bookId})
            : run(q,
                  "INSERT INTO reading_feedback(reader_id,book_id,verdict) VALUES(?,?,?) ON DUPLICATE KEY UPDATE verdict=VALUES(verdict)",
                  {m_session.readerId, bookId, verdict});
    q.finish();
    if (!ok || !Audit::append(db, m_session, "reading.feedback", QString::number(bookId)) ||
        !db.commit())
        return rollback("反馈或审计失败，本次未保存。");
    return {true,
            verdict == "hidden" ? "已隐藏本书；可在兴趣设置中恢复所有反馈。" : "反馈已保存。"};
}
ReadingResult RecommendationService::resetFeedback() {
    QString error;
    if (!authorize(error) || !ready(error))
        return {false, error};
    auto db = m_database.connection();
    if (!db.transaction())
        return {false, "无法开始操作。"};
    if (!authorize(error, false, true))
        return rollback(error);
    QSqlQuery q(db);
    if (!run(q, "DELETE FROM reading_feedback WHERE reader_id=?", {m_session.readerId}))
        return rollback("恢复反馈失败。");
    q.finish();
    if (!Audit::append(db, m_session, "reading.feedback.reset",
                       QString::number(m_session.readerId)) ||
        !db.commit())
        return rollback("审计或提交失败，操作回滚。");
    return {true, "你的全部感兴趣与隐藏反馈已清除，阅读兴趣设置保留。"};
}
RecommendationResult RecommendationService::recommend() {
    RecommendationResult result;
    auto p = preferences();
    if (!p.success) {
        result.error = p.error;
        return result;
    }
    auto db = m_database.connection();
    QSqlQuery q(db);
    QMap<int, int> history;
    QSet<int> liked;
    int total = 0;
    if (!run(
            q,
            "SELECT b.category_id,COUNT(*) FROM (SELECT c.book_id FROM loans l JOIN book_copies c ON c.id=l.copy_id WHERE l.reader_id=? AND l.borrowed_at>=DATE_SUB(NOW(),INTERVAL 90 DAY) UNION ALL SELECT book_id FROM reservations WHERE reader_id=? AND reserved_at>=DATE_SUB(NOW(),INTERVAL 90 DAY) AND status<>'cancelled') x JOIN books b ON b.id=x.book_id GROUP BY b.category_id",
            {m_session.readerId, m_session.readerId})) {
        result.error = readFailure;
        return result;
    }
    while (q.next()) {
        history[q.value(0).toInt()] = q.value(1).toInt();
        total += q.value(1).toInt();
    }
    if (!run(
            q,
            "SELECT DISTINCT b.category_id FROM reading_feedback f JOIN books b ON b.id=f.book_id WHERE f.reader_id=? AND f.verdict='interested'",
            {m_session.readerId})) {
        result.error = readFailure;
        return result;
    }
    while (q.next())
        liked.insert(q.value(0).toInt());
    QStringList profile;
    for (const auto &cat : p.categories)
        if (history.contains(cat.first))
            profile << QString("%1：%2次").arg(cat.second).arg(history.value(cat.first));
    const auto keywords = normalizeKeywords(p.keywords);
    const bool cold =
        p.selected.isEmpty() && keywords.isEmpty() && history.isEmpty() && liked.isEmpty();
    result.profile = QString("近90天借阅与非取消预约共%1次；%2。%3")
                         .arg(total)
                         .arg(profile.isEmpty() ? "暂无近期分类记录" : profile.join("、"))
                         .arg(cold ? "尚无兴趣信号，按馆内借阅次数和可借情况展示。"
                                   : "已结合主动兴趣、近期行为与感兴趣反馈评分。");
    const QString query =
        R"(SELECT b.id,b.catalog_no,b.title,b.author,b.category_id,v.category,b.keywords,v.available_copies,COALESCE(pop.n,0)
      FROM books b JOIN v_book_catalog v ON v.book_id=b.id
      LEFT JOIN (SELECT c.book_id,COUNT(*) n FROM loans l JOIN book_copies c ON c.id=l.copy_id GROUP BY c.book_id) pop ON pop.book_id=b.id
      WHERE b.status='active'
      AND NOT EXISTS(SELECT 1 FROM loans l JOIN book_copies c ON c.id=l.copy_id WHERE l.reader_id=? AND l.returned_at IS NULL AND c.book_id=b.id)
      AND NOT EXISTS(SELECT 1 FROM reservations r WHERE r.reader_id=? AND r.book_id=b.id AND r.status IN('waiting','notified'))
      AND NOT EXISTS(SELECT 1 FROM reading_feedback f WHERE f.reader_id=? AND f.book_id=b.id AND f.verdict='hidden') ORDER BY b.id LIMIT 20001)";
    if (!run(q, query, {m_session.readerId, m_session.readerId, m_session.readerId})) {
        result.error = readFailure;
        return result;
    }
    int candidates = 0;
    while (q.next()) {
        if (++candidates > 20000) {
            result.books.clear();
            result.error = "可推荐目录超过2万种，当前原型需先升级候选召回策略。";
            return result;
        }
        RecommendedBook b;
        b.id = q.value(0).toLongLong();
        b.catalogNo = q.value(1).toString();
        b.title = q.value(2).toString();
        b.author = q.value(3).toString();
        auto category = q.value(4).toInt();
        b.category = q.value(5).toString();
        b.available = q.value(7).toInt();
        QStringList reasons;
        if (cold) {
            int popularity = qMin(20, q.value(8).toInt());
            b.score += popularity;
            reasons << QString("暂无兴趣记录，馆内累计借阅%1次（+%2）")
                           .arg(q.value(8).toInt())
                           .arg(popularity);
        } else {
            if (p.selected.contains(category)) {
                b.score += 30;
                reasons << "符合所选兴趣分类（+30）";
            }
            QStringList matches;
            const auto haystack = (b.title + " " + q.value(6).toString()).toCaseFolded();
            for (const auto &w : keywords)
                if (haystack.contains(w))
                    matches << w;
            if (!matches.isEmpty()) {
                auto points = qMin(30, int(matches.size()) * 10);
                b.score += points;
                reasons << QString("匹配关键词：%1（+%2）").arg(matches.join("、")).arg(points);
            }
            if (total > 0 && history.value(category) > 0) {
                int points = qRound(20.0 * history.value(category) / total);
                b.score += points;
                reasons << QString("近90天关注此分类（+%1）").arg(points);
            }
            if (liked.contains(category)) {
                b.score += 10;
                reasons << "你对同类图书表示过感兴趣（+10）";
            }
        }
        if (b.available > 0) {
            b.score += 10;
            reasons << "当前有可借实体册（+10）";
        } else
            reasons << "当前无可借实体册，可查看预约条件";
        if (reasons.size() == 1 && !cold)
            reasons.prepend("暂无直接兴趣匹配，供你探索新主题");
        b.reason = reasons.join("；");
        result.books << b;
    }
    if (q.lastError().isValid()) {
        result.books.clear();
        result.error = readFailure;
        return result;
    }
    std::sort(result.books.begin(), result.books.end(), [](const auto &a, const auto &b) {
        if (a.score != b.score)
            return a.score > b.score;
        return a.id > b.id;
    });
    if (result.books.size() > 20)
        result.books.resize(20);
    result.success = true;
    return result;
}
