#pragma once
#include "../core/database.h"
#include "../core/session.h"
struct CategoryResult {
    bool success = false;
    QString message;
    qint64 id = 0;
};
class CategoryService {
  public:
    explicit CategoryService(const Session &session) : m_session(session) {}
    CategoryResult save(qint64 id, const QString &name);
    CategoryResult remove(qint64 id);

  private:
    bool begin(QString &error);
    CategoryResult fail(const QString &message);
    CategoryResult commit(qint64 id, const QString &message);
    Session m_session;
    Database m_database;
};
