#pragma once
#include "database.h"
#include "session.h"

struct PasswordResult {
    bool success = false;
    QString message;
};

class AuthService {
  public:
    // Called in a worker thread so PBKDF2 and connection setup do not freeze UI.
    static AuthResult authenticate(const QString &username, const QString &password);
    static AuthResult authenticateOn(Database &database, const QString &username,
                                     const QString &password);
    static bool verifyPassword(const QString &password, const QString &encodedHash);
    static QString hashPassword(const QString &password);
    static PasswordResult changePassword(const Session &session, const QString &oldPassword,
                                         const QString &newPassword, const QString &confirmation);
};
