#pragma once
#include "../core/database.h"
#include "../core/session.h"
#include <QDate>
#include <QVector>

struct ReaderRecord {
    qint64 id = 0, userId = 0;
    QString username, readerNo, name, department, email, status, accountStatus;
    int typeId = 0;
    QDate validUntil;
};
struct ReaderResult {
    bool success = false;
    QString message;
    qint64 id = 0, userId = 0;
};
class ReaderService {
  public:
    explicit ReaderService(const Session &session) : m_session(session) {}
    bool readerTypes(QVector<QPair<int, QString>> &rows, QString &error);
    bool findReader(const QString &readerNo, ReaderRecord &record, QString &error);
    ReaderResult saveReader(const ReaderRecord &record, const QString &initialPassword = {});
    ReaderResult setPaused(qint64 readerId, bool paused);
    ReaderResult closeReader(qint64 readerId);

  private:
    bool authorize(QString &error, bool lock = false);
    bool lockReader(qint64 id, ReaderRecord &record, QString &error);
    ReaderResult fail(const QString &error);
    ReaderResult commit(const ReaderRecord &record, const QString &message);
    Session m_session;
    Database m_database;
};
