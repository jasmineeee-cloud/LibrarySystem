#include "../core/audit.h"
#include "circulationservice.h"
#include <QSqlQuery>
#include <QDateTime>
#include <QSet>

namespace {
bool run(QSqlQuery &q, const QString &sql, const QList<QVariant> &values = {}) {
    if (!q.prepare(sql))
        return false;
    for (const auto &value : values)
        q.addBindValue(value);
    return q.exec();
}
const QString databaseError = QString::fromUtf8("数据库操作未完成，请刷新后重试。");
}

bool CirculationService::authorize(QString &error, bool lockAdmin) {
    if (!m_database.open(&error))
        return false;
    QSqlQuery q(m_database.connection());
    if (!run(q,
             QString("SELECT role,status FROM users WHERE id=?") +
                 (lockAdmin && m_session.isAdmin() ? " FOR SHARE" : ""),
             {m_session.userId}) ||
        !q.next() || q.value(0).toString() != m_session.role || q.value(1).toString() != "active" ||
        (m_session.role != "reader" && !m_session.isAdmin())) {
        error = QString::fromUtf8("账号权限已失效，请重新登录。");
        return false;
    }
    return true;
}
bool CirculationService::lockBook(qint64 id, QString &error) {
    QSqlQuery q(m_database.connection());
    if (!run(q, "SELECT status FROM books WHERE id=? FOR UPDATE", {id}) || !q.next() ||
        q.value(0).toString() != "active") {
        error = QString::fromUtf8("该图书已注销或不存在。");
        return false;
    }
    return true;
}
// 预约和续借需要再次核对读者状态；界面按钮可用不代表最终有资格。
bool CirculationService::lockReader(qint64 id, bool eligible, QString &error) {
    QSqlQuery q(m_database.connection());
    if (!run(q, "SELECT user_id FROM readers WHERE id=?", {id}) || !q.next()) {
        error = QString::fromUtf8("读者不存在。");
        return false;
    }
    const auto userId = q.value(0);
    q.finish();
    if (!m_session.isAdmin() &&
        (id != m_session.readerId || userId.toLongLong() != m_session.userId)) {
        error = QString::fromUtf8("只能操作自己的借阅和预约。");
        return false;
    }
    if (!run(q, "SELECT role,status FROM users WHERE id=? FOR UPDATE", {userId}) || !q.next() ||
        q.value(0).toString() != "reader" ||
        (q.value(1).toString() != "active" && (eligible || !m_session.isAdmin()))) {
        error = QString::fromUtf8("读者账号已停用。");
        return false;
    }
    q.finish();
    if (!run(
            q,
            "SELECT status,valid_until,CURRENT_DATE() FROM readers WHERE id=? AND user_id=? FOR UPDATE",
            {id, userId}) ||
        !q.next()) {
        error = databaseError;
        return false;
    }
    const QString state = q.value(0).toString();
    if ((state == "closed" && !m_session.isAdmin()) ||
        (eligible && (state != "active" || q.value(1).toDate() < q.value(2).toDate()))) {
        error = QString::fromUtf8("读者已暂停、注销或证件过期，不能预约或续借。");
        return false;
    }
    q.finish();
    if (eligible) {
        if (!run(
                q,
                "SELECT id,due_at,NOW() FROM loans WHERE reader_id=? AND returned_at IS NULL FOR UPDATE",
                {id})) {
            error = databaseError;
            return false;
        }
        while (q.next())
            if (q.value(1).toDateTime() < q.value(2).toDateTime()) {
                error = QString::fromUtf8("有超期未还图书，请先归还再办理。");
                return false;
            }
    }
    return true;
}
CirculationResult CirculationService::fail(const QString &message) {
    m_database.connection().rollback();
    return {false, message, 0};
}
CirculationResult CirculationService::finish(qint64 id, const QString &message) {
    if (!Audit::append(m_database.connection(), m_session, "circulation.write",
                       QString::number(id)))
        return fail("审计未启用或记录失败，操作回滚。");
    if (!m_database.connection().commit())
        return fail(databaseError);
    return {true, message, id};
}
bool CirculationService::availableLocked(QSqlDatabase db, qint64 bookId, int &count,
                                         QString &error) {
    QSqlQuery q(db);
    QSet<qint64> circulating;
    if (!run(q, "SELECT id,status FROM book_copies WHERE book_id=? ORDER BY id FOR UPDATE",
             {bookId})) {
        error = databaseError;
        return false;
    }
    while (q.next())
        if (q.value(1).toString() == "circulating")
            circulating.insert(q.value(0).toLongLong());
    q.finish();
    if (!run(
            q,
            "SELECT l.copy_id FROM loans l JOIN book_copies c ON c.id=l.copy_id WHERE c.book_id=? AND l.returned_at IS NULL FOR UPDATE",
            {bookId})) {
        error = databaseError;
        return false;
    }
    while (q.next())
        circulating.remove(q.value(0).toLongLong());
    count = circulating.size();
    return true;
}
bool CirculationService::syncBookLocked(QSqlDatabase db, qint64 bookId, QString &error) {
    // Match reader closure's loan-before-reservation order. Refresh must not hold
    // a queue lock while waiting for a loan that reader closure already locked.
    int available = 0;
    if (!availableLocked(db, bookId, available, error))
        return false;
    QSqlQuery q(db);
    if (!run(
            q,
            "UPDATE reservations SET status='expired',closed_at=NOW() WHERE book_id=? AND status='notified' AND (pickup_deadline IS NULL OR pickup_deadline<=NOW())",
            {bookId})) {
        error = databaseError;
        return false;
    }
    if (!run(
            q,
            "SELECT id,status FROM reservations WHERE book_id=? AND status IN('waiting','notified') ORDER BY reserved_at,id FOR UPDATE",
            {bookId})) {
        error = databaseError;
        return false;
    }
    if (!q.next())
        return true;
    const auto head = q.value(0);
    const bool waiting = q.value(1).toString() == "waiting";
    q.finish();
    if (!waiting)
        return true;
    if (available == 0)
        return true;
    // One title has one notified queue head at a time; copies are selected at pickup.
    if (!run(
            q,
            "UPDATE reservations SET status='notified',pickup_deadline=DATE_ADD(NOW(),INTERVAL 3 DAY) WHERE id=? AND status='waiting'",
            {head})) {
        error = databaseError;
        return false;
    }
    return true;
}
CirculationResult CirculationService::refresh() {
    QString error;
    if (!authorize(error))
        return {false, error, 0};
    auto db = m_database.connection();
    QSqlQuery q(db);
    QVector<qint64> ids;
    if (!q.exec(
            "SELECT DISTINCT book_id FROM reservations WHERE status IN('waiting','notified') ORDER BY book_id"))
        return {false, databaseError, 0};
    while (q.next())
        ids << q.value(0).toLongLong();
    q.finish();
    for (auto id : ids) {
        if (!db.transaction())
            return {false, databaseError, 0};
        // Refresh locks books and their queue only; it never locks other users.
        if (!run(q, "SELECT status FROM books WHERE id=? FOR UPDATE", {id}) || !q.next())
            return fail(databaseError);
        const bool active = q.value(0).toString() == "active";
        q.finish();
        if (active && !syncBookLocked(db, id, error))
            return fail(error);
        if (!db.commit())
            return fail(databaseError);
    }
    return {true, QString::fromUtf8("预约队列已更新。"), 0};
}
CirculationResult CirculationService::reserve(const QString &catalogNo) {
    QString error;
    if (!authorize(error))
        return {false, error, 0};
    if (m_session.isAdmin())
        return {false, QString::fromUtf8("请使用读者账号为自己预约。"), 0};
    auto db = m_database.connection();
    if (!db.transaction())
        return {false, databaseError, 0};
    QSqlQuery q(db);
    if (!run(q, "SELECT id FROM books WHERE catalog_no=?", {catalogNo.trimmed()}) || !q.next())
        return fail(QString::fromUtf8("图书编号不存在。"));
    const auto bookId = q.value(0).toLongLong();
    q.finish();
    if (!lockBook(bookId, error) || !lockReader(m_session.readerId, true, error))
        return fail(error);
    if (!syncBookLocked(db, bookId, error))
        return fail(error);
    if (!run(
            q,
            "SELECT rs.id FROM reservations rs WHERE rs.reader_id=? AND rs.status IN('waiting','notified') FOR UPDATE",
            {m_session.readerId}))
        return fail(databaseError);
    int count = 0;
    while (q.next())
        ++count;
    q.finish();
    if (!run(
            q,
            "SELECT rt.max_reservations FROM reader_types rt JOIN readers r ON r.reader_type_id=rt.id WHERE r.id=? FOR SHARE",
            {m_session.readerId}) ||
        !q.next())
        return fail(databaseError);
    const int max = q.value(0).toInt();
    q.finish();
    if (count >= max)
        return fail(QString::fromUtf8("已达到有效预约上限（%1 本）。").arg(max));
    if (!run(
            q,
            "SELECT id FROM reservations WHERE reader_id=? AND book_id=? AND status IN('waiting','notified') FOR UPDATE",
            {m_session.readerId, bookId}))
        return fail(databaseError);
    if (q.next())
        return fail(QString::fromUtf8("你已预约这本书，请在我的预约中查看。"));
    q.finish();
    if (!run(
            q,
            "SELECT l.id FROM loans l JOIN book_copies c ON c.id=l.copy_id WHERE l.reader_id=? AND c.book_id=? AND l.returned_at IS NULL FOR UPDATE",
            {m_session.readerId, bookId}))
        return fail(databaseError);
    if (q.next())
        return fail(QString::fromUtf8("你已借阅这本书，无需再次预约。"));
    q.finish();
    int available = 0;
    if (!availableLocked(db, bookId, available, error))
        return fail(error);
    if (available > 0)
        return fail(QString::fromUtf8("当前有可借实体册，请联系管理员直接办理借书。"));
    if (!run(q, "SELECT id FROM book_copies WHERE book_id=? AND status='circulating' FOR UPDATE",
             {bookId}) ||
        !q.next())
        return fail(QString::fromUtf8("该图书没有可流通实体册，暂不能预约。"));
    q.finish();
    if (!run(q, "INSERT INTO reservations(reader_id,book_id) VALUES(?,?)",
             {m_session.readerId, bookId}))
        return fail(QString::fromUtf8("预约未保存，可能已重复预约，请刷新确认。"));
    q.finish();
    if (!q.exec("SELECT LAST_INSERT_ID()") || !q.next())
        return fail(databaseError);
    const auto id = q.value(0).toLongLong();
    q.finish();
    return finish(id,
                  QString::fromUtf8("预约成功，请在「我的预约」查看排队位置；轮到你后保留 3 天。"));
}
CirculationResult CirculationService::cancel(qint64 reservationId) {
    QString error;
    if (!authorize(error))
        return {false, error, 0};
    auto db = m_database.connection();
    if (!db.transaction())
        return {false, databaseError, 0};
    QSqlQuery q(db);
    if (!run(q, "SELECT book_id,reader_id FROM reservations WHERE id=?", {reservationId}) ||
        !q.next())
        return fail(QString::fromUtf8("预约记录不存在。"));
    const auto bookId = q.value(0).toLongLong(), readerId = q.value(1).toLongLong();
    q.finish();
    if (!lockBook(bookId, error) || !authorize(error, true) || !lockReader(readerId, false, error))
        return fail(error);
    if (!syncBookLocked(db, bookId, error))
        return fail(error);
    if (!run(q, "SELECT status FROM reservations WHERE id=? FOR UPDATE", {reservationId}) ||
        !q.next())
        return fail(databaseError);
    const auto status = q.value(0).toString();
    q.finish();
    if (status != "waiting" && status != "notified")
        return fail(QString::fromUtf8("该预约已完成、取消或过期，不能再次取消。"));
    if (!run(q, "UPDATE reservations SET status='cancelled',closed_at=NOW() WHERE id=?",
             {reservationId}))
        return fail(databaseError);
    q.finish();
    if (!syncBookLocked(db, bookId, error))
        return fail(error);
    return finish(reservationId, QString::fromUtf8("预约已取消，记录保留，队列已顺延。"));
}
CirculationResult CirculationService::renew(qint64 loanId) {
    QString error;
    if (!authorize(error))
        return {false, error, 0};
    auto db = m_database.connection();
    if (!db.transaction())
        return {false, databaseError, 0};
    QSqlQuery q(db);
    if (!run(
            q,
            "SELECT l.reader_id,c.book_id FROM loans l JOIN book_copies c ON c.id=l.copy_id WHERE l.id=?",
            {loanId}) ||
        !q.next())
        return fail(QString::fromUtf8("借阅记录不存在。"));
    const auto readerId = q.value(0).toLongLong(), bookId = q.value(1).toLongLong();
    q.finish();
    if (!lockBook(bookId, error) || !authorize(error, true) || !lockReader(readerId, true, error))
        return fail(error);
    if (!syncBookLocked(db, bookId, error))
        return fail(error);
    if (!run(
            q,
            "SELECT l.returned_at,l.due_at,l.renewal_count,rt.max_renewals,rt.renewal_days,c.status,NOW() FROM loans l JOIN readers r ON r.id=l.reader_id JOIN reader_types rt ON rt.id=r.reader_type_id JOIN book_copies c ON c.id=l.copy_id WHERE l.id=? FOR UPDATE",
            {loanId}) ||
        !q.next())
        return fail(databaseError);
    if (!q.value(0).isNull())
        return fail(QString::fromUtf8("已归还的图书不能续借。"));
    if (q.value(1).toDateTime() < q.value(6).toDateTime())
        return fail(QString::fromUtf8("超期图书不能续借，请先归还。"));
    if (q.value(2).toInt() >= q.value(3).toInt())
        return fail(QString::fromUtf8("已达到续借次数上限。"));
    if (q.value(5).toString() != "circulating")
        return fail(QString::fromUtf8("该实体册已停止流通，不能续借。"));
    const int days = q.value(4).toInt();
    const auto due = q.value(1).toDateTime().addDays(days);
    q.finish();
    if (!run(
            q,
            "SELECT id FROM reservations WHERE book_id=? AND reader_id<>? AND status IN('waiting','notified') FOR UPDATE",
            {bookId, readerId}))
        return fail(databaseError);
    if (q.next())
        return fail(QString::fromUtf8("已有其他读者预约这本书，不能续借。"));
    q.finish();
    if (!run(
            q,
            "UPDATE loans SET due_at=DATE_ADD(due_at,INTERVAL ? DAY),renewal_count=renewal_count+1 WHERE id=? AND returned_at IS NULL",
            {days, loanId}) ||
        q.numRowsAffected() != 1)
        return fail(databaseError);
    q.finish();
    return finish(loanId, QString::fromUtf8("续借成功：在原应还日期上延长 %1 天，新应还时间 %2。")
                              .arg(days)
                              .arg(due.toString("yyyy-MM-dd HH:mm")));
}
