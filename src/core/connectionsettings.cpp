#include "connectionsettings.h"
#include "applog.h"
#include <QSettings>
#include <QStandardPaths>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QUuid>

QString ConnectionSettings::path() {
    const auto custom = qEnvironmentVariable("LIBRARY_CONFIG_FILE");
    return custom.isEmpty()
               ? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
                     "/connection.ini"
               : custom;
}
bool ConnectionSettings::overridden() {
    return qEnvironmentVariableIsSet("LIBRARY_DSN") ||
           qEnvironmentVariableIsSet("LIBRARY_DATABASE");
}
bool ConnectionSettings::configured() {
    QSettings s(path(), QSettings::IniFormat);
    return s.contains("connection/dsn") && s.contains("connection/database");
}
ConnectionSettings ConnectionSettings::load() {
    QSettings s(path(), QSettings::IniFormat);
    ConnectionSettings result;
    result.dsn = s.value("connection/dsn", result.dsn).toString();
    result.database = s.value("connection/database", result.database).toString();
    if (qEnvironmentVariableIsSet("LIBRARY_DSN"))
        result.dsn = qEnvironmentVariable("LIBRARY_DSN");
    if (qEnvironmentVariableIsSet("LIBRARY_DATABASE"))
        result.database = qEnvironmentVariable("LIBRARY_DATABASE");
    return result;
}
bool ConnectionSettings::validate(QString *error) const {
    if (dsn.trimmed().isEmpty() || dsn.contains('\n') || dsn.contains('\r')) {
        if (error)
            *error = QString::fromUtf8("数据源名称不能为空或包含换行。");
        return false;
    }
    static const QRegularExpression name("^[A-Za-z_][A-Za-z0-9_]{0,63}$");
    if (!name.match(database).hasMatch()) {
        if (error)
            *error = QString::fromUtf8(
                "数据库名称只允许英文字母、数字、下划线，不能以数字开头，最多64字符。");
        return false;
    }
    return true;
}
bool ConnectionSettings::save(QString *error) const {
    if (!validate(error))
        return false;
    // Persist DSN names only. Credentials/connection strings stay outside this file.
    if (dsn.contains(';') || dsn.contains('=')) {
        if (error)
            *error = QString::fromUtf8("请保存ODBC数据源名称，不要填写带密码的连接字符串。");
        return false;
    }
    if (!QDir().mkpath(QFileInfo(path()).absolutePath())) {
        if (error)
            *error = QString::fromUtf8("无法创建配置目录。");
        return false;
    }
    QSettings s(path(), QSettings::IniFormat);
    s.setValue("connection/dsn", dsn.trimmed());
    s.setValue("connection/database", database);
    s.sync();
    if (s.status() != QSettings::NoError) {
        if (error)
            *error = QString::fromUtf8("无法保存连接配置。");
        return false;
    }
    return true;
}
QString ConnectionSettings::probe() const {
    QString error;
    if (!validate(&error))
        return error;
    const QString id = "probe_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    {
        auto db = QSqlDatabase::addDatabase("QODBC", id);
        db.setDatabaseName(dsn);
        db.setConnectOptions("SQL_ATTR_LOGIN_TIMEOUT=5;SQL_ATTR_CONNECTION_TIMEOUT=5");
        if (!db.open())
            error = QString::fromUtf8("ODBC连接失败，请检查数据源、驱动与数据库凭据。\n") +
                    db.lastError().text();
        else {
            QSqlQuery q(db);
            if (!q.exec("USE `" + database + "`"))
                error = QString::fromUtf8("无法选择目标数据库：\n") + q.lastError().text();
            else if (!q.exec("SELECT version FROM schema_info WHERE id=1") || !q.next())
                error = QString::fromUtf8(
                    "连接成功，但缺少schema_info版本记录。请在独立空环境按说明导入两份SQL。");
            else if (q.value(0).toInt() != 2)
                error = QString::fromUtf8(
                    "连接成功，但不是版本2。请先备份并按升级说明处理；连接测试不会修改表。");
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(id);
    if (!error.isEmpty())
        return AppLog::databaseFailure("connection.probe", error);
    AppLog::write("connection.probe", "ok");
    return {};
}
