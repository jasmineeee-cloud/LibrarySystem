#include "backupservice.h"
#include "../core/audit.h"
#include "../core/database.h"
#include "../core/connectionsettings.h"
#include "../core/applog.h"
#include <QSqlQuery>
#include <QSqlRecord>
#include <QSqlError>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QCryptographicHash>
#include <QSaveFile>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QRegularExpression>
#include <QSet>

namespace {
const QStringList coreTables = {"schema_info",   "reader_types",    "users",
                                "readers",       "book_categories", "books",
                                "book_copies",   "loans",           "reservations",
                                "announcements", "messages",        "library_sources"};
const QStringList readingTables = {"reading_settings", "reading_categories", "reading_feedback"};
QStringList payloadTables(const QJsonObject &payload) {
    return payload.value("tables").toObject().contains("reading_settings")
               ? coreTables + readingTables
               : coreTables;
}
BackupResult fail(const QString &message) {
    AppLog::write("backup.operation", "failed");
    return {false, message, {}};
}
bool authorized(Database &database, const Session &session) {
    QString error;
    if (!session.isAdmin() || !database.open(&error))
        return false;
    QSqlQuery q(database.connection());
    q.prepare("SELECT role,status FROM users WHERE id=?");
    q.addBindValue(session.userId);
    return q.exec() && q.next() && q.value(0).toString() == "admin" &&
           q.value(1).toString() == "active";
}
QString checksum(const QJsonObject &payload) {
    return QString::fromLatin1(
        QCryptographicHash::hash(QJsonDocument(payload).toJson(QJsonDocument::Compact),
                                 QCryptographicHash::Sha256)
            .toHex());
}
bool read(const QString &path, QJsonObject &payload) {
    QFile file(path);
    if (file.size() <= 0 || file.size() > 64 * 1024 * 1024 || !file.open(QIODevice::ReadOnly))
        return false;
    QJsonParseError error;
    auto document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return false;
    auto root = document.object();
    payload = root.value("payload").toObject();
    if (root.value("format") != "LibrarySystemBackup" ||
        (root.value("version").toInt() != 1 && root.value("version").toInt() != 2) ||
        payload.value("schema").toInt() != 2 ||
        checksum(payload) != root.value("sha256").toString())
        return false;
    auto data = payload.value("tables").toObject();
    const auto tables =
        root.value("version").toInt() == 2 ? coreTables + readingTables : coreTables;
    if (data.size() != tables.size())
        return false;
    for (const auto &name : tables) {
        if (!data.value(name).isObject())
            return false;
        auto table = data.value(name).toObject();
        if (!table.value("columns").isArray() || !table.value("rows").isArray() ||
            table.value("columns").toArray().isEmpty())
            return false;
        for (const auto &row : table.value("rows").toArray()) {
            if (!row.isArray() || row.toArray().size() != table.value("columns").toArray().size())
                return false;
            for (const auto &value : row.toArray())
                if (value.isArray() || value.isObject())
                    return false;
        }
    }
    return true;
}
bool columnsMatch(QSqlDatabase db, const QJsonObject &payload) {
    auto data = payload.value("tables").toObject();
    for (const auto &name : payloadTables(payload)) {
        QSqlQuery q(db);
        if (!q.exec("SELECT * FROM `" + name + "` LIMIT 0"))
            return false;
        auto columns = data.value(name).toObject().value("columns").toArray();
        auto record = q.record();
        if (columns.size() != record.count())
            return false;
        for (int i = 0; i < record.count(); ++i)
            if (columns[i].toString() != record.fieldName(i))
                return false;
    }
    return true;
}
}
BackupResult BackupService::backup(const QString &path) {
    Database database;
    if (!authorized(database, m_session))
        return fail("当前账号没有有效管理员权限，或数据库不可用。");
    auto db = database.connection();
    QSqlQuery setup(db);
    QStringList tables = coreTables;
    if (!setup.exec(
            "SELECT COUNT(*) FROM information_schema.TABLES WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME IN('reading_settings','reading_categories','reading_feedback')") ||
        !setup.next())
        return fail("无法检查推荐模块结构。");
    int readingCount = setup.value(0).toInt();
    setup.finish();
    if (readingCount == 3)
        tables += readingTables;
    else if (readingCount != 0)
        return fail("推荐模块结构不完整，请先完成启用再备份。");
    if (!setup.exec("SET TRANSACTION ISOLATION LEVEL REPEATABLE READ") || !db.transaction())
        return fail("无法开始一致性备份，请重试。");
    QJsonObject data;
    for (const auto &name : tables) {
        QSqlQuery q(db);
        if (!q.exec("SELECT * FROM `" + name + "`")) {
            db.rollback();
            return fail("备份读取失败，未保存不完整文件。");
        }
        QJsonArray columns, rows;
        auto record = q.record();
        for (int i = 0; i < record.count(); ++i)
            columns.append(record.fieldName(i));
        while (q.next()) {
            QJsonArray row;
            for (int i = 0; i < record.count(); ++i)
                row.append(q.value(i).isNull() ? QJsonValue(QJsonValue::Null)
                                               : QJsonValue::fromVariant(q.value(i)));
            rows.append(row);
        }
        if (q.lastError().isValid()) {
            db.rollback();
            return fail("读取中断，未保存不完整备份。");
        }
        data.insert(name, QJsonObject{{"columns", columns}, {"rows", rows}});
    }
    if (!db.commit())
        return fail("备份事务结束失败，未写文件。");
    QJsonObject payload{{"schema", 2},
                        {"createdUtc", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                        {"database", ConnectionSettings::load().database},
                        {"tables", data}};
    auto bytes = QJsonDocument(QJsonObject{{"format", "LibrarySystemBackup"},
                                           {"version", readingCount == 3 ? 2 : 1},
                                           {"payload", payload},
                                           {"sha256", checksum(payload)}})
                     .toJson(QJsonDocument::Compact);
    if (bytes.size() > 64 * 1024 * 1024)
        return fail("此版本备份文件上限64MiB，请使用MySQL专业工具备份更大的数据库。");
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return fail("备份写入失败，请检查目录权限和磁盘空间。");
    AppLog::write("backup.create", "ok");
    return {
        true,
        QString("备份完成，包含%1张表及SHA256完整性校验。文件含账号哈希和个人资料，请私下保管。")
            .arg(tables.size()),
        {}};
}
BackupResult BackupService::inspect(const QString &path) {
    Database database;
    if (!authorized(database, m_session))
        return fail("需要有效管理员权限及可用的版本2数据库。");
    QJsonObject payload;
    if (!read(path, payload) || !columnsMatch(database.connection(), payload))
        return fail("文件损坏、校验不符或字段与当前版本不兼容。未修改数据库。");
    return {true,
            QString("校验通过。结构版本2，%2张表，备份UTC时间：%1。校验不代表文件来自可信作者。")
                .arg(payload.value("createdUtc").toString())
                .arg(payloadTables(payload).size()),
            {}};
}
BackupResult BackupService::restore(const QString &path, const QString &target) {
    if (!QRegularExpression("^library_restore_[A-Za-z0-9_]{1,40}$").match(target).hasMatch() ||
        target == ConnectionSettings::load().database)
        return fail("只允许恢复到新的library_restore_开头数据库，不允许覆盖当前库。");
    Database database;
    if (!authorized(database, m_session))
        return fail("需要有效管理员权限及可用的版本2数据库。");
    auto db = database.connection();
    if (!Audit::consume(db, m_session, "database.restore", target))
        return fail("请再次验证当前管理员身份。");
    QJsonObject payload;
    if (!read(path, payload) || !columnsMatch(db, payload))
        return fail("备份校验或字段检查失败，未创建数据库。");
    QFile schema(":/backup/schema.sql");
    if (!schema.open(QIODevice::ReadOnly))
        return fail("缺少内置结构模板，未创建数据库。");
    Database journal;
    QString journalError;
    if (!journal.open(&journalError) ||
        !Audit::append(journal.connection(), m_session, "restore.started", target, "started"))
        return fail("审计未启用或记录失败，未创建新库。");
    const auto tables = payloadTables(payload);
    QSqlQuery q(db);
    if (!q.exec("CREATE DATABASE `" + target +
                "` CHARACTER SET utf8mb4 COLLATE utf8mb4_0900_ai_ci")) {
        Audit::append(journal.connection(), m_session, "restore.failed", target, "failed");
        return fail("目标库已存在或没有建库权限。请使用全新库名，原库未变。");
    }
    auto partial = [&]() {
        db.rollback();
        Audit::append(journal.connection(), m_session, "restore.failed", target, "failed");
        return fail("恢复未完成，原库未变；新库 " + target +
                    " 可能保留部分结构。请保留排查并换新名称重试，程序不会自动删库。");
    };
    if (!q.exec("USE `" + target + "`"))
        return partial();
    auto source = QString::fromUtf8(schema.readAll());
    source.remove(QRegularExpression("(?m)^--[^\\n]*\\n"));
    for (const auto &piece : source.split(';', Qt::SkipEmptyParts)) {
        auto statement = piece.trimmed();
        if (statement.isEmpty() || statement.startsWith("CREATE DATABASE") ||
            statement.startsWith("USE ") || statement.startsWith("SET NAMES") ||
            statement.startsWith("SET FOREIGN_KEY_CHECKS"))
            continue;
        if (!q.exec(statement))
            return partial();
    }
    if (!db.transaction())
        return partial();
    for (const auto &name : tables) {
        auto table = payload.value("tables").toObject().value(name).toObject();
        auto columns = table.value("columns").toArray();
        QStringList names, marks;
        QSet<QString> generated;
        QSqlQuery metadata(db);
        metadata.prepare(
            "SELECT COLUMN_NAME FROM information_schema.COLUMNS WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME=? AND GENERATION_EXPRESSION<>''");
        metadata.addBindValue(name);
        if (!metadata.exec())
            return partial();
        while (metadata.next())
            generated.insert(metadata.value(0).toString());
        metadata.finish();
        for (const auto &column : columns)
            if (!generated.contains(column.toString())) {
                names << "`" + column.toString() + "`";
                marks << "?";
            }
        for (const auto &entry : table.value("rows").toArray()) {
            if (!q.prepare("INSERT INTO `" + name + "` (" + names.join(',') + ") VALUES (" +
                           marks.join(',') + ")"))
                return partial();
            const auto row = entry.toArray();
            for (int i = 0; i < row.size(); ++i)
                if (!generated.contains(columns[i].toString()))
                    q.addBindValue(row[i].isNull() ? QVariant(QMetaType::fromType<QString>())
                                                   : row[i].toVariant());
            if (!q.exec())
                return partial();
        }
    }
    if (!q.exec("SELECT version FROM schema_info WHERE id=1") || !q.next() ||
        q.value(0).toInt() != 2)
        return partial();
    q.finish();
    for (const auto &name : tables) {
        if (!q.exec("SELECT COUNT(*) FROM `" + name + "`") || !q.next() ||
            q.value(0).toInt() != payload.value("tables")
                                      .toObject()
                                      .value(name)
                                      .toObject()
                                      .value("rows")
                                      .toArray()
                                      .size())
            return partial();
        q.finish();
    }
    if (!db.commit())
        return partial();
    if (!Audit::append(journal.connection(), m_session, "restore.completed", target))
        return {false, "新库恢复已提交，但完成审计写入失败；请核对新库，勿重复恢复。", target};
    AppLog::write("backup.restore", "ok");
    return {
        true,
        QString(
            "恢复完成，已核对%1张表记录数。原库保留不变。请先验证新库，再退出登录修改连接设置切换库名。")
            .arg(tables.size()),
        target};
}
