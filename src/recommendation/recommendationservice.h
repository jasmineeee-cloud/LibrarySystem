#pragma once
#include "../core/database.h"
#include "../core/session.h"
#include <QMap>
#include <QSet>
#include <QVector>

struct ReadingPreferences {
    bool success = false;
    QString error, keywords, profile;
    QVector<QPair<int, QString>> categories;
    QSet<int> selected;
};
struct RecommendedBook {
    qint64 id = 0;
    QString catalogNo, title, author, category, reason;
    int available = 0, score = 0;
};
struct RecommendationResult {
    bool success = false;
    QString error, profile;
    QVector<RecommendedBook> books;
};
struct ReadingResult {
    bool success = false;
    QString message;
};

class RecommendationService {
  public:
    explicit RecommendationService(const Session &session) : m_session(session) {}
    ReadingResult install(); // Administrator explicitly enables this optional module.
    ReadingPreferences preferences();
    ReadingResult savePreferences(const QSet<int> &categories, const QString &keywords);
    ReadingResult feedback(qint64 bookId, const QString &verdict);
    ReadingResult resetFeedback();
    RecommendationResult recommend();
    static QStringList normalizeKeywords(const QString &text);

  private:
    bool authorize(QString &error, bool admin = false, bool lock = false);
    bool ready(QString &error);
    ReadingResult rollback(const QString &error);
    Session m_session;
    Database m_database;
};
