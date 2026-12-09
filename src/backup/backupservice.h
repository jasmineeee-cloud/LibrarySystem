#pragma once
#include "../core/session.h"
#include <QString>
struct BackupResult {
    bool success = false;
    QString message;
    QString target;
};
class BackupService {
  public:
    explicit BackupService(Session session) : m_session(session) {}
    BackupResult backup(const QString &path);
    BackupResult inspect(const QString &path);
    // Restores only into a NEW database; never overwrites or drops any database.
    BackupResult restore(const QString &path, const QString &newDatabase);

  private:
    Session m_session;
};
