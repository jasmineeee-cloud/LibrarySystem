#include "authservice.h"
#include <QPasswordDigestor>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <QSqlQuery>
#include <QDate>
#include <QRandomGenerator>
#include "audit.h"

QString AuthService::hashPassword(const QString &password) {
    QByteArray salt;
    for (int i = 0; i < 4; ++i) {
        const quint32 value = QRandomGenerator::system()->generate();
        salt.append(reinterpret_cast<const char *>(&value), sizeof(value));
    }
    const auto hash = QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256,
                                                         password.toUtf8(), salt, 600000, 32);
    if (hash.size() != 32)
        return {};
    return QString("pbkdf2_sha256$600000$%1$%2")
        .arg(QString::fromLatin1(salt.toHex()), QString::fromLatin1(hash.toHex()));
}

bool AuthService::verifyPassword(const QString &password, const QString &encodedHash) {
    const auto fields = encodedHash.split('$');
    if (fields.size() != 4 || fields[0] != "pbkdf2_sha256")
        return false;
    bool parsed = false;
    const int iterations = fields[1].toInt(&parsed);
    static const QRegularExpression saltPattern("^[0-9a-fA-F]{32}$");
    static const QRegularExpression hashPattern("^[0-9a-fA-F]{64}$");
    if (!parsed || iterations < 10000 || iterations > 2000000 ||
        !saltPattern.match(fields[2]).hasMatch() || !hashPattern.match(fields[3]).hasMatch())
        return false;
    const auto salt = QByteArray::fromHex(fields[2].toLatin1());
    const auto expected = QByteArray::fromHex(fields[3].toLatin1());
    const auto actual = QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256,
                                                           password.toUtf8(), salt, iterations, 32);
    if (actual.size() != expected.size())
        return false;
    unsigned char difference = 0;
    for (qsizetype i = 0; i < actual.size(); ++i)
        difference |=
            static_cast<unsigned char>(actual[i]) ^ static_cast<unsigned char>(expected[i]);
    return difference == 0;
}
AuthResult AuthService::authenticate(const QString &username, const QString &password) {
    Database database;
    return authenticateOn(database, username, password);
}
AuthResult AuthService::authenticateOn(Database &database, const QString &username,
                                       const QString &password) {
    AuthResult result;
    const auto name = username.trimmed();
    if (name.isEmpty() && password.isEmpty()) {
        result.success = true;
        result.session.role = "guest";
        result.session.username = "guest";
        result.session.displayName = QString::fromUtf8("游客");
        return result;
    }
    if (name.isEmpty() || password.isEmpty()) {
        result.message = QString::fromUtf8("请输入用户名和密码。");
        return result;
    }
    if (name.size() > 50 || password.size() > 256) {
        result.message = QString::fromUtf8("用户名或密码长度超出允许范围。");
        return result;
    }
    if (!database.open(&result.message))
        return result;
    QSqlQuery q(database.connection());
    q.prepare(
        "SELECT u.id,u.username,u.password_hash,u.role,u.status,r.id,r.name,r.status,r.valid_until FROM users u LEFT JOIN readers r ON r.user_id=u.id WHERE u.username=?");
    q.addBindValue(name);
    if (!q.exec()) {
        result.message = QString::fromUtf8("账号查询失败，请检查数据库连接后重试。");
        return result;
    }
    if (!q.next()) {
        result.message = QString::fromUtf8("用户名或密码不正确。");
        return result;
    }
    if (!verifyPassword(password, q.value(2).toString())) {
        result.message = QString::fromUtf8("用户名或密码不正确。");
        return result;
    }
    if (q.value(4).toString() != "active") {
        result.message = QString::fromUtf8("该账号已停用，请联系管理员。");
        return result;
    }
    result.session.userId = q.value(0).toLongLong();
    result.session.username = q.value(1).toString();
    result.session.role = q.value(3).toString();
    if (result.session.role != "admin" && result.session.role != "reader") {
        result.message = QString::fromUtf8("账号角色配置无效。");
        return result;
    }
    if (!result.session.isAdmin()) {
        const auto readerStatus = q.value(7).toString();
        if (q.value(5).isNull() || (readerStatus != "active" && readerStatus != "suspended") ||
            q.value(8).toDate() < QDate::currentDate()) {
            result.message = QString::fromUtf8("读者资料未启用或已过期，请联系管理员。");
            return result;
        }
        result.session.readerId = q.value(5).toLongLong();
        result.session.displayName = q.value(6).toString();
    } else
        result.session.displayName = QString::fromUtf8("图书管理员");
    result.success = true;
    return result;
}

PasswordResult AuthService::changePassword(const Session &session, const QString &oldPassword,
                                           const QString &newPassword,
                                           const QString &confirmation) {
    if (oldPassword.isEmpty() || oldPassword.size() > 256)
        return {false, QString::fromUtf8("请输入原密码。")};
    if (newPassword != confirmation)
        return {false, QString::fromUtf8("两次输入的新密码不一致。")};
    if (newPassword.size() < 8 || newPassword.size() > 128 ||
        !QRegularExpression("[A-Za-z]").match(newPassword).hasMatch() ||
        !QRegularExpression("[0-9]").match(newPassword).hasMatch())
        return {false, QString::fromUtf8("新密码需为 8～128 位，同时包含英文字母和数字。")};
    if (newPassword == oldPassword)
        return {false, QString::fromUtf8("新密码不能与原密码相同。")};
    Database database;
    QString error;
    if (!database.open(&error))
        return {false, error};
    auto db = database.connection();
    QSqlQuery q(db);
    q.prepare("SELECT password_hash,role,status FROM users WHERE id=?");
    q.addBindValue(session.userId);
    if (!q.exec() || !q.next() || q.value(1).toString() != session.role ||
        q.value(2).toString() != "active" || (session.role != "admin" && session.role != "reader"))
        return {false, QString::fromUtf8("账号权限已失效，请重新登录。")};
    const QString previousHash = q.value(0).toString();
    q.finish();
    if (!verifyPassword(oldPassword, previousHash))
        return {false, QString::fromUtf8("原密码不正确，未修改密码。")};
    // Expensive hashing runs before taking database locks, on the dialog's worker thread.
    const auto replacement = hashPassword(newPassword);
    if (replacement.isEmpty())
        return {false, QString::fromUtf8("密码处理失败，请重试。")};
    if (!db.transaction())
        return {false, QString::fromUtf8("无法开始保存，请重试。")};
    auto fail = [&](const QString &message) -> PasswordResult {
        db.rollback();
        return {false, message};
    };
    q.prepare("SELECT password_hash,role,status FROM users WHERE id=? FOR UPDATE");
    q.addBindValue(session.userId);
    if (!q.exec() || !q.next() || q.value(1).toString() != session.role ||
        q.value(2).toString() != "active")
        return fail(QString::fromUtf8("账号权限已失效，请重新登录。"));
    if (q.value(0).toString() != previousHash)
        return fail(QString::fromUtf8("密码已被另一个操作修改，请重新登录后再试。"));
    q.finish();
    if (!session.isAdmin()) {
        q.prepare(
            "SELECT id,status,valid_until,CURRENT_DATE() FROM readers WHERE user_id=? FOR SHARE");
        q.addBindValue(session.userId);
        if (!q.exec() || !q.next() || q.value(0).toLongLong() != session.readerId ||
            (q.value(1).toString() != "active" && q.value(1).toString() != "suspended") ||
            q.value(2).toDate() < q.value(3).toDate())
            return fail(QString::fromUtf8("读者身份或有效期已失效，请联系管理员。"));
        q.finish();
    }
    q.prepare("UPDATE users SET password_hash=? WHERE id=? AND password_hash=?");
    q.addBindValue(replacement);
    q.addBindValue(session.userId);
    q.addBindValue(previousHash);
    if (!q.exec() || q.numRowsAffected() != 1)
        return fail(QString::fromUtf8("密码未保存，请重新登录后确认。"));
    q.finish();
    if (!Audit::append(db, session, "password.change", QString::number(session.userId)))
        return fail("审计未启用或写入失败，操作回滚。");
    if (!db.commit())
        return fail(QString::fromUtf8("提交失败，请重新登录确认密码。"));
    return {true, QString::fromUtf8("密码修改成功，请使用新密码重新登录。")};
}
