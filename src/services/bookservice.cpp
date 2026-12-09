#include "../core/audit.h"
#include "bookservice.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QRegularExpression>

static QString sqlError(const QSqlQuery &q) {
    if (q.lastError().nativeErrorCode().contains("1062"))
        return QString::fromUtf8("编号或条码已经存在，请换一个；本次操作未保存。");
    if (q.lastError().nativeErrorCode().contains("1452"))
        return QString::fromUtf8("所选分类或图书已不存在，请刷新后重试。");
    return QString::fromUtf8("数据库操作失败，请检查连接并重试；本次操作未保存。");
}
bool BookService::authorize(QString &error, bool lock) {
    if (!m_database.open(&error))
        return false;
    if (!m_session.isAdmin()) {
        error = QString::fromUtf8("只有管理员可以管理图书。");
        return false;
    }
    QSqlQuery q(m_database.connection());
    q.prepare(QString("SELECT role,status FROM users WHERE id=?") + (lock ? " FOR SHARE" : ""));
    q.addBindValue(m_session.userId);
    if (!q.exec() || !q.next() || q.value(0).toString() != "admin" ||
        q.value(1).toString() != "active") {
        error = QString::fromUtf8("管理员权限已失效，请重新登录。");
        return false;
    }
    return true;
}
BookResult BookService::fail(const QString &message) {
    m_database.connection().rollback();
    return {false, message, 0};
}
BookResult BookService::commit(qint64 id, const QString &message) {
    if (!Audit::append(m_database.connection(), m_session, "book.write", QString::number(id)))
        return fail("审计写入失败，本次操作未保存；请先启用审计。");
    if (!m_database.connection().commit())
        return fail(QString::fromUtf8("保存未完成，请刷新检查后重试。"));
    return {true, message, id};
}
bool BookService::lockBook(qint64 id, QString &error, bool requireActive) {
    QSqlQuery q(m_database.connection());
    q.prepare("SELECT status FROM books WHERE id=? FOR UPDATE");
    q.addBindValue(id);
    if (!q.exec() || !q.next()) {
        error = QString::fromUtf8("图书不存在，请刷新列表。");
        return false;
    }
    if (requireActive && q.value(0).toString() != "active") {
        error = QString::fromUtf8("该图书已经注销，不能继续修改或入库。");
        return false;
    }
    return true;
}
bool BookService::categories(QVector<QPair<int, QString>> &rows, QString &error) {
    rows.clear();
    if (!authorize(error))
        return false;
    QSqlQuery q(m_database.connection());
    if (!q.exec("SELECT id,name FROM book_categories ORDER BY id")) {
        error = sqlError(q);
        return false;
    }
    while (q.next())
        rows.append({q.value(0).toInt(), q.value(1).toString()});
    return true;
}
bool BookService::findBook(const QString &number, BookRecord &b, QString &error) {
    if (!authorize(error))
        return false;
    QSqlQuery q(m_database.connection());
    q.prepare(
        "SELECT id,catalog_no,title,author,publisher,publication_date,category_id,keywords,status FROM books WHERE catalog_no=?");
    q.addBindValue(number);
    if (!q.exec() || !q.next()) {
        error = QString::fromUtf8("没有找到该图书，请刷新列表。");
        return false;
    }
    b.id = q.value(0).toLongLong();
    b.catalogNo = q.value(1).toString();
    b.title = q.value(2).toString();
    b.author = q.value(3).toString();
    b.publisher = q.value(4).toString();
    b.publicationDate = q.value(5).toDate();
    b.categoryId = q.value(6).toInt();
    b.keywords = q.value(7).toString();
    b.status = q.value(8).toString();
    return true;
}
bool BookService::copies(qint64 id, QVector<CopyRecord> &rows, QString &error) {
    rows.clear();
    if (!authorize(error))
        return false;
    QSqlQuery q(m_database.connection());
    q.prepare(
        "SELECT c.id,c.barcode,c.shelf_location,c.status,c.acquired_on,EXISTS(SELECT 1 FROM loans l WHERE l.copy_id=c.id AND l.returned_at IS NULL) FROM book_copies c WHERE c.book_id=? ORDER BY c.id");
    q.addBindValue(id);
    if (!q.exec()) {
        error = sqlError(q);
        return false;
    }
    while (q.next())
        rows.append({q.value(0).toLongLong(), q.value(1).toString(), q.value(2).toString(),
                     q.value(3).toString(), q.value(4).toDate(), q.value(5).toBool()});
    return true;
}
BookResult BookService::saveBook(const BookRecord &input) {
    BookRecord b = input;
    b.catalogNo = b.catalogNo.trimmed();
    b.title = b.title.trimmed();
    b.author = b.author.trimmed();
    b.publisher = b.publisher.trimmed();
    b.keywords = b.keywords.trimmed();
    static const QRegularExpression code("^[A-Za-z0-9][A-Za-z0-9_-]{0,29}$");
    if (!code.match(b.catalogNo).hasMatch())
        return {false,
                QString::fromUtf8(
                    "图书编号需为 1～30 位字母、数字、短横线或下划线，首位为字母或数字。"),
                0};
    if (b.title.isEmpty() || b.author.isEmpty() || b.publisher.isEmpty() || b.categoryId <= 0)
        return {false, QString::fromUtf8("请填写书名、作者、出版社，并选择分类。"), 0};
    if (b.title.size() > 150 || b.author.size() > 100 || b.publisher.size() > 100 ||
        b.keywords.size() > 255)
        return {false, QString::fromUtf8("输入内容超过字段长度限制。"), 0};
    QString error;
    if (!m_database.open(&error))
        return {false, error, 0};
    if (!m_database.connection().transaction())
        return {false, QString::fromUtf8("无法开始保存，请重试。"), 0};
    if (!authorize(error, true))
        return fail(error);
    if (b.id > 0 && !lockBook(b.id, error))
        return fail(error);
    QSqlQuery category(m_database.connection());
    category.prepare("SELECT id FROM book_categories WHERE id=? FOR SHARE");
    category.addBindValue(b.categoryId);
    if (!category.exec() || !category.next())
        return fail(QString::fromUtf8("分类不存在，请重新选择。"));
    category.finish();
    QSqlQuery q(m_database.connection());
    q.prepare(
        b.id > 0
            ? "UPDATE books SET catalog_no=?,title=?,author=?,publisher=?,publication_date=?,category_id=?,keywords=? WHERE id=?"
            : "INSERT INTO books(catalog_no,title,author,publisher,publication_date,category_id,keywords) VALUES(?,?,?,?,?,?,?)");
    q.addBindValue(b.catalogNo);
    q.addBindValue(b.title);
    q.addBindValue(b.author);
    q.addBindValue(b.publisher);
    q.addBindValue(b.publicationDate.isValid() ? QVariant(b.publicationDate)
                                               : QVariant(QMetaType::fromType<QDate>()));
    q.addBindValue(b.categoryId);
    q.addBindValue(b.keywords);
    if (b.id > 0)
        q.addBindValue(b.id);
    if (!q.exec())
        return fail(sqlError(q));
    qint64 id = b.id;
    if (id == 0) {
        QSqlQuery key(m_database.connection());
        if (!key.exec("SELECT LAST_INSERT_ID()") || !key.next())
            return fail(QString::fromUtf8("无法获取新图书编号。"));
        id = key.value(0).toLongLong();
    }
    return commit(id, b.id > 0
                          ? QString::fromUtf8("图书资料已修改。")
                          : QString::fromUtf8("图书已新增。请继续登记实体册，才会产生可借库存。"));
}
BookResult BookService::addCopies(qint64 id, const QString &input, int first, int amount,
                                  const QString &location, QDate acquired) {
    const QString prefix = input.trimmed(), shelf = location.trimmed();
    static const QRegularExpression code("^[A-Za-z0-9][A-Za-z0-9_-]{0,31}$");
    if (!code.match(prefix).hasMatch() || first < 1 || first > 999999 || amount < 1 ||
        amount > 100 || shelf.isEmpty() || shelf.size() > 50 || !acquired.isValid())
        return {false,
                QString::fromUtf8(
                    "请填写有效条码前缀、书架位置和入库日期；每批 1～100 册，起始序号 1～999999。"),
                0};
    QString error;
    if (!m_database.open(&error))
        return {false, error, 0};
    if (!m_database.connection().transaction())
        return {false, QString::fromUtf8("无法开始入库，请重试。"), 0};
    if (!authorize(error, true) || !lockBook(id, error))
        return fail(error);
    QSqlQuery q(m_database.connection());
    for (int i = 0; i < amount; ++i) {
        q.prepare(
            "INSERT INTO book_copies(book_id,barcode,shelf_location,acquired_on) VALUES(?,?,?,?)");
        q.addBindValue(id);
        q.addBindValue(prefix + QString("-%1").arg(first + i, 3, 10, QChar('0')));
        q.addBindValue(shelf);
        q.addBindValue(acquired);
        if (!q.exec())
            return fail(sqlError(q));
    }
    return commit(id, QString::fromUtf8("成功登记 %1 册，库存已更新。").arg(amount));
}
BookResult BookService::withdrawCopy(qint64 copyId) {
    QString error;
    if (!m_database.open(&error))
        return {false, error, 0};
    if (!m_database.connection().transaction())
        return {false, QString::fromUtf8("无法开始注销，请重试。"), 0};
    if (!authorize(error, true))
        return fail(error);
    QSqlQuery lookup(m_database.connection());
    lookup.prepare("SELECT book_id FROM book_copies WHERE id=?");
    lookup.addBindValue(copyId);
    if (!lookup.exec() || !lookup.next())
        return fail(QString::fromUtf8("实体册不存在。"));
    const auto bookId = lookup.value(0).toLongLong();
    lookup.finish();
    if (!lockBook(bookId, error))
        return fail(error);
    QSqlQuery q(m_database.connection());
    q.prepare("SELECT status FROM book_copies WHERE id=? FOR UPDATE");
    q.addBindValue(copyId);
    if (!q.exec() || !q.next())
        return fail(QString::fromUtf8("实体册不存在。"));
    if (q.value(0).toString() == "withdrawn")
        return fail(QString::fromUtf8("该册已经注销。"));
    q.finish();
    q.prepare("SELECT id FROM loans WHERE copy_id=? AND returned_at IS NULL FOR UPDATE");
    q.addBindValue(copyId);
    if (!q.exec())
        return fail(sqlError(q));
    if (q.next())
        return fail(QString::fromUtf8("该册仍在借出，必须归还后才能注销。"));
    q.finish();
    q.prepare("UPDATE book_copies SET status='withdrawn' WHERE id=?");
    q.addBindValue(copyId);
    if (!q.exec())
        return fail(sqlError(q));
    return commit(copyId, QString::fromUtf8("实体册已注销，历史借阅记录保留。"));
}
BookResult BookService::withdrawBook(qint64 id) {
    QString gateError;
    if (!m_database.open(&gateError) ||
        !Audit::consume(m_database.connection(), m_session, "book.withdraw", QString::number(id)))
        return {false, "请再次验证当前管理员身份。", 0};
    QString error;
    if (!m_database.open(&error))
        return {false, error, 0};
    if (!m_database.connection().transaction())
        return {false, QString::fromUtf8("无法开始注销，请重试。"), 0};
    if (!authorize(error, true) || !lockBook(id, error))
        return fail(error);
    QSqlQuery q(m_database.connection());
    q.prepare("SELECT id FROM book_copies WHERE book_id=? FOR UPDATE");
    q.addBindValue(id);
    if (!q.exec())
        return fail(sqlError(q));
    while (q.next()) {
    }
    q.finish();
    q.prepare(
        "SELECT l.id FROM loans l JOIN book_copies c ON c.id=l.copy_id WHERE c.book_id=? AND l.returned_at IS NULL FOR UPDATE");
    q.addBindValue(id);
    if (!q.exec())
        return fail(sqlError(q));
    if (q.next())
        return fail(QString::fromUtf8("该图书还有未归还的实体册，不能注销。"));
    q.finish();
    q.prepare(
        "SELECT id FROM reservations WHERE book_id=? AND status IN('waiting','notified') FOR UPDATE");
    q.addBindValue(id);
    if (!q.exec())
        return fail(sqlError(q));
    if (q.next())
        return fail(QString::fromUtf8("该图书还有有效预约，请先处理预约。"));
    q.finish();
    q.prepare("UPDATE books SET status='withdrawn' WHERE id=?");
    q.addBindValue(id);
    if (!q.exec())
        return fail(sqlError(q));
    q.prepare("UPDATE book_copies SET status='withdrawn' WHERE book_id=?");
    q.addBindValue(id);
    if (!q.exec())
        return fail(sqlError(q));
    return commit(id, QString::fromUtf8("图书及其实体册已注销，资料与借阅历史保留。"));
}
