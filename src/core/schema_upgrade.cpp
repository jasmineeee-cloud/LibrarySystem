#include "schema_upgrade.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QSqlRecord>
#include <QFile>
#include <QDir>
#include <QStandardPaths>
#include <QDateTime>

bool ensureSchema(QSqlDatabase db, QString &error) {
    QSqlQuery q(db);
    if (!q.exec("SELECT version FROM schema_info WHERE id=1") || !q.next()) {
        error = "数据库缺少结构版本记录。";
        return false;
    }
    int version = q.value(0).toInt();
    q.finish();
    if (version == 2)
        return true;
    if (version != 1) {
        error = "不支持的数据库版本。";
        return false;
    }
    if (!q.exec("SELECT GET_LOCK('library_db_requirements_upgrade_v2',10)") || !q.next() ||
        q.value(0).toInt() != 1) {
        error = "数据库升级正在进行，请稍后重试。";
        return false;
    }
    q.finish();
    auto release = [&]() {
        QSqlQuery unlock(db);
        unlock.exec("SELECT RELEASE_LOCK('library_db_requirements_upgrade_v2')");
    };
    auto fail = [&](const QString &reason) {
        error = "结构升级未完成，可重新启动安全重试。" + reason;
        release();
        return false;
    };
    q.exec("SELECT version FROM schema_info WHERE id=1");
    if (q.next() && q.value(0).toInt() == 2) {
        q.finish();
        release();
        return true;
    }
    q.finish();
    // Preserve all existing rows before the first DDL, including hashes (never plaintext passwords).
    const auto backupDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
                           "/database-backups";
    QDir().mkpath(backupDir);
    const auto backupPath = backupDir + "/before-v2.json";
    if (!QFile::exists(backupPath)) {
        QJsonObject backup;
        for (const auto &table :
             QStringList{"schema_info", "reader_types", "users", "readers", "book_categories",
                         "books", "book_copies", "loans", "reservations"}) {
            QSqlQuery read(db);
            if (!read.exec("SELECT * FROM " + table))
                return fail("无法备份原有数据。");
            QJsonArray rows;
            while (read.next()) {
                QJsonObject row;
                for (int i = 0; i < read.record().count(); ++i)
                    row.insert(read.record().fieldName(i), QJsonValue::fromVariant(read.value(i)));
                rows.append(row);
            }
            backup[table] = rows;
        }
        QFile file(backupPath);
        if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(backup).toJson()) < 0)
            return fail("无法创建升级前备份。");
    }
    const QList<QStringList> columns = {
        {"books", "price", "DECIMAL(10,2) NULL"},
        {"books", "page_count", "INT NULL"},
        {"books", "remarks", "VARCHAR(255) NOT NULL DEFAULT ''"},
        {"readers", "gender", "VARCHAR(12) NOT NULL DEFAULT '未填写'"},
        {"readers", "phone", "VARCHAR(30) NOT NULL DEFAULT ''"},
        {"readers", "address", "VARCHAR(255) NOT NULL DEFAULT ''"},
        {"readers", "card_date", "DATE NULL"},
        {"readers", "remarks", "VARCHAR(255) NOT NULL DEFAULT ''"},
        {"book_categories", "keywords", "VARCHAR(255) NOT NULL DEFAULT ''"},
        {"book_categories", "remarks", "VARCHAR(255) NOT NULL DEFAULT ''"},
        {"reader_types", "valid_years", "INT NOT NULL DEFAULT 2"},
        {"reader_types", "remarks", "VARCHAR(255) NOT NULL DEFAULT ''"},
        {"reader_types", "fine_rate", "DECIMAL(8,2) NOT NULL DEFAULT 0.10"},
        {"loans", "fine_rate", "DECIMAL(8,2) NOT NULL DEFAULT 0.10"},
        {"loans", "remarks", "VARCHAR(255) NOT NULL DEFAULT ''"}};
    for (const auto &column : columns) {
        q.prepare(
            "SELECT COUNT(*) FROM information_schema.COLUMNS WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME=? AND COLUMN_NAME=?");
        q.addBindValue(column[0]);
        q.addBindValue(column[1]);
        if (!q.exec() || !q.next())
            return fail("无法检查字段。");
        const bool exists = q.value(0).toInt() > 0;
        q.finish();
        if (!exists &&
            !q.exec("ALTER TABLE " + column[0] + " ADD COLUMN " + column[1] + " " + column[2]))
            return fail("无法添加 " + column[0] + "." + column[1]);
    }
    const QStringList tables = {
        "CREATE TABLE IF NOT EXISTS announcements(id BIGINT PRIMARY KEY AUTO_INCREMENT,title VARCHAR(150) NOT NULL,body TEXT NOT NULL,department VARCHAR(100) NOT NULL DEFAULT '',author_id BIGINT NULL,created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP)",
        "CREATE TABLE IF NOT EXISTS messages(id BIGINT PRIMARY KEY AUTO_INCREMENT,user_id BIGINT NOT NULL,title VARCHAR(150) NOT NULL,body TEXT NOT NULL,is_read BOOLEAN NOT NULL DEFAULT FALSE,created_at DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,INDEX(user_id,is_read))",
        "CREATE TABLE IF NOT EXISTS library_sources(id INT PRIMARY KEY AUTO_INCREMENT,name VARCHAR(100) NOT NULL UNIQUE,url VARCHAR(1000) NOT NULL,allowed_users VARCHAR(1000) NOT NULL DEFAULT '*',allowed_ips VARCHAR(1000) NOT NULL DEFAULT '127.0.0.1,::1',enabled BOOLEAN NOT NULL DEFAULT TRUE)"};
    for (const auto &sql : tables)
        if (!q.exec(sql))
            return fail("无法建立新增业务表。");
    for (const auto &name : QStringList{"本科生", "研究生", "职工"}) {
        q.prepare("SELECT COUNT(*) FROM reader_types WHERE name=?");
        q.addBindValue(name);
        if (!q.exec() || !q.next())
            return fail("无法检查读者类别。");
        bool exists = q.value(0).toInt() > 0;
        q.finish();
        if (!exists) {
            if (!q.exec("SELECT COALESCE(MAX(id),0)+1 FROM reader_types") || !q.next())
                return fail("无法分配类别编号。");
            int id = q.value(0).toInt();
            q.finish();
            q.prepare(
                "INSERT INTO reader_types(id,name,max_loans,loan_days,max_renewals,renewal_days,max_reservations,valid_years) VALUES(?,?,?,?,?,?,?,?)");
            for (const auto &value :
                 QList<QVariant>{id, name, name == "研究生" ? 8 : 5, name == "研究生" ? 45 : 30,
                                 name == "本科生" ? 1 : 2, 15, 3, name == "职工" ? 5 : 4})
                q.addBindValue(value);
            if (!q.exec())
                return fail("无法补充读者类别。");
        }
    }
    if (!q.exec(
            "INSERT IGNORE INTO library_sources(name,url) VALUES('跨馆接口演示馆（本地虚构数据）','http://127.0.0.1:18765/catalog')"))
        return fail("无法添加演示接口配置。");
    if (!q.exec("UPDATE schema_info SET version=2 WHERE id=1"))
        return fail("无法更新结构版本。");
    release();
    return true;
}
