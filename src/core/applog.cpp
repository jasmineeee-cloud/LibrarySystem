#include "applog.h"
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QDir>
#include <QDateTime>
#include <QStandardPaths>
#include <QMutex>
#include <QMutexLocker>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <cstdio>
#include <cstdlib>

namespace {
QMutex mutex;
QString logDirectory;
QString fingerprint(const QString &value) {
    return QString::fromLatin1(
        QCryptographicHash::hash(value.toUtf8(), QCryptographicHash::Sha256).toHex().left(12));
}
QString safeToken(const QString &value) {
    return QRegularExpression("^[A-Za-z0-9_.:-]{0,100}$").match(value).hasMatch()
               ? value
               : "redacted-" + fingerprint(value);
}
void handler(QtMsgType type, const QMessageLogContext &, const QString &message) {
    // Never persist arbitrary Qt text: drivers may embed SQL, credentials or personal data.
    if (type == QtDebugMsg)
        return;
    const QString level = type == QtInfoMsg       ? "info"
                          : type == QtWarningMsg  ? "warning"
                          : type == QtCriticalMsg ? "critical"
                                                  : "fatal";
    AppLog::write("qt." + level, fingerprint(message));
    fprintf(stderr, "Qt %s [reference %s]\n", qPrintable(level), qPrintable(fingerprint(message)));
    if (type == QtFatalMsg)
        abort();
}
}
QString AppLog::directory() {
    QMutexLocker lock(&mutex);
    return logDirectory;
}
QString AppLog::file() {
    return directory() + "/application.log";
}
void AppLog::initialize(const QString &directory) {
    {
        QMutexLocker lock(&mutex);
        logDirectory =
            directory.isEmpty()
                ? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/logs"
                : directory;
        QDir().mkpath(logDirectory);
    }
    qInstallMessageHandler(handler);
    write("application.start", "1.7.0");
}
void AppLog::write(const QString &event, const QString &code) {
    QMutexLocker lock(&mutex);
    if (logDirectory.isEmpty())
        return;
    QLockFile processLock(logDirectory + "/application.lock");
    if (!processLock.tryLock(50))
        return;
    const QString path = logDirectory + "/application.log";
    if (QFileInfo(path).size() >= 1024 * 1024) {
        // Keep three previous 1 MiB files; never delete outside this log directory.
        if (QFile::exists(path + ".3") && !QFile::remove(path + ".3"))
            return;
        for (int i = 2; i >= 1; --i)
            if (QFile::exists(path + "." + QString::number(i)) &&
                !QFile::rename(path + "." + QString::number(i),
                               path + "." + QString::number(i + 1)))
                return;
        if (!QFile::rename(path, path + ".1"))
            return;
    }
    QFile output(path);
    if (!output.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return;
    output.write((QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs) + " " +
                  safeToken(event) + " " + safeToken(code) + "\n")
                     .toUtf8());
}
QString AppLog::databaseFailure(const QString &event, const QString &detail) {
    QString
        category = "DB_OPERATION",
        hint = "数据库操作未完成，请重试；若仍失败，可从登录页打开诊断日志，并提供出错时间和编号。";
    if (detail.contains("1213") || detail.contains("deadlock", Qt::CaseInsensitive)) {
        category = "DB_CONFLICT";
        hint =
            "其他操作同时修改了相关记录，本次事务发生冲突。请刷新确认结果后再重试，不要连续重复点击。";
    } else if (detail.contains("1205") || detail.contains("lock wait", Qt::CaseInsensitive)) {
        category = "DB_BUSY";
        hint = "相关记录正被其他操作占用，等待已超时。请稍后刷新确认结果，再手动重试。";
    } else if (detail.contains("IM002", Qt::CaseInsensitive) ||
               detail.contains("data source name", Qt::CaseInsensitive)) {
        category = "DSN_MISSING";
        hint = "找不到ODBC数据源。请检查64位数据源名称和当前Windows用户。";
    } else if (detail.contains("1045") || detail.contains("28000") ||
               detail.contains("access denied", Qt::CaseInsensitive)) {
        category = "DB_ACCESS";
        hint = "数据库拒绝连接。请在ODBC管理器检查MySQL用户名、密码和连接权限。";
    } else if (detail.contains("1049") ||
               detail.contains("unknown database", Qt::CaseInsensitive)) {
        category = "DB_MISSING";
        hint = "目标数据库不存在。请检查库名；新空环境需先按教程初始化。不要覆盖已有数据。";
    } else if (detail.contains("2003") || detail.contains("2002") || detail.contains("10061") ||
               detail.contains("10060") || detail.contains("can't connect", Qt::CaseInsensitive) ||
               detail.contains("timeout", Qt::CaseInsensitive)) {
        category = "DB_UNREACHABLE";
        hint = "无法连接数据库服务或连接超时。请检查MySQL服务、主机地址、端口及网络。";
    } else if (detail.contains("版本") || detail.contains("结构") || detail.contains("1146")) {
        category = "DB_SCHEMA";
        hint = "数据库结构或版本不匹配。请核对初始化步骤；已有数据库先备份，再按升级说明处理。";
    } else if (detail.contains("数据库名称") || detail.contains("数据源名称")) {
        category = "CONFIG_INVALID";
        hint = "连接设置格式不正确。请检查数据源和数据库名称。";
    }
    const auto reference = fingerprint(detail);
    write(event, category + ":" + reference);
    return hint + "\n诊断编号：" + category + "-" + reference;
}
