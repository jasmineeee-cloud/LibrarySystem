#include "../core/audit.h"
#include "loanservice.h"
#include "circulationservice.h"
#include <QSqlQuery>
#include <QVariant>
#include <QDateTime>
#include <QSqlError>
#include "../core/applog.h"

bool LoanService::authorize(QString &error) {
    if (!m_database.open(&error))
        return false;
    QSqlQuery q(m_database.connection());
    q.prepare(QString("SELECT role,status FROM users WHERE id=?") +
              (m_session.isAdmin() ? " FOR SHARE" : ""));
    q.addBindValue(m_session.userId);
    if ((m_session.role != "admin" && m_session.role != "reader") || !q.exec() || !q.next() ||
        q.value(0).toString() != m_session.role || q.value(1).toString() != "active") {
        error = QString::fromUtf8("请使用有效的管理员或读者账号办理借还。");
        return false;
    }
    return true;
}
LoanResult LoanService::fail(const QString &message) {
    m_database.connection().rollback();
    const auto result = m_queryFailure.isEmpty() ? message : m_queryFailure;
    m_queryFailure.clear();
    return {false, result, 0};
}
LoanResult LoanService::finish(qint64 id, const QString &message) {
    if (!Audit::append(m_database.connection(), m_session, "loan.write", QString::number(id)))
        return fail("审计未启用或记录失败，操作回滚。");
    if (!m_database.connection().commit())
        return fail(QString::fromUtf8("提交失败，请刷新借阅记录后确认结果。"));
    return {true, message, id};
}
// 借阅写入在事务内完成：先检查身份，再锁定相关记录，最后与审计一起提交。
LoanResult LoanService::borrow(const QString &readerNo, const QString &barcode,
                               qint64 expectedReservation) {
    if (readerNo.trimmed().isEmpty() || barcode.trimmed().isEmpty() ||
        readerNo.trimmed().size() > 30 || barcode.trimmed().size() > 40)
        return {false, QString::fromUtf8("请填写有效的读者编号和实体册条码。"), 0};
    QString error;
    if (!m_database.open(&error))
        return {false, error, 0};
    auto db = m_database.connection();
    if (!db.transaction())
        return {false, QString::fromUtf8("无法开始借阅，请重试。"), 0};
    if (!authorize(error))
        return fail(error);
    auto run = [&](QSqlQuery &q, const QString &sql, const QList<QVariant> &v) {
        q.prepare(sql);
        for (const auto &x : v)
            q.addBindValue(x);
        const bool ok = q.exec();
        if (!ok) {
            const auto detail = q.lastError().text();
            const auto hint = AppLog::databaseFailure("loan.query", detail);
            if (q.lastError().nativeErrorCode().contains("1205") ||
                q.lastError().nativeErrorCode().contains("1213") ||
                detail.contains("lock wait", Qt::CaseInsensitive) ||
                detail.contains("deadlock", Qt::CaseInsensitive))
                m_queryFailure = hint;
        }
        return ok;
    };
    QSqlQuery q(db);
    if (!run(q, "SELECT id,book_id FROM book_copies WHERE barcode=?", {barcode.trimmed()}) ||
        !q.next())
        return fail(QString::fromUtf8("实体册条码不存在。请在实体册管理中查看条码。"));
    const auto copyId = q.value(0).toLongLong(), bookId = q.value(1).toLongLong();
    q.finish();
    // Lock order: book -> target user -> reader -> copy -> loans/reservations.
    // Book mutations serialize on book; reader mutations serialize on user/reader.
    if (!run(q, "SELECT status FROM books WHERE id=? FOR UPDATE", {bookId}) || !q.next() ||
        q.value(0).toString() != "active")
        return fail(QString::fromUtf8("该图书已注销或不存在，不能借出。"));
    q.finish();
    if (!run(q, "SELECT id,user_id FROM readers WHERE reader_no=?", {readerNo.trimmed()}) ||
        !q.next())
        return fail(QString::fromUtf8("读者编号不存在。"));
    const auto readerId = q.value(0).toLongLong(), userId = q.value(1).toLongLong();
    if (!m_session.isAdmin() && (readerId != m_session.readerId || userId != m_session.userId))
        return fail(QString::fromUtf8("只能为自己办理借阅。"));
    q.finish();
    if (!run(q, "SELECT role,status FROM users WHERE id=? FOR UPDATE", {userId}) || !q.next() ||
        q.value(0).toString() != "reader" || q.value(1).toString() != "active")
        return fail(QString::fromUtf8("读者账号已停用。"));
    q.finish();
    if (!run(q, "SELECT status,valid_until,reader_type_id FROM readers WHERE id=? FOR UPDATE",
             {readerId}) ||
        !q.next() || q.value(0).toString() != "active")
        return fail(QString::fromUtf8("读者已暂停借阅或注销，不能借书。"));
    const auto validUntil = q.value(1).toDate();
    const int typeId = q.value(2).toInt();
    q.finish();
    if (!run(
            q,
            "SELECT max_loans,loan_days,CURRENT_DATE(),NOW(),fine_rate FROM reader_types WHERE id=? FOR SHARE",
            {typeId}) ||
        !q.next())
        return fail(QString::fromUtf8("读取借阅规则失败。"));
    const int maxLoans = q.value(0).toInt(), days = q.value(1).toInt();
    const auto today = q.value(2).toDate();
    const auto now = q.value(3).toDateTime();
    const auto fineRate = q.value(4);
    q.finish();
    if (!validUntil.isValid() || validUntil < today)
        return fail(QString::fromUtf8("读者证已经过期，不能借书。"));
    if (!run(q, "SELECT status FROM book_copies WHERE id=? AND book_id=? FOR UPDATE",
             {copyId, bookId}) ||
        !q.next() || q.value(0).toString() != "circulating")
        return fail(QString::fromUtf8("该实体册处于维修、丢失或注销状态，不能借出。"));
    q.finish();
    if (!run(
            q,
            "SELECT id,due_at,copy_id FROM loans WHERE reader_id=? AND returned_at IS NULL FOR UPDATE",
            {readerId}))
        return fail(QString::fromUtf8("读取当前借阅失败。"));
    int count = 0;
    bool overdue = false;
    while (q.next()) {
        ++count;
        overdue = overdue || q.value(1).toDateTime() < now;
    }
    q.finish();
    if (overdue)
        return fail(QString::fromUtf8("该读者有超期未还图书，请先办理归还。"));
    if (count >= maxLoans)
        return fail(QString::fromUtf8("已达到借阅上限（%1 册）。").arg(maxLoans));
    if (!run(q, "SELECT id FROM loans WHERE active_copy_id=? FOR UPDATE", {copyId}))
        return fail(QString::fromUtf8("检查实体册借阅状态失败。"));
    if (q.next())
        return fail(QString::fromUtf8("该实体册已被借出，请选择其他条码。"));
    q.finish();
    if (!CirculationService::syncBookLocked(db, bookId, error))
        return fail(error);
    if (!run(
            q,
            "SELECT id,reader_id,status,pickup_deadline,NOW() FROM reservations WHERE book_id=? AND status IN('waiting','notified') ORDER BY reserved_at,id FOR UPDATE",
            {bookId}))
        return fail(QString::fromUtf8("读取预约队列失败。"));
    qint64 reservationId = 0;
    if (q.next()) {
        if (q.value(1).toLongLong() != readerId)
            return fail(QString::fromUtf8("这本书有其他读者在预约队首，请优先为预约读者办理。"));
        reservationId = q.value(0).toLongLong();
        if (q.value(2).toString() != "notified" || q.value(3).isNull() ||
            q.value(3).toDateTime() <= q.value(4).toDateTime())
            return fail(QString::fromUtf8("预约尚未待取书或已过期，请刷新预约队列。"));
    }
    q.finish();
    if (reservationId > 0 && !m_session.isAdmin())
        return fail(QString::fromUtf8("预约取书请联系管理员核验，不能通过自助借阅跳过取书流程。"));
    if (expectedReservation > 0 && reservationId != expectedReservation)
        return fail(QString::fromUtf8("所选预约已失效或不是队首，本次取书未保存。"));
    if (!run(
            q,
            "INSERT INTO loans(reader_id,copy_id,borrowed_at,due_at,fine_rate) VALUES(?,?,?,DATE_ADD(?,INTERVAL ? DAY),?)",
            {readerId, copyId, now, now, days, fineRate}))
        return fail(QString::fromUtf8("借阅保存失败，实体册可能刚被借走；请刷新后重试。"));
    q.finish();
    if (!q.exec("SELECT LAST_INSERT_ID()") || !q.next())
        return fail(QString::fromUtf8("读取借阅编号失败。"));
    const auto id = q.value(0).toLongLong();
    q.finish();
    if (reservationId &&
        !run(q, "UPDATE reservations SET status='fulfilled',closed_at=NOW() WHERE id=?",
             {reservationId}))
        return fail(QString::fromUtf8("完成预约失败，本次借阅未保存。"));
    q.finish();
    if (!CirculationService::syncBookLocked(db, bookId, error))
        return fail(error);
    return finish(id, QString::fromUtf8("借书成功：借阅编号 %1，应还日期 %2（借期 %3 天）。")
                          .arg(id)
                          .arg(now.addDays(days).toString("yyyy-MM-dd HH:mm"))
                          .arg(days));
}
LoanResult LoanService::returnLoan(qint64 loanId) {
    QString error;
    if (loanId <= 0)
        return {false, QString::fromUtf8("请先选择借阅记录。"), 0};
    if (!m_database.open(&error))
        return {false, error, 0};
    auto db = m_database.connection();
    if (!db.transaction())
        return {false, QString::fromUtf8("无法开始归还，请重试。"), 0};
    if (!authorize(error))
        return fail(error);
    auto run = [&](QSqlQuery &q, const QString &sql, const QList<QVariant> &v) {
        q.prepare(sql);
        for (const auto &x : v)
            q.addBindValue(x);
        const bool ok = q.exec();
        if (!ok) {
            const auto detail = q.lastError().text();
            const auto hint = AppLog::databaseFailure("loan.query", detail);
            if (q.lastError().nativeErrorCode().contains("1205") ||
                q.lastError().nativeErrorCode().contains("1213") ||
                detail.contains("lock wait", Qt::CaseInsensitive) ||
                detail.contains("deadlock", Qt::CaseInsensitive))
                m_queryFailure = hint;
        }
        return ok;
    };
    QSqlQuery q(db);
    if (!run(
            q,
            "SELECT l.copy_id,l.reader_id,c.book_id,r.user_id FROM loans l JOIN book_copies c ON c.id=l.copy_id JOIN readers r ON r.id=l.reader_id WHERE l.id=?",
            {loanId}) ||
        !q.next())
        return fail(QString::fromUtf8("借阅记录不存在。"));
    const auto copyId = q.value(0), readerId = q.value(1), bookId = q.value(2), userId = q.value(3);
    if (!m_session.isAdmin() &&
        (readerId.toLongLong() != m_session.readerId || userId.toLongLong() != m_session.userId))
        return fail(QString::fromUtf8("只能归还自己的图书。"));
    q.finish();
    for (const auto &lock : QList<QPair<QString, QVariant>>{
             {"SELECT id FROM books WHERE id=? FOR UPDATE", bookId},
             {"SELECT id FROM users WHERE id=? FOR UPDATE", userId},
             {"SELECT id FROM readers WHERE id=? FOR UPDATE", readerId},
             {"SELECT id FROM book_copies WHERE id=? FOR UPDATE", copyId}}) {
        if (!run(q, lock.first, {lock.second}) || !q.next())
            return fail(QString::fromUtf8("锁定归还资料失败，请重试。"));
        q.finish();
    }
    if (!run(q, "SELECT returned_at,due_at,NOW() FROM loans WHERE id=? FOR UPDATE", {loanId}) ||
        !q.next())
        return fail(QString::fromUtf8("读取借阅记录失败。"));
    if (!q.value(0).isNull())
        return fail(QString::fromUtf8("这条记录已经归还，请勿重复办理。"));
    const bool overdue = q.value(1).toDateTime() < q.value(2).toDateTime();
    q.finish();
    if (!run(
            q,
            "UPDATE loans SET returned_at=GREATEST(NOW(),borrowed_at) WHERE id=? AND returned_at IS NULL",
            {loanId}) ||
        q.numRowsAffected() != 1)
        return fail(QString::fromUtf8("归还未保存，请刷新后重试。"));
    q.finish();
    if (!CirculationService::syncBookLocked(db, bookId.value<qint64>(), error))
        return fail(error);
    return finish(
        loanId,
        overdue ? QString::fromUtf8("归还成功，超期记录已保留。实体册是否可借由其在馆状态决定。")
                : QString::fromUtf8("归还成功，借阅历史已保留，可借册数已自动更新。"));
}

LoanResult LoanService::pickup(qint64 reservationId, const QString &barcode) {
    if (!m_session.isAdmin())
        return {false, QString::fromUtf8("预约取书必须由管理员核验。"), 0};
    QString error;
    if (reservationId <= 0)
        return {false, QString::fromUtf8("请选择有效预约。"), 0};
    if (!m_database.open(&error))
        return {false, error, 0};
    QSqlQuery q(m_database.connection());
    q.prepare(
        "SELECT r.reader_no,rs.book_id,c.book_id FROM reservations rs JOIN readers r ON r.id=rs.reader_id JOIN book_copies c ON c.barcode=? WHERE rs.id=?");
    q.addBindValue(barcode.trimmed());
    q.addBindValue(reservationId);
    if (!q.exec() || !q.next() || q.value(1).toLongLong() != q.value(2).toLongLong())
        return {false, QString::fromUtf8("条码不存在，或不是所选预约图书的实体册。"), 0};
    const auto readerNo = q.value(0).toString();
    q.finish();
    return borrow(readerNo, barcode, reservationId);
}

LoanResult LoanService::selfBorrow(const QString &catalogNo) {
    if (m_session.role != "reader")
        return {false, QString::fromUtf8("请用读者账号自助借阅。"), 0};
    QString error;
    if (!m_database.open(&error))
        return {false, error, 0};
    QSqlQuery q(m_database.connection());
    q.prepare(
        "SELECT r.reader_no FROM readers r JOIN users u ON u.id=r.user_id WHERE r.id=? AND r.user_id=? AND u.role='reader' AND u.status='active'");
    q.addBindValue(m_session.readerId);
    q.addBindValue(m_session.userId);
    if (!q.exec() || !q.next())
        return {false, QString::fromUtf8("读者身份失效。"), 0};
    const auto number = q.value(0).toString();
    q.finish();
    q.prepare(
        "SELECT c.barcode FROM book_copies c JOIN books b ON b.id=c.book_id WHERE b.catalog_no=? AND b.status='active' AND c.status='circulating' AND NOT EXISTS(SELECT 1 FROM loans l WHERE l.copy_id=c.id AND l.returned_at IS NULL) ORDER BY c.id LIMIT 1");
    q.addBindValue(catalogNo);
    if (!q.exec() || !q.next())
        return {false, QString::fromUtf8("暂无可借实体册，可提交预约。"), 0};
    const auto barcode = q.value(0).toString();
    q.finish();
    return borrow(number, barcode);
}
