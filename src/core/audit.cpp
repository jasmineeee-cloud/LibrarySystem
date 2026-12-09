#include "audit.h"
#include "authservice.h"
#include <QSqlQuery>
#include <QMutex>
#include <QHash>
#include <QMutexLocker>
#include <QUuid>
#include <QDateTime>
#include <QRegularExpression>
namespace {
struct Grant {
    qint64 user;
    QString action, object, hash;
    QDateTime expires;
};
QMutex mutex;
QHash<QString, Grant> grants;
bool actor(QSqlDatabase db, const Session &s, bool admin = false) {
    QSqlQuery q(db);
    q.prepare("SELECT role,status FROM users WHERE id=?");
    q.addBindValue(s.userId);
    return s.userId > 0 && (!admin || s.isAdmin()) && q.exec() && q.next() &&
           q.value(0).toString() == s.role && q.value(1).toString() == "active";
}
}
bool Audit::install(QSqlDatabase db, const Session &s) {
    if (!actor(db, s, true))
        return false;
    QSqlQuery q(db);
    return q.exec(
        "CREATE TABLE IF NOT EXISTS audit_log(id BIGINT PRIMARY KEY AUTO_INCREMENT,actor_id BIGINT NOT NULL,action VARCHAR(64) NOT NULL,object_ref VARCHAR(64) NOT NULL,outcome VARCHAR(16) NOT NULL DEFAULT 'success',created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,INDEX idx_audit_time(created_at,id),INDEX idx_audit_actor(actor_id,created_at)) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
}
bool Audit::append(QSqlDatabase db, const Session &s, const QString &a, const QString &o,
                   const QString &outcome) {
    if (!QStringList{"success", "started", "failed", "denied"}.contains(outcome) || !actor(db, s) ||
        !QRegularExpression("^[A-Za-z0-9_.-]{1,64}$").match(a).hasMatch() || o.size() > 64)
        return false;
    QSqlQuery q(db);
    q.prepare("INSERT INTO audit_log(actor_id,action,object_ref,outcome) VALUES(?,?,?,?)");
    q.addBindValue(s.userId);
    q.addBindValue(a);
    q.addBindValue(o);
    q.addBindValue(outcome);
    return q.exec();
}
QString Audit::issue(const Session &s, const QString &password, const QString &a,
                     const QString &o) {
    Database d;
    QString e;
    if (!d.open(&e) || !actor(d.connection(), s, true))
        return {};
    QSqlQuery q(d.connection());
    q.prepare("SELECT password_hash FROM users WHERE id=?");
    q.addBindValue(s.userId);
    if (!q.exec() || !q.next() || !AuthService::verifyPassword(password, q.value(0).toString()))
        return {};
    auto hash = q.value(0).toString();
    QMutexLocker lock(&mutex);
    auto now = QDateTime::currentDateTimeUtc();
    for (auto i = grants.begin(); i != grants.end();)
        if (i->expires < now || i->user == s.userId)
            i = grants.erase(i);
        else
            ++i;
    if (grants.size() >= 256)
        return {};
    auto t = QUuid::createUuid().toString(QUuid::WithoutBraces);
    grants.insert(t, {s.userId, a, o, hash, now.addSecs(60)});
    return t;
}
bool Audit::consume(QSqlDatabase db, const Session &s, const QString &a, const QString &o) {
    Grant g;
    {
        QMutexLocker lock(&mutex);
        auto i = grants.find(s.confirmationToken);
        if (i == grants.end())
            return false;
        g = *i;
        grants.erase(i);
    }
    if (g.user != s.userId || g.action != a || g.object != o ||
        g.expires < QDateTime::currentDateTimeUtc() || !actor(db, s, true))
        return false;
    QSqlQuery q(db);
    q.prepare("SELECT password_hash FROM users WHERE id=?");
    q.addBindValue(s.userId);
    return q.exec() && q.next() && q.value(0).toString() == g.hash;
}
TableData Audit::list(const Session &s, QDate from, QDate to, const QString &a,
                      const QString &user) {
    Database d;
    QString e;
    if (!d.open(&e) || !actor(d.connection(), s, true))
        return {false, "需要有效管理员身份。", {}, {}};
    if (!from.isValid() || !to.isValid() || from > to)
        return {false, "日期范围无效。", {}, {}};
    QSqlQuery q(d.connection());
    QString sql =
        "SELECT id,actor_id,action,object_ref,outcome,created_at FROM audit_log WHERE created_at>=? AND created_at<?";
    QList<QVariant> args = {from, to.addDays(1)};
    if (!a.trimmed().isEmpty()) {
        sql += " AND action=?";
        args << a.trimmed();
    }
    if (!user.trimmed().isEmpty()) {
        bool ok;
        auto id = user.toLongLong(&ok);
        if (!ok)
            return {false, "操作者请输入用户编号。", {}, {}};
        sql += " AND actor_id=?";
        args << id;
    }
    q.prepare(sql + " ORDER BY id DESC LIMIT 200");
    for (auto &v : args)
        q.addBindValue(v);
    if (!q.exec())
        return {false, "审计尚未启用，请先启用。", {}, {}};
    TableData data;
    data.success = true;
    data.headers = {"编号", "操作者编号", "操作类型", "对象编号", "结果", "时间"};
    while (q.next()) {
        QVector<QVariant> row;
        for (int i = 0; i < 6; ++i)
            row << q.value(i);
        data.rows << row;
    }
    data.totalRows = data.rows.size();
    return data;
}
