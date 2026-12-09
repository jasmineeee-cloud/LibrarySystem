#pragma once
#include <QString>

struct ConnectionSettings {
    QString dsn = "LibraryDSN";
    QString database = "library_db";
    static QString path();
    static bool configured();
    static bool overridden();
    static ConnectionSettings load();
    bool validate(QString *error) const;
    bool save(QString *error) const;
    // Read-only connectivity/version check: never creates or upgrades tables.
    QString probe() const;
};
