#include "authservice.h"
#include <QPasswordDigestor>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <QSqlQuery>
#include <QDate>
#include <QRandomGenerator>

QString AuthService::hashPassword(const QString &password) {
    QByteArray salt;
    for(int i=0;i<4;++i){const quint32 value=QRandomGenerator::system()->generate();salt.append(reinterpret_cast<const char*>(&value),sizeof(value));}
    const auto hash=QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256,password.toUtf8(),salt,600000,32);
    if(hash.size()!=32)return {};
    return QString("pbkdf2_sha256$600000$%1$%2").arg(QString::fromLatin1(salt.toHex()),QString::fromLatin1(hash.toHex()));
}

bool AuthService::verifyPassword(const QString &password, const QString &encodedHash) {
    const auto fields=encodedHash.split('$');
    if(fields.size()!=4 || fields[0]!="pbkdf2_sha256")return false;
    bool parsed=false;
    const int iterations=fields[1].toInt(&parsed);
    static const QRegularExpression saltPattern("^[0-9a-fA-F]{32}$");
    static const QRegularExpression hashPattern("^[0-9a-fA-F]{64}$");
    if(!parsed || iterations<10000 || iterations>2000000 || !saltPattern.match(fields[2]).hasMatch() || !hashPattern.match(fields[3]).hasMatch())return false;
    const auto salt=QByteArray::fromHex(fields[2].toLatin1());
    const auto expected=QByteArray::fromHex(fields[3].toLatin1());
    const auto actual=QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256,password.toUtf8(),salt,iterations,32);
    if(actual.size()!=expected.size())return false;
    unsigned char difference=0;
    for(qsizetype i=0;i<actual.size();++i)difference|=static_cast<unsigned char>(actual[i])^static_cast<unsigned char>(expected[i]);
    return difference==0;
}
AuthResult AuthService::authenticate(const QString &username,const QString &password) {
    Database database;
    return authenticateOn(database,username,password);
}
AuthResult AuthService::authenticateOn(Database &database,const QString &username,const QString &password) {
    AuthResult result;
    const auto name=username.trimmed();
    if(name.isEmpty()&&password.isEmpty()){result.success=true;result.session.role="guest";result.session.username="guest";result.session.displayName=QString::fromUtf8("游客");return result;}
    if(name.isEmpty() || password.isEmpty()) {
        result.message=QString::fromUtf8("请输入用户名和密码。");return result;
    }
    if(name.size()>50 || password.size()>256) {
        result.message=QString::fromUtf8("用户名或密码长度超出允许范围。");return result;
    }
    if(!database.open(&result.message))return result;
    QSqlQuery q(database.connection());
    q.prepare("SELECT u.id,u.username,u.password_hash,u.role,u.status,r.id,r.name,r.status,r.valid_until FROM users u LEFT JOIN readers r ON r.user_id=u.id WHERE u.username=?");
    q.addBindValue(name);
    if(!q.exec()) {result.message=QString::fromUtf8("账号查询失败，请检查数据库连接后重试。");return result;}
    if(!q.next()) {result.message=QString::fromUtf8("用户名或密码不正确。");return result;}
    if(!verifyPassword(password,q.value(2).toString())) {result.message=QString::fromUtf8("用户名或密码不正确。");return result;}
    if(q.value(4).toString()!="active") {result.message=QString::fromUtf8("该账号已停用，请联系管理员。");return result;}
    result.session.userId=q.value(0).toLongLong();
    result.session.username=q.value(1).toString();
    result.session.role=q.value(3).toString();
    if(result.session.role!="admin" && result.session.role!="reader") {result.message=QString::fromUtf8("账号角色配置无效。");return result;}
    if(!result.session.isAdmin()) {
        const auto readerStatus=q.value(7).toString();
        if(q.value(5).isNull() || (readerStatus!="active" && readerStatus!="suspended") || q.value(8).toDate()<QDate::currentDate()) {
            result.message=QString::fromUtf8("读者资料未启用或已过期，请联系管理员。");return result;
        }
        result.session.readerId=q.value(5).toLongLong();
        result.session.displayName=q.value(6).toString();
    }else result.session.displayName=QString::fromUtf8("图书管理员");
    result.success=true;
    return result;
}
