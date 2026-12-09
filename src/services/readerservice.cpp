#include "../core/audit.h"
#include "readerservice.h"
#include "../core/authservice.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QRegularExpression>

static QString readerSqlError(const QSqlQuery &q) {
    if (q.lastError().nativeErrorCode().contains("1062"))
        return QString::fromUtf8("用户名或读者编号已存在，请换一个；账号和资料均未新增。");
    return QString::fromUtf8("数据库操作未完成，请检查连接后重试；本次修改未保存。");
}
bool ReaderService::authorize(QString &error, bool lock) {
    if (!m_database.open(&error))
        return false;
    if (!m_session.isAdmin()) {
        error = QString::fromUtf8("只有管理员可以管理读者。");
        return false;
    }
    QSqlQuery q(m_database.connection());
    q.prepare(QString("SELECT role,status FROM users WHERE id=?") + (lock ? " FOR SHARE" : ""));
    q.addBindValue(m_session.userId);
    if (!q.exec() || !q.next() || q.value(0).toString() != "admin" ||
        q.value(1).toString() != "active") {
        error = QString::fromUtf8("管理员权限已失效，请重新登录。");
        return false;
    }
    return true;
}
ReaderResult ReaderService::fail(const QString &error) {
    m_database.connection().rollback();
    return {false, error, 0, 0};
}
ReaderResult ReaderService::commit(const ReaderRecord &r, const QString &message) {
    if (!Audit::append(m_database.connection(), m_session, "reader.write", QString::number(r.id)))
        return fail("审计写入失败，本次操作未保存；请先启用审计。");
    if (!m_database.connection().commit())
        return fail(QString::fromUtf8("保存未完成，请刷新检查后重试。"));
    return {true, message, r.id, r.userId};
}
bool ReaderService::readerTypes(QVector<QPair<int, QString>> &rows, QString &error) {
    rows.clear();
    if (!authorize(error))
        return false;
    QSqlQuery q(m_database.connection());
    if (!q.exec("SELECT id,name,max_loans,loan_days FROM reader_types ORDER BY id")) {
        error = readerSqlError(q);
        return false;
    }
    while (q.next())
        rows.append({q.value(0).toInt(), QString::fromUtf8("%1（%2 册 / %3 天）")
                                             .arg(q.value(1).toString())
                                             .arg(q.value(2).toInt())
                                             .arg(q.value(3).toInt())});
    return true;
}
bool ReaderService::findReader(const QString &number, ReaderRecord &r, QString &error) {
    if (!authorize(error))
        return false;
    QSqlQuery q(m_database.connection());
    q.prepare(
        "SELECT r.id,r.user_id,u.username,r.reader_no,r.name,r.department,r.email,r.status,u.status,r.reader_type_id,r.valid_until FROM readers r JOIN users u ON u.id=r.user_id WHERE r.reader_no=? AND u.role='reader'");
    q.addBindValue(number);
    if (!q.exec() || !q.next()) {
        error = QString::fromUtf8("读者不存在，请刷新列表。");
        return false;
    }
    r.id = q.value(0).toLongLong();
    r.userId = q.value(1).toLongLong();
    r.username = q.value(2).toString();
    r.readerNo = q.value(3).toString();
    r.name = q.value(4).toString();
    r.department = q.value(5).toString();
    r.email = q.value(6).toString();
    r.status = q.value(7).toString();
    r.accountStatus = q.value(8).toString();
    r.typeId = q.value(9).toInt();
    r.validUntil = q.value(10).toDate();
    return true;
}
bool ReaderService::lockReader(qint64 id, ReaderRecord &r, QString &error) {
    QSqlQuery q(m_database.connection());
    q.prepare("SELECT user_id FROM readers WHERE id=?");
    q.addBindValue(id);
    if (!q.exec() || !q.next()) {
        error = QString::fromUtf8("读者不存在，请刷新列表。");
        return false;
    }
    r.id = id;
    r.userId = q.value(0).toLongLong();
    q.finish();
    q.prepare("SELECT username,role,status FROM users WHERE id=? FOR UPDATE");
    q.addBindValue(r.userId);
    if (!q.exec() || !q.next() || q.value(1).toString() != "reader") {
        error = QString::fromUtf8("该账号不属于可管理的读者账号。");
        return false;
    }
    r.username = q.value(0).toString();
    r.accountStatus = q.value(2).toString();
    q.finish();
    q.prepare("SELECT status,valid_until FROM readers WHERE id=? AND user_id=? FOR UPDATE");
    q.addBindValue(id);
    q.addBindValue(r.userId);
    if (!q.exec() || !q.next()) {
        error = QString::fromUtf8("读者资料已变化，请刷新。");
        return false;
    }
    r.status = q.value(0).toString();
    r.validUntil = q.value(1).toDate();
    if (r.status == "closed") {
        error = QString::fromUtf8("该读者已注销，不能再修改或恢复。");
        return false;
    }
    return true;
}
ReaderResult ReaderService::saveReader(const ReaderRecord &input, const QString &password) {
    ReaderRecord r = input;
    r.username = r.username.trimmed();
    r.readerNo = r.readerNo.trimmed();
    r.name = r.name.trimmed();
    r.department = r.department.trimmed();
    r.email = r.email.trimmed();
    static const QRegularExpression username("^[A-Za-z0-9][A-Za-z0-9_.-]{2,49}$"),
        number("^[A-Za-z0-9][A-Za-z0-9_-]{0,29}$"), email("^[^\\s@]+@[^\\s@]+\\.[^\\s@]+$");
    if (!username.match(r.username).hasMatch() || !number.match(r.readerNo).hasMatch())
        return {
            false,
            QString::fromUtf8(
                "用户名需为 3～50 位字母、数字或 _.-；读者编号需为 1～30 位字母、数字或 _-，首位均为字母或数字。"),
            0, 0};
    if (r.name.isEmpty() || r.department.isEmpty() || r.name.size() > 50 ||
        r.department.size() > 100 || r.email.size() > 120 ||
        (!r.email.isEmpty() && !email.match(r.email).hasMatch()) || r.typeId <= 0 ||
        !r.validUntil.isValid() || r.validUntil < QDate::currentDate())
        return {
            false,
            QString::fromUtf8(
                "请填写姓名、学院／单位、类别及不早于今天的有效期；邮箱可留空，填写时须格式正确。"),
            0, 0};
    if (r.id == 0 && (password.size() < 8 || password.size() > 128 ||
                      !password.contains(QRegularExpression("[A-Za-z]")) ||
                      !password.contains(QRegularExpression("[0-9]"))))
        return {false, QString::fromUtf8("初始密码需为 8～128 个字符，并同时包含字母和数字。"), 0,
                0};
    QString error;
    if (!authorize(error))
        return {false, error, 0, 0};
    const QString hash = r.id == 0 ? AuthService::hashPassword(password) : QString();
    if (r.id == 0 && hash.isEmpty())
        return {false, QString::fromUtf8("密码处理失败，请重试。"), 0, 0};
    if (!m_database.connection().transaction())
        return {false, QString::fromUtf8("无法开始保存，请重试。"), 0, 0};
    if (!authorize(error, true))
        return fail(error);
    if (r.id > 0) {
        ReaderRecord current;
        if (!lockReader(r.id, current, error))
            return fail(error);
        if (r.username != current.username)
            return fail(QString::fromUtf8("现有登录用户名不支持修改。"));
        r.userId = current.userId;
    }
    QSqlQuery q(m_database.connection());
    q.prepare("SELECT max_loans FROM reader_types WHERE id=? FOR SHARE");
    q.addBindValue(r.typeId);
    if (!q.exec() || !q.next())
        return fail(QString::fromUtf8("读者类别不存在，请刷新后重选。"));
    const int maxLoans = q.value(0).toInt();
    q.finish();
    if (r.id > 0) {
        q.prepare("SELECT id FROM loans WHERE reader_id=? AND returned_at IS NULL FOR UPDATE");
        q.addBindValue(r.id);
        if (!q.exec())
            return fail(readerSqlError(q));
        int loans = 0;
        while (q.next())
            ++loans;
        q.finish();
        if (loans > maxLoans)
            return fail(QString::fromUtf8("当前未归还数量超过所选类别上限，请先还书再调整类别。"));
        q.prepare(
            "UPDATE readers SET reader_no=?,name=?,department=?,email=?,reader_type_id=?,valid_until=? WHERE id=?");
        q.addBindValue(r.readerNo);
        q.addBindValue(r.name);
        q.addBindValue(r.department);
        q.addBindValue(r.email);
        q.addBindValue(r.typeId);
        q.addBindValue(r.validUntil);
        q.addBindValue(r.id);
        if (!q.exec())
            return fail(readerSqlError(q));
        return commit(r, QString::fromUtf8("读者资料已修改；账号密码和现有借阅期限保持不变。"));
    }
    q.prepare(
        "INSERT INTO users(username,password_hash,role,status) VALUES(?,?,'reader','active')");
    q.addBindValue(r.username);
    q.addBindValue(hash);
    if (!q.exec())
        return fail(readerSqlError(q));
    q.finish();
    if (!q.exec("SELECT LAST_INSERT_ID()") || !q.next())
        return fail(QString::fromUtf8("无法获取账号编号。"));
    r.userId = q.value(0).toLongLong();
    q.finish();
    q.prepare(
        "INSERT INTO readers(user_id,reader_type_id,reader_no,name,department,email,valid_until) VALUES(?,?,?,?,?,?,?)");
    q.addBindValue(r.userId);
    q.addBindValue(r.typeId);
    q.addBindValue(r.readerNo);
    q.addBindValue(r.name);
    q.addBindValue(r.department);
    q.addBindValue(r.email);
    q.addBindValue(r.validUntil);
    if (!q.exec())
        return fail(readerSqlError(q));
    q.finish();
    if (!q.exec("SELECT LAST_INSERT_ID()") || !q.next())
        return fail(QString::fromUtf8("无法获取读者编号。"));
    r.id = q.value(0).toLongLong();
    q.finish();
    return commit(r, QString::fromUtf8("读者资料和登录账号已一起创建，可以使用刚设置的密码登录。"));
}
ReaderResult ReaderService::setPaused(qint64 id, bool paused) {
    QString error;
    if (!m_database.open(&error))
        return {false, error, 0, 0};
    if (!m_database.connection().transaction())
        return {false, QString::fromUtf8("无法开始修改，请重试。"), 0, 0};
    ReaderRecord r;
    if (!authorize(error, true) || !lockReader(id, r, error))
        return fail(error);
    if (!paused && (r.accountStatus != "active" || r.validUntil < QDate::currentDate()))
        return fail(QString::fromUtf8("账号已停用或读者证已过期，请先处理后再恢复资格。"));
    if ((paused && r.status != "active") || (!paused && r.status != "suspended"))
        return fail(QString::fromUtf8("读者状态已变化，请刷新列表。"));
    QSqlQuery q(m_database.connection());
    q.prepare("UPDATE readers SET status=? WHERE id=?");
    q.addBindValue(paused ? "suspended" : "active");
    q.addBindValue(id);
    if (!q.exec())
        return fail(readerSqlError(q));
    return commit(r, paused ? QString::fromUtf8("借阅资格已暂停。该读者仍可登录查看自己的记录。")
                            : QString::fromUtf8("借阅资格已恢复。"));
}
ReaderResult ReaderService::closeReader(qint64 id) {
    QString gateError;
    if (!m_database.open(&gateError) ||
        !Audit::consume(m_database.connection(), m_session, "reader.close", QString::number(id)))
        return {false, "请再次验证当前管理员身份。", 0, 0};
    QString error;
    if (!m_database.open(&error))
        return {false, error, 0, 0};
    if (!m_database.connection().transaction())
        return {false, QString::fromUtf8("无法开始注销，请重试。"), 0, 0};
    ReaderRecord r;
    if (!authorize(error, true) || !lockReader(id, r, error))
        return fail(error);
    QSqlQuery q(m_database.connection());
    q.prepare("SELECT id FROM loans WHERE reader_id=? AND returned_at IS NULL FOR UPDATE");
    q.addBindValue(id);
    if (!q.exec())
        return fail(readerSqlError(q));
    if (q.next())
        return fail(QString::fromUtf8("该读者还有未归还图书，不能注销。"));
    q.finish();
    q.prepare(
        "SELECT id FROM reservations WHERE reader_id=? AND status IN('waiting','notified') FOR UPDATE");
    q.addBindValue(id);
    if (!q.exec())
        return fail(readerSqlError(q));
    if (q.next())
        return fail(QString::fromUtf8("该读者还有有效预约，请先处理预约后再注销。"));
    q.finish();
    q.prepare("UPDATE readers SET status='closed' WHERE id=?");
    q.addBindValue(id);
    if (!q.exec())
        return fail(readerSqlError(q));
    q.prepare("UPDATE users SET status='disabled' WHERE id=? AND role='reader'");
    q.addBindValue(r.userId);
    if (!q.exec())
        return fail(readerSqlError(q));
    return commit(r, QString::fromUtf8("读者已注销，登录账号已停用；资料和历史记录保留。"));
}
