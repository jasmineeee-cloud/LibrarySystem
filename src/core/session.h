#pragma once
#include <QString>
#include <QMetaType>

// This session is created after successful application-account authentication.
struct Session {
    qint64 userId = 0;
    qint64 readerId = 0;
    QString username;
    QString role;
    QString displayName;
    QString confirmationToken;
    bool isGuest() const {
        return role == "guest" && userId == 0 && readerId == 0;
    }
    bool isAdmin() const {
        return role == "admin";
    }
};
Q_DECLARE_METATYPE(Session)

struct AuthResult {
    bool success = false;
    QString message;
    Session session;
};
