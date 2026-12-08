#include "audit.h"
#include "authservice.h"
#include <QSqlQuery>
#include <QRegularExpression>
#include <QDate>

PasswordResult AuthService::changePassword(const Session &session,const QString &oldPassword,const QString &newPassword,const QString &confirmation){
    if(oldPassword.isEmpty()||oldPassword.size()>256)return {false,QString::fromUtf8("请输入原密码。")};
    if(newPassword!=confirmation)return {false,QString::fromUtf8("两次输入的新密码不一致。")};
    if(newPassword.size()<8||newPassword.size()>128||!QRegularExpression("[A-Za-z]").match(newPassword).hasMatch()||!QRegularExpression("[0-9]").match(newPassword).hasMatch())return {false,QString::fromUtf8("新密码需为 8～128 位，同时包含英文字母和数字。")};
    if(newPassword==oldPassword)return {false,QString::fromUtf8("新密码不能与原密码相同。")};
    Database database;QString error;if(!database.open(&error))return {false,error};auto db=database.connection();QSqlQuery q(db);
    q.prepare("SELECT password_hash,role,status FROM users WHERE id=?");q.addBindValue(session.userId);
    if(!q.exec()||!q.next()||q.value(1).toString()!=session.role||q.value(2).toString()!="active"||(session.role!="admin"&&session.role!="reader"))return {false,QString::fromUtf8("账号权限已失效，请重新登录。")};
    const QString previousHash=q.value(0).toString();
    q.finish();
    if(!verifyPassword(oldPassword,previousHash))return {false,QString::fromUtf8("原密码不正确，未修改密码。")};
    // Expensive hashing runs before taking database locks, on the dialog's worker thread.
    const auto replacement=hashPassword(newPassword);if(replacement.isEmpty())return {false,QString::fromUtf8("密码处理失败，请重试。")};
    if(!db.transaction())return {false,QString::fromUtf8("无法开始保存，请重试。")};
    auto fail=[&](const QString &message)->PasswordResult{db.rollback();return {false,message};};
    q.prepare("SELECT password_hash,role,status FROM users WHERE id=? FOR UPDATE");q.addBindValue(session.userId);
    if(!q.exec()||!q.next()||q.value(1).toString()!=session.role||q.value(2).toString()!="active")return fail(QString::fromUtf8("账号权限已失效，请重新登录。"));
    if(q.value(0).toString()!=previousHash)return fail(QString::fromUtf8("密码已被另一个操作修改，请重新登录后再试。"));
    q.finish();
    if(!session.isAdmin()){
        q.prepare("SELECT id,status,valid_until,CURRENT_DATE() FROM readers WHERE user_id=? FOR SHARE");q.addBindValue(session.userId);
        if(!q.exec()||!q.next()||q.value(0).toLongLong()!=session.readerId||(q.value(1).toString()!="active"&&q.value(1).toString()!="suspended")||q.value(2).toDate()<q.value(3).toDate())return fail(QString::fromUtf8("读者身份或有效期已失效，请联系管理员。"));
    q.finish();
    }
    q.prepare("UPDATE users SET password_hash=? WHERE id=? AND password_hash=?");q.addBindValue(replacement);q.addBindValue(session.userId);q.addBindValue(previousHash);
    if(!q.exec()||q.numRowsAffected()!=1)return fail(QString::fromUtf8("密码未保存，请重新登录后确认。"));
    q.finish();
    if(!Audit::append(db,session,"password.change",QString::number(session.userId)))return fail("审计未启用或写入失败，操作回滚。");
    if(!db.commit())return fail(QString::fromUtf8("提交失败，请重新登录确认密码。"));
    return {true,QString::fromUtf8("密码修改成功，请使用新密码重新登录。")};
}
