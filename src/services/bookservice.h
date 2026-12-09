#pragma once
#include "../core/database.h"
#include "../core/session.h"
#include <QDate>
#include <QVariant>
#include <QVector>

struct BookRecord {
    qint64 id = 0;
    QString catalogNo, title, author, publisher, keywords, status;
    int categoryId = 0;
    QDate publicationDate;
};
struct BookResult {
    bool success = false;
    QString message;
    qint64 id = 0;
};
struct CopyRecord {
    qint64 id = 0;
    QString barcode, shelf, status;
    QDate acquiredOn;
    bool borrowed = false;
};
class BookService {
  public:
    explicit BookService(const Session &session) : m_session(session) {}
    bool categories(QVector<QPair<int, QString>> &rows, QString &error);
    bool findBook(const QString &catalogNo, BookRecord &book, QString &error);
    bool copies(qint64 bookId, QVector<CopyRecord> &rows, QString &error);
    BookResult saveBook(const BookRecord &book);
    BookResult addCopies(qint64 bookId, const QString &prefix, int first, int count,
                         const QString &shelf, QDate acquiredOn);
    BookResult withdrawCopy(qint64 copyId);
    BookResult withdrawBook(qint64 bookId);

  private:
    bool authorize(QString &error, bool lock = false);
    bool lockBook(qint64 bookId, QString &error, bool requireActive = true);
    BookResult fail(const QString &message);
    BookResult commit(qint64 id, const QString &message);
    Session m_session;
    Database m_database;
};
