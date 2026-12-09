#include "../core/audit.h"
#include "categoryservice.h"
#include <QSqlQuery>
#include <QSqlError>
#include <limits>

namespace {
QString failure(const QSqlQuery &q) {
    if (q.lastError().nativeErrorCode().contains("1062"))
        return QString::fromUtf8("分类名称已经存在，请使用其他名称。");
    if (q.lastError().nativeErrorCode().contains("1451"))
        return QString::fromUtf8("仍有图书使用此分类，不能删除；已注销图书也需要保留关联。");
    return QString::fromUtf8("分类操作未保存，请刷新后重试。");
}
}
bool CategoryService::begin(QString &error) {
    if (!m_database.open(&error))
        return false;
    if (!m_session.isAdmin()) {
        error = QString::fromUtf8("只有管理员可以管理图书分类。");
        return false;
    }
    auto db = m_database.connection();
    if (!db.transaction()) {
        error = QString::fromUtf8("无法开始保存，请重试。");
        return false;
    }
    QSqlQuery q(db);
    if (!q.exec("SELECT version FROM schema_info WHERE id=1 FOR UPDATE") || !q.next()) {
        db.rollback();
        error = "无法锁定管理操作。";
        return false;
    }
    q.finish();
    q.prepare("SELECT role,status FROM users WHERE id=? FOR SHARE");
    q.addBindValue(m_session.userId);
    if (!q.exec() || !q.next() || q.value(0).toString() != "admin" ||
        q.value(1).toString() != "active") {
        db.rollback();
        error = QString::fromUtf8("管理员权限已失效，请重新登录。");
        return false;
    }
    q.finish();
    // The original category ID column is not auto-increment. Serialize ID allocation
    // with the existing schema marker; no schema change or rebuild is needed.
    if (!q.exec("SELECT version FROM schema_info WHERE id=1 FOR UPDATE") || !q.next()) {
        db.rollback();
        error = QString::fromUtf8("无法锁定分类编号，请重试。");
        return false;
    }
    return true;
}
CategoryResult CategoryService::fail(const QString &message) {
    m_database.connection().rollback();
    return {false, message, 0};
}
CategoryResult CategoryService::commit(qint64 id, const QString &message) {
    if (!Audit::append(m_database.connection(), m_session, "category.write", QString::number(id)))
        return fail("审计未启用或写入失败，操作回滚。");
    if (!m_database.connection().commit())
        return fail(QString::fromUtf8("提交未完成，请刷新确认。"));
    return {true, message, id};
}
CategoryResult CategoryService::save(qint64 id, const QString &input) {
    const auto name = input.trimmed();
    if (name.isEmpty() || name.size() > 50)
        return {false, QString::fromUtf8("分类名称需为 1～50 个字符，不能只填空格。"), 0};
    if (id < 0)
        return {false, QString::fromUtf8("分类编号无效。"), 0};
    QString error;
    if (!begin(error))
        return {false, error, 0};
    QSqlQuery q(m_database.connection());
    const bool create = id == 0;
    if (create) {
        if (!q.exec("SELECT id FROM book_categories ORDER BY id DESC LIMIT 1 FOR UPDATE"))
            return fail(failure(q));
        id = q.next() ? q.value(0).toLongLong() + 1 : 1;
        q.finish();
        if (id > std::numeric_limits<int>::max())
            return fail(QString::fromUtf8("分类编号已用尽，请联系管理员。"));
        q.prepare("INSERT INTO book_categories(id,name) VALUES(?,?)");
        q.addBindValue(id);
        q.addBindValue(name);
    } else {
        q.prepare("SELECT id FROM book_categories WHERE id=? FOR UPDATE");
        q.addBindValue(id);
        if (!q.exec() || !q.next())
            return fail(QString::fromUtf8("分类已不存在，请刷新列表。"));
        q.finish();
        q.prepare("UPDATE book_categories SET name=? WHERE id=?");
        q.addBindValue(name);
        q.addBindValue(id);
    }
    if (!q.exec())
        return fail(failure(q));
    q.finish();
    return commit(id, create ? QString::fromUtf8("分类新增成功，登记图书时即可选择。")
                             : QString::fromUtf8("分类名称已更新，相关图书会显示新名称。"));
}
CategoryResult CategoryService::remove(qint64 id) {
    if (id <= 0)
        return {false, QString::fromUtf8("请先选中分类。"), 0};
    QString error;
    if (!begin(error))
        return {false, error, 0};
    QSqlQuery q(m_database.connection());
    q.prepare("SELECT id FROM book_categories WHERE id=? FOR UPDATE");
    q.addBindValue(id);
    if (!q.exec() || !q.next())
        return fail(QString::fromUtf8("分类已不存在，请刷新列表。"));
    q.finish();
    // Avoid locking books after the category: book editing locks in the opposite
    // order. The FK is the final guard if a concurrent insert committed meanwhile.
    q.prepare("SELECT id FROM books WHERE category_id=? LIMIT 1");
    q.addBindValue(id);
    if (!q.exec())
        return fail(failure(q));
    if (q.next())
        return fail(QString::fromUtf8("仍有图书使用此分类，不能删除；已注销图书也需要保留关联。"));
    q.finish();
    q.prepare("DELETE FROM book_categories WHERE id=?");
    q.addBindValue(id);
    if (!q.exec() || q.numRowsAffected() != 1)
        return fail(failure(q));
    q.finish();
    return commit(id, QString::fromUtf8("未使用的分类已删除。"));
}
