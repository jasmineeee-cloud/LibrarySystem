#include "database.h"
#include "schema_upgrade.h"
#include "connectionsettings.h"
#include "applog.h"
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

Database::Database(const QString &dsn)
    : m_dsn(dsn.isEmpty() ? ConnectionSettings::load().dsn : dsn) {
    m_name = "library_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_db = QSqlDatabase::addDatabase("QODBC", m_name);
    m_db.setDatabaseName(m_dsn);
}
Database::~Database() {
    m_db.close();
    m_db = QSqlDatabase();
    QSqlDatabase::removeDatabase(m_name);
}
bool Database::open(QString *error) {
    if (m_db.isOpen())
        return true;
    auto fail = [&](const QString &detail) {
        const auto message = AppLog::databaseFailure("database.open", detail);
        if (error)
            *error = message;
        m_db.close();
        return false;
    };
    const auto settings = ConnectionSettings::load();
    QString validation;
    if (!settings.validate(&validation))
        return fail(validation);
    m_db.setConnectOptions("SQL_ATTR_LOGIN_TIMEOUT=5;SQL_ATTR_CONNECTION_TIMEOUT=5");
    if (!m_db.open())
        return fail(m_db.lastError().text());
    QSqlQuery q(m_db);
    if (!q.exec("USE `" + settings.database + "`"))
        return fail(q.lastError().text());
    if (!q.exec("SET time_zone = '+08:00'"))
        return fail(q.lastError().text());
    if (!q.exec("SET SESSION MAX_EXECUTION_TIME=15000"))
        return fail(q.lastError().text());
    if (!q.exec("SET SESSION innodb_lock_wait_timeout=10"))
        return fail(q.lastError().text());
    q.finish();
    QString upgradeError;
    if (!ensureSchema(m_db, upgradeError))
        return fail(upgradeError);
    return true;
}
