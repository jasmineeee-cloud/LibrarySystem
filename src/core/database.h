#pragma once
#include <QSqlDatabase>
#include <QString>

// Each thread must own its own Qt SQL connection. No MySQL password is in source.
class Database {
  public:
    explicit Database(const QString &dsn = QString());
    ~Database();
    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;
    bool open(QString *error = nullptr);
    QSqlDatabase connection() const {
        return m_db;
    }

  private:
    QString m_name;
    QString m_dsn;
    QSqlDatabase m_db;
};
