#include "../core/audit.h"
#include "revisionservice.h"
#include "../core/authservice.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QSqlRecord>
#include <QRegularExpression>
#include <QUrl>
#include <QDate>

namespace {
bool run(QSqlQuery &q, const QString &sql, const QList<QVariant> &values = {}) {
    if (!q.prepare(sql))
        return false;
    for (const auto &v : values)
        q.addBindValue(v);
    return q.exec();
}
QString sqlError(const QSqlQuery &q) {
    if (q.lastError().nativeErrorCode().contains("1062"))
        return "名称或账号已存在，本次未保存。";
    if (q.lastError().nativeErrorCode().contains("1451"))
        return "仍有关联记录，不能删除。";
    return "数据库操作未完成，请刷新重试。";
}
QStringList fields(const QString &kind) {
    if (kind == "book_extra")
        return {"price", "page_count", "remarks"};
    if (kind == "reader_extra")
        return {"gender", "phone", "address", "card_date", "remarks"};
    if (kind == "contact")
        return {"gender", "phone", "address", "email", "remarks"};
    if (kind == "category_extra")
        return {"keywords", "remarks"};
    if (kind == "loan_extra")
        return {"remarks"};
    if (kind == "reader_type")
        return {"name",         "max_loans",    "loan_days",
                "max_renewals", "renewal_days", "max_reservations",
                "valid_years",  "fine_rate",    "remarks"};
    if (kind == "announcement")
        return {"title", "body", "department"};
    if (kind == "source")
        return {"name", "url", "allowed_users", "allowed_ips", "enabled"};
    return {};
}
QString table(const QString &kind) {
    if (kind == "loan_extra")
        return "loans";
    if (kind == "book_extra")
        return "books";
    if (kind == "reader_extra" || kind == "contact")
        return "readers";
    if (kind == "category_extra")
        return "book_categories";
    if (kind == "reader_type")
        return "reader_types";
    if (kind == "announcement")
        return "announcements";
    if (kind == "source")
        return "library_sources";
    return {};
}
}
bool RevisionService::authorize(QString &error, bool admin) {
    if (!m_database.open(&error))
        return false;
    if (m_session.isGuest()) {
        if (!admin)
            return true;
        error = "游客没有管理权限。";
        return false;
    }
    QSqlQuery q(m_database.connection());
    if (!run(q, "SELECT role,status FROM users WHERE id=?", {m_session.userId}) || !q.next() ||
        q.value(0).toString() != m_session.role || q.value(1).toString() != "active" ||
        (admin && !m_session.isAdmin())) {
        error = "账号权限不足或已停用，请重新登录。";
        return false;
    }
    q.finish();
    if (!m_session.isAdmin()) {
        if (m_session.role != "reader" ||
            !run(q, "SELECT id,status,valid_until,CURRENT_DATE() FROM readers WHERE user_id=?",
                 {m_session.userId}) ||
            !q.next() || q.value(0).toLongLong() != m_session.readerId ||
            q.value(1).toString() == "closed" || q.value(2).toDate() < q.value(3).toDate()) {
            error = "读者权限已失效。";
            return false;
        }
    }
    return true;
}
TableData RevisionService::query(const QString &sql, const QStringList &headers,
                                 const QList<QVariant> &args) {
    TableData result;
    result.headers = headers;
    QSqlQuery q(m_database.connection());
    if (!run(q, sql, args)) {
        result.error = sqlError(q);
        return result;
    }
    const auto metadata = q.record();
    if (metadata.count() != headers.size()) {
        result.error = "结果字段数与页面定义不一致。";
        return result;
    }
    while (q.next()) {
        QVector<QVariant> row;
        for (int i = 0; i < headers.size(); ++i)
            row << q.value(i);
        result.rows << row;
    }
    result.success = true;
    return result;
}
TableData RevisionService::list(const QString &kind) {
    QString error;
    if (!authorize(error, kind == "reader_types" || kind == "accounts_full" ||
                              kind == "sources_manage" || kind == "department"))
        return {false, error, {}, {}};
    if (kind == "reader_types")
        return query(
            "SELECT id,name,max_loans,loan_days,max_renewals,renewal_days,max_reservations,valid_years,fine_rate,remarks FROM reader_types ORDER BY id",
            {"类别编号", "类别名称", "借阅上限", "借期天数", "续借上限", "续借天数", "预约上限",
             "默认有效年数", "每日罚金（元）", "备注"});
    if (kind == "accounts_full")
        return query(
            "SELECT id,username,CASE role WHEN 'admin' THEN '管理员' ELSE '读者' END,CASE status WHEN 'active' THEN '启用' ELSE '锁定' END FROM users ORDER BY id",
            {"账号编号", "用户名", "角色", "状态"});
    if (kind == "announcements") {
        const QString select =
            "SELECT CAST(id AS CHAR),title,CASE WHEN department='' THEN '全馆公开' ELSE department END,created_at,body FROM announcements ";
        if (m_session.isAdmin())
            return query(select + "ORDER BY id DESC",
                         {"编号", "标题", "学院范围", "发布时间", "内容"});
        if (m_session.isGuest())
            return query(select + "WHERE department='' ORDER BY id DESC",
                         {"编号", "标题", "学院范围", "发布时间", "内容"});
        return query(
            select +
                "WHERE department='' OR department=(SELECT department FROM readers WHERE id=?) ORDER BY id DESC",
            {"编号", "标题", "学院范围", "发布时间", "内容"}, {m_session.readerId});
    }
    if (kind == "messages") {
        if (m_session.isGuest())
            return {false, "请登录后查看自己的消息。", {}, {}};
        return query(
            "SELECT CAST(id AS CHAR),title,body,CASE is_read WHEN 0 THEN '未读' ELSE '已读' END,created_at FROM messages WHERE user_id=? ORDER BY id DESC",
            {"编号", "标题", "内容", "状态", "发送时间"}, {m_session.userId});
    }
    if (kind == "sources_manage")
        return query(
            "SELECT id,name,url,allowed_users,allowed_ips,enabled FROM library_sources ORDER BY id",
            {"编号", "外馆名称", "接口 URL", "允许账号（*为全部）", "允许本机 IP（*为全部）",
             "启用"});
    if (kind == "sources")
        return query("SELECT id,name FROM library_sources WHERE enabled=1 ORDER BY id",
                     {"编号", "外馆名称"});
    if (kind == "department")
        return query(
            "SELECT r.department,COUNT(*),COUNT(DISTINCT r.id),SUM(GREATEST(CEIL(TIMESTAMPDIFF(SECOND,l.due_at,NOW())/86400),1)*l.fine_rate) FROM loans l JOIN readers r ON r.id=l.reader_id WHERE l.returned_at IS NULL AND l.due_at<NOW() GROUP BY r.department ORDER BY r.department",
            {"学院／单位", "超期册数", "超期读者数", "当前应计罚金（元）"});
    return {false, "页面不存在。", {}, {}};
}
QVariantMap RevisionService::form(const QString &kind, qint64 id, QString &error) {
    if (!authorize(error, kind != "contact"))
        return {};
    if (kind == "contact") {
        if (m_session.isGuest()) {
            error = "请先登录。";
            return {};
        }
        id = m_session.readerId;
    }
    if (kind == "account") {
        if (id == 0)
            return {{"username", ""}, {"password", ""}, {"confirmation", ""}, {"status", "active"}};
        QSqlQuery q(m_database.connection());
        if (!run(q, "SELECT username,status FROM users WHERE id=?", {id}) || !q.next()) {
            error = "账号不存在。";
            return {};
        }
        return {{"username", q.value(0)},
                {"status", q.value(1)},
                {"password", ""},
                {"confirmation", ""}};
    }
    const auto columns = fields(kind);
    if (columns.isEmpty()) {
        error = "未知表单。";
        return {};
    }
    QVariantMap values;
    for (const auto &column : columns)
        values[column] = "";
    if (kind == "reader_type") {
        values["max_loans"] = 5;
        values["loan_days"] = 30;
        values["max_renewals"] = 1;
        values["renewal_days"] = 15;
        values["max_reservations"] = 3;
        values["valid_years"] = 2;
        values["fine_rate"] = "0.10";
    }
    if (kind == "source") {
        values["allowed_users"] = "*";
        values["allowed_ips"] = "127.0.0.1,::1";
        values["enabled"] = 1;
    }
    if (id <= 0)
        return values;
    QSqlQuery q(m_database.connection());
    if (!run(q, "SELECT " + columns.join(',') + " FROM " + table(kind) + " WHERE id=?", {id}) ||
        !q.next()) {
        error = "记录不存在。";
        return {};
    }
    for (int i = 0; i < columns.size(); ++i)
        values[columns[i]] = q.value(i);
    return values;
}
RevisionResult RevisionService::fail(const QString &error) {
    m_database.connection().rollback();
    return {false, error, 0};
}
RevisionResult RevisionService::save(const QString &kind, qint64 id, const QVariantMap &input) {
    QString error;
    if (!authorize(error, kind != "contact"))
        return {false, error, 0};
    if (m_session.isGuest())
        return {false, "游客不能修改数据。", 0};
    if (kind == "account" && id > 0 &&
        (!input.value("password").toString().isEmpty() ||
         input.value("status").toString() == "disabled") &&
        !Audit::consume(m_database.connection(), m_session, "account.protect", QString::number(id)))
        return {false, "请再次验证管理员身份。", 0};
    auto values = input;
    const auto columns = fields(kind);
    const auto target = table(kind);
    QString hash;
    if (kind == "account") {
        const QString username = values.value("username").toString().trimmed(),
                      password = values.value("password").toString();
        values["username"] = username;
        if (!QRegularExpression("^[A-Za-z0-9][A-Za-z0-9_.-]{2,49}$").match(username).hasMatch())
            return {false, "用户名须为3～50位字母、数字或 _.-。", 0};
        if (password != values.value("confirmation").toString())
            return {false, "两次密码不一致。", 0};
        if (id == 0 || !password.isEmpty()) {
            if (password.size() < 8 || password.size() > 128 ||
                !password.contains(QRegularExpression("[A-Za-z]")) ||
                !password.contains(QRegularExpression("[0-9]")))
                return {false, "密码需8～128位，并包含英文字母和数字。", 0};
            hash = AuthService::hashPassword(password);
            if (hash.isEmpty())
                return {false, "密码处理失败。", 0};
        }
        if (values.value("status").toString() != "active" &&
            values.value("status").toString() != "disabled")
            return {false, "账号状态无效。", 0};
    } else {
        if (columns.isEmpty())
            return {false, "未知表单。", 0};
        for (const auto &column : columns) {
            if (values.value(column).toString().size() >
                (column == "body"                                   ? 10000
                 : column == "url" || column.startsWith("allowed_") ? 1000
                 : column == "title"                                ? 150
                                                                    : 255))
                return {false, "字段内容过长。", 0};
        }
        if ((kind == "reader_type" || kind == "source") &&
            (values.value("name").toString().trimmed().isEmpty() ||
             values.value("name").toString().size() > 50))
            return {false, "名称需为1～50个字符。", 0};
        if (kind == "book_extra") {
            for (const auto &key : QStringList{"price", "page_count"})
                if (!values.value(key).toString().isEmpty()) {
                    bool ok = false;
                    double n = values.value(key).toString().toDouble(&ok);
                    if (!ok || n < 0 || n > (key == "price" ? 99999999.99 : 1000000) ||
                        (key == "page_count" && (n < 1 || n != int(n))))
                        return {false, "价格或页数无效，未知时请留空。", 0};
                } else
                    values[key] = QVariant();
        }
        if (kind == "reader_extra" || kind == "contact") {
            if (!QStringList{"未填写", "男", "女", "其他"}.contains(
                    values.value("gender").toString()))
                return {false, "性别请选择未填写、男、女或其他。", 0};
            if (values.value("phone").toString().size() > 30 ||
                (!values.value("phone").toString().isEmpty() &&
                 !QRegularExpression("^[0-9+() -]{3,30}$")
                      .match(values.value("phone").toString())
                      .hasMatch()))
                return {false, "联系电话格式不正确。", 0};
            if (kind == "contact" && !values.value("email").toString().isEmpty() &&
                !QRegularExpression("^[^\\s@]+@[^\\s@]+\\.[^\\s@]+$")
                     .match(values.value("email").toString())
                     .hasMatch())
                return {false, "邮箱格式无效。", 0};
            if (kind == "reader_extra") {
                if (values.value("card_date").toString().isEmpty())
                    values["card_date"] = QVariant();
                else if (!QDate::fromString(values.value("card_date").toString(), Qt::ISODate)
                              .isValid())
                    return {false, "办证日期使用 yyyy-MM-dd，未知可留空。", 0};
            }
        }
        if (kind == "reader_type") {
            for (const auto &key : QStringList{"max_loans", "loan_days", "max_renewals",
                                               "renewal_days", "max_reservations", "valid_years"}) {
                bool ok = false;
                int n = values.value(key).toString().toInt(&ok);
                if (!ok || n < (key == "max_renewals" ? 0 : 1) || n > 1000)
                    return {false, "读者类别数量和期限须为有效整数（1～1000；续借次数可为0）。", 0};
            }
            bool ok = false;
            const auto fine = values.value("fine_rate").toString().toDouble(&ok);
            if (!ok || fine < 0 || fine > 1000)
                return {false, "每日罚金须在0～1000元之间。", 0};
        }
        if (kind == "announcement" && (values.value("title").toString().trimmed().isEmpty() ||
                                       values.value("body").toString().trimmed().isEmpty() ||
                                       values.value("department").toString().size() > 100))
            return {false, "请填写公告标题和内容；学院范围可留空表示全馆公开。", 0};
        if (kind == "source") {
            const QUrl url(values.value("url").toString());
            if (!url.isValid() || url.host().isEmpty() ||
                (url.scheme() != "http" && url.scheme() != "https") || !url.userInfo().isEmpty())
                return {false, "请填写不含密码的 HTTP/HTTPS JSON 接口 URL。", 0};
            if (values.value("allowed_ips").toString().trimmed().isEmpty() ||
                values.value("allowed_users").toString().trimmed().isEmpty())
                return {false, "访问范围不能为空，可填*表示全部。", 0};
        }
    }
    auto db = m_database.connection();
    QSqlQuery q(db);
    if (!q.exec("SET TRANSACTION ISOLATION LEVEL READ COMMITTED") || !db.transaction())
        return {false, "无法开始保存。", 0};
    if (!q.exec("SELECT version FROM schema_info WHERE id=1 FOR UPDATE") || !q.next())
        return fail("无法锁定管理操作。");
    q.finish();
    if (!authorize(error, kind != "contact"))
        return fail(error);
    if (kind == "contact")
        id = m_session.readerId;
    if (kind == "account") {
        if (id > 0) {
            if (!run(q, "SELECT role,status FROM users WHERE id=? FOR UPDATE", {id}) || !q.next())
                return fail("账号不存在。");
            const bool admin = q.value(0).toString() == "admin";
            q.finish();
            if (admin && values["status"].toString() == "disabled") {
                if (id == m_session.userId)
                    return fail("不能锁定当前管理员自己。");
                if (!q.exec("SELECT COUNT(*) FROM users WHERE role='admin' AND status='active'") ||
                    !q.next() || q.value(0).toInt() <= 1)
                    return fail("必须保留至少一名启用管理员。");
                q.finish();
            }
            QString sql = "UPDATE users SET username=?,status=?";
            QList<QVariant> args = {values["username"], values["status"]};
            if (!hash.isEmpty()) {
                sql += ",password_hash=?";
                args << hash;
            }
            sql += " WHERE id=?";
            args << id;
            if (!run(q, sql, args))
                return fail(sqlError(q));
        } else {
            if (!run(q,
                     "INSERT INTO users(username,password_hash,role,status) VALUES(?,?,'admin',?)",
                     {values["username"], hash, values["status"]}))
                return fail(sqlError(q));
            q.finish();
            q.exec("SELECT LAST_INSERT_ID()");
            q.next();
            id = q.value(0).toLongLong();
        }
    } else {
        if (id > 0) {
            if (!run(q, "SELECT id FROM " + target + " WHERE id=? FOR UPDATE", {id}) || !q.next())
                return fail("记录已不存在。");
            q.finish();
        }
        if (kind == "contact") {
            if (!run(q, "SELECT user_id FROM readers WHERE id=?", {id}) || !q.next() ||
                q.value(0).toLongLong() != m_session.userId)
                return fail("只能修改自己的联系资料。");
            q.finish();
        }
        if (kind == "reader_type" && id > 0) {
            if (!run(
                    q,
                    "SELECT MAX(n) FROM (SELECT COUNT(*) n FROM loans l JOIN readers r ON r.id=l.reader_id WHERE r.reader_type_id=? AND l.returned_at IS NULL GROUP BY r.id) counts",
                    {id}) ||
                !q.next())
                return fail("无法检查借阅限额。");
            if (q.value(0).toInt() > values["max_loans"].toInt())
                return fail("已有读者借阅量超过新上限，请先归还再调低。");
            q.finish();
        }
        QStringList assignments, placeholders;
        QList<QVariant> args;
        for (const auto &column : columns) {
            assignments << column + "=?";
            placeholders << "?";
            args << values.value(column);
        }
        if (id > 0) {
            args << id;
            if (!run(q, "UPDATE " + target + " SET " + assignments.join(',') + " WHERE id=?", args))
                return fail(sqlError(q));
        } else {
            if (kind != "reader_type" && kind != "announcement" && kind != "source")
                return fail("请先登记主体资料，再填写补充字段。");
            QStringList insertColumns = columns;
            if (kind == "reader_type") {
                if (!q.exec("SELECT COALESCE(MAX(id),0)+1 FROM reader_types") || !q.next())
                    return fail("无法分配编号。");
                id = q.value(0).toLongLong();
                q.finish();
                insertColumns.prepend("id");
                placeholders.prepend("?");
                args.prepend(id);
            }
            if (kind == "announcement") {
                insertColumns << "author_id";
                placeholders << "?";
                args << m_session.userId;
            }
            if (!run(q,
                     "INSERT INTO " + target + "(" + insertColumns.join(',') + ") VALUES(" +
                         placeholders.join(',') + ")",
                     args))
                return fail(sqlError(q));
            q.finish();
            if (kind != "reader_type") {
                if (!q.exec("SELECT LAST_INSERT_ID()") || !q.next())
                    return fail("无法读取编号。");
                id = q.value(0).toLongLong();
            }
        }
    }
    q.finish();
    if (!Audit::append(db, m_session, kind + ".write", QString::number(id)))
        return fail("审计未启用或写入失败，操作回滚。");
    if (!db.commit())
        return fail("提交未完成，请刷新确认。");
    return {true, "保存成功。", id};
}
RevisionResult RevisionService::remove(const QString &kind, qint64 id) {
    QString error;
    if (!authorize(error, true))
        return {false, error, 0};
    if (kind == "account" &&
        !Audit::consume(m_database.connection(), m_session, "account.remove", QString::number(id)))
        return {false, "请再次验证管理员身份。", 0};
    auto db = m_database.connection();
    if (!db.transaction())
        return {false, "无法开始操作。", 0};
    QSqlQuery q(db);
    if (!q.exec("SELECT version FROM schema_info WHERE id=1 FOR UPDATE") || !q.next())
        return fail("无法锁定操作。");
    q.finish();
    if (!authorize(error, true))
        return fail(error);
    if (kind == "account") {
        if (id == m_session.userId)
            return fail("不能注销当前管理员自己。");
        if (!run(q, "SELECT role,status FROM users WHERE id=? FOR UPDATE", {id}) || !q.next())
            return fail("账号不存在。");
        const bool admin = q.value(0).toString() == "admin",
                   active = q.value(1).toString() == "active";
        q.finish();
        if (admin && active) {
            q.exec("SELECT COUNT(*) FROM users WHERE role='admin' AND status='active'");
            q.next();
            if (q.value(0).toInt() <= 1)
                return fail("必须保留至少一名启用管理员。");
            q.finish();
        }
        if (!admin) {
            if (!run(
                    q,
                    "SELECT COUNT(*) FROM loans l JOIN readers r ON r.id=l.reader_id WHERE r.user_id=? AND l.returned_at IS NULL",
                    {id}) ||
                !q.next() || q.value(0).toInt() > 0)
                return fail("读者还有未归还图书。");
            q.finish();
            if (!run(
                    q,
                    "SELECT COUNT(*) FROM reservations s JOIN readers r ON r.id=s.reader_id WHERE r.user_id=? AND s.status IN('waiting','notified')",
                    {id}) ||
                !q.next() || q.value(0).toInt() > 0)
                return fail("读者还有有效预约。");
            q.finish();
            if (!run(q, "UPDATE readers SET status='closed' WHERE user_id=?", {id}))
                return fail(sqlError(q));
        }
        if (!run(q, "UPDATE users SET status='disabled' WHERE id=?", {id}))
            return fail(sqlError(q));
    } else {
        const auto target = table(kind);
        if (kind != "reader_type" && kind != "announcement" && kind != "source")
            return fail("不支持此删除操作。");
        if (!run(q, "DELETE FROM " + target + " WHERE id=?", {id}) || q.numRowsAffected() != 1)
            return fail(sqlError(q));
    }
    q.finish();
    if (!Audit::append(db, m_session, kind + ".write", QString::number(id)))
        return fail("审计未启用或写入失败，操作回滚。");
    if (!db.commit())
        return fail("保存失败。");
    return {true, kind == "account" ? "账号已停用并保留历史。" : "删除成功。", id};
}
RevisionResult RevisionService::remind(qint64 loanId) {
    QString error;
    if (!authorize(error, true))
        return {false, error, 0};
    QSqlQuery q(m_database.connection());
    if (!run(
            q,
            "SELECT r.user_id,b.title,c.barcode,l.due_at,GREATEST(CEIL(TIMESTAMPDIFF(SECOND,l.due_at,NOW())/86400),1)*l.fine_rate FROM loans l JOIN readers r ON r.id=l.reader_id JOIN book_copies c ON c.id=l.copy_id JOIN books b ON b.id=c.book_id WHERE l.id=? AND l.returned_at IS NULL AND l.due_at<NOW()",
            {loanId}) ||
        !q.next())
        return {false, "该记录不是超期未还借阅。", 0};
    const auto user = q.value(0);
    const QString body =
        QString("《%1》（%2）应于%3归还，当前演示应计罚金%4元，请尽快还书。")
            .arg(q.value(1).toString(), q.value(2).toString(),
                 q.value(3).toDateTime().toString("yyyy-MM-dd HH:mm"), q.value(4).toString());
    q.finish();
    auto db = m_database.connection();
    if (!db.transaction())
        return {false, "无法开始操作。", 0};
    if (!run(q, "INSERT INTO messages(user_id,title,body) VALUES(?,'超期催还',?)", {user, body}))
        return fail(sqlError(q));
    q.finish();
    if (!Audit::append(db, m_session, "message.remind", QString::number(loanId)) || !db.commit())
        return fail("审计或提交失败，操作回滚。");
    return {true, "已发送站内催还消息，不发送短信或邮件。", loanId};
}
RevisionResult RevisionService::publishDepartment(const QString &department) {
    QString error;
    if (!authorize(error, true))
        return {false, error, 0};
    QSqlQuery q(m_database.connection());
    if (!run(
            q,
            "SELECT COUNT(*),COUNT(DISTINCT r.id) FROM loans l JOIN readers r ON r.id=l.reader_id WHERE r.department=? AND l.returned_at IS NULL AND l.due_at<NOW()",
            {department}) ||
        !q.next())
        return {false, "统计失败。", 0};
    const auto text =
        QString(
            "发布时统计：%1有%2名读者、%3册图书超期未还。请本院读者在我的借阅查看自己的详情并及时归还。此为发布时快照。")
            .arg(department)
            .arg(q.value(1).toInt())
            .arg(q.value(0).toInt());
    return save(
        "announcement", 0,
        {{"title", department + "借阅超期通报"}, {"body", text}, {"department", department}});
}

RevisionResult RevisionService::markRead(qint64 id) {
    QString error;
    if (!authorize(error) || m_session.isGuest())
        return {false, error.isEmpty() ? "请先登录。" : error, 0};
    QSqlQuery q(m_database.connection());
    q.prepare("UPDATE messages SET is_read=1 WHERE id=? AND user_id=?");
    q.addBindValue(id);
    q.addBindValue(m_session.userId);
    if (!q.exec())
        return {false, "标记失败。", 0};
    return {true, "仅将自己的消息标记为已读。", id};
}
RevisionResult RevisionService::lockOverdue(qint64 loanId) {
    QString error;
    if (!authorize(error, true))
        return {false, error, 0};
    auto db = m_database.connection();
    if (!Audit::consume(db, m_session, "account.lockoverdue", QString::number(loanId)))
        return {false, "请再次验证管理员身份。", 0};
    if (!db.transaction())
        return {false, "无法开始操作。", 0};
    QSqlQuery q(db);
    q.prepare(
        "UPDATE users u JOIN readers r ON r.user_id=u.id JOIN loans l ON l.reader_id=r.id SET u.status='disabled' WHERE l.id=? AND l.returned_at IS NULL AND l.due_at<NOW() AND u.role='reader'");
    q.addBindValue(loanId);
    if (!q.exec() || q.numRowsAffected() < 1)
        return fail("账号锁定失败，记录不是超期未还或账号已经锁定。");
    q.finish();
    if (!Audit::append(db, m_session, "account.lockoverdue", QString::number(loanId)) ||
        !db.commit())
        return fail("审计或提交失败，操作回滚。");
    return {true, "超期读者账号已锁定；可在账号维护中解锁。", loanId};
}
TableData RevisionService::advancedCatalog(const QVariantMap &filter) {
    QString error;
    if (!authorize(error))
        return {false, error, {}, {}};
    QString sql =
        "SELECT v.catalog_no,v.title,v.author,v.category,v.publisher,v.total_copies,v.available_copies,v.borrowed_copies,'在馆',b.price,b.publication_date,b.page_count,b.remarks FROM v_book_catalog v JOIN books b ON b.id=v.book_id WHERE v.status='active'";
    QList<QVariant> args;
    const auto keyword = filter.value("keyword").toString().trimmed();
    if (!keyword.isEmpty()) {
        sql +=
            " AND (v.title LIKE ? OR v.catalog_no LIKE ? OR v.author LIKE ? OR b.keywords LIKE ?)";
        for (int i = 0; i < 4; ++i)
            args << "%" + keyword + "%";
    }
    for (const auto &key : QStringList{"publisher", "category"})
        if (!filter.value(key).toString().trimmed().isEmpty()) {
            sql += " AND v." + key + " LIKE ?";
            args << "%" + filter.value(key).toString().trimmed() + "%";
        }
    bool hasMin = !filter.value("min_price").toString().isEmpty(),
         hasMax = !filter.value("max_price").toString().isEmpty();
    double min = 0, max = 0;
    bool ok = true;
    if (hasMin) {
        min = filter.value("min_price").toString().toDouble(&ok);
        if (!ok || min < 0)
            return {false, "最低价格无效。", {}, {}};
        sql += " AND b.price>=?";
        args << QString::number(min, 'f', 2);
    }
    if (hasMax) {
        max = filter.value("max_price").toString().toDouble(&ok);
        if (!ok || max < 0 || (hasMin && min > max))
            return {false, "最高价格无效或小于最低价格。", {}, {}};
        sql += " AND b.price<=?";
        args << QString::number(max, 'f', 2);
    }
    const auto start = filter.value("published_from").toString(),
               end = filter.value("published_to").toString();
    if (!start.isEmpty() || !end.isEmpty()) {
        auto from = QDate::fromString(start, Qt::ISODate), to = QDate::fromString(end, Qt::ISODate);
        if (!from.isValid() || !to.isValid() || from > to)
            return {false, "出版日期请填写有效的起止 yyyy-MM-dd。", {}, {}};
        sql += " AND b.publication_date>=? AND b.publication_date<=?";
        args << from << to;
    }
    return query(sql + " ORDER BY v.book_id",
                 {"图书编号", "书名", "作者", "分类", "出版社", "登记册数", "可借册数", "借出册数",
                  "状态", "价格（元）", "出版日期", "页数", "备注"},
                 args);
}
