#include "dataservice.h"
#include <QSqlQuery>
#include <QSqlRecord>
#include <QSqlError>
#include <QDate>
#include <QHash>
#include "../core/applog.h"
#include <QScopedValueRollback>

bool DataService::authorize(QString &error) {
    if (!m_database.open(&error))
        return false;
    if (m_session.isGuest())
        return true;
    QSqlQuery q(m_database.connection());
    q.prepare(
        "SELECT u.role,u.status,r.id,r.status,r.valid_until FROM users u LEFT JOIN readers r ON r.user_id=u.id WHERE u.id=?");
    q.addBindValue(m_session.userId);
    if (!q.exec() || !q.next() || q.value(1).toString() != "active" ||
        q.value(0).toString() != m_session.role) {
        error = QString::fromUtf8("登录状态失效或账号已停用，请退出后重新登录。");
        return false;
    }
    const auto readerStatus = q.value(3).toString();
    if (!m_session.isAdmin() &&
        (m_session.role != "reader" || q.value(2).toLongLong() != m_session.readerId ||
         (readerStatus != "active" && readerStatus != "suspended") ||
         q.value(4).toDate() < QDate::currentDate())) {
        error = QString::fromUtf8("读者权限已失效，请联系管理员。");
        return false;
    }
    return true;
}
TableData DataService::query(const QString &sql, const QList<QVariant> &values) {
    TableData data;
    QString statement = sql;
    if (m_page.size != 0) {
        if (m_page.size < 1 || m_page.size > 200 || m_page.index < 0 || m_page.index > 1000000) {
            data.error = "分页参数无效。";
            return data;
        }
        QSqlQuery count(m_database.connection());
        if (!count.prepare("SELECT COUNT(*) FROM (" + sql + ") AS page_total")) {
            data.error = "无法准备分页计数。";
            return data;
        }
        for (const auto &v : values)
            count.addBindValue(v);
        if (!count.exec() || !count.next()) {
            data.error = "读取记录总数失败，请重试。";
            return data;
        }
        data.totalRows = count.value(0).toInt();
        statement += " LIMIT " + QString::number(m_page.size) + " OFFSET " +
                     QString::number(qint64(m_page.index) * m_page.size);
    }
    QSqlQuery q(m_database.connection());
    if (!q.prepare(statement)) {
        data.error = AppLog::databaseFailure("query.prepare", q.lastError().text());
        return data;
    }
    for (const auto &v : values)
        q.addBindValue(v);
    if (!q.exec()) {
        data.error = AppLog::databaseFailure("query.execute", q.lastError().text());
        return data;
    }
    const auto record = q.record();
    // Some ANSI ODBC drivers misdecode column-alias metadata. Keep display
    // labels in Qt; database values continue to be read as Unicode normally.
    static const QHash<QString, QStringList> labels = {
        {"loanhistory",
         {"借阅编号", "读者编号", "读者姓名", "图书编号", "书名", "册条码", "借出时间", "应还时间",
          "归还时间", "借阅状态", "已续借次数", "超期天数", "应计演示罚金（元）"}},
        {"overdue",
         {"借阅编号", "读者编号", "读者姓名", "图书编号", "书名", "册条码", "借出时间", "应还时间",
          "归还时间", "借阅状态", "已续借次数", "超期天数", "应计演示罚金（元）"}},
        {"reservationhistory",
         {"预约编号", "读者编号", "读者姓名", "图书编号", "书名", "状态", "预约时间", "取书截止",
          "结束时间", "当前排队位置"}},
        {"stats_overview", {"统计指标", "数量", "统计口径"}},
        {"stats_popular",
         {"排名", "图书编号", "书名", "分类", "借阅次数", "其中已归还", "其中尚未归还"}},
        {"stats_monthly", {"月份", "当月借出次数", "当月归还次数"}},
        {"stats_category", {"分类", "在馆图书种类", "登记实体册", "可借实体册", "当前借出册"}},
        {"overview_guest", {"图书种类", "可借册数", "当前身份", "访问范围"}},
        {"overview_admin",
         {QString::fromUtf8("图书种类"), QString::fromUtf8("登记读者"),
          QString::fromUtf8("当前借阅"), QString::fromUtf8("超期未还")}},
        {"overview_reader",
         {QString::fromUtf8("我的借阅"), QString::fromUtf8("借阅上限"),
          QString::fromUtf8("超期未还"), QString::fromUtf8("我的预约")}},
        {"categories", {"分类编号", "分类名称", "关联图书数（含已注销）"}},
        {"catalog",
         {QString::fromUtf8("图书编号"), QString::fromUtf8("书名"), QString::fromUtf8("作者"),
          QString::fromUtf8("分类"), QString::fromUtf8("出版社"), QString::fromUtf8("登记册数"),
          QString::fromUtf8("可借册数"), QString::fromUtf8("借出册数"), QString::fromUtf8("状态"),
          "价格（元）", "出版日期", "页数", "备注"}},
        {"readers",
         {QString::fromUtf8("读者编号"), QString::fromUtf8("姓名"), QString::fromUtf8("类别"),
          QString::fromUtf8("登录账号"), QString::fromUtf8("学院／单位"),
          QString::fromUtf8("当前借阅"), QString::fromUtf8("超期册数"), QString::fromUtf8("有效期"),
          QString::fromUtf8("读者状态"), QString::fromUtf8("账号状态")}},
        {"loans",
         {QString::fromUtf8("借阅编号"), QString::fromUtf8("读者"), QString::fromUtf8("书名"),
          QString::fromUtf8("册条码"), QString::fromUtf8("借出时间"), QString::fromUtf8("应还时间"),
          QString::fromUtf8("超期天数")}},
        {"reservations",
         {QString::fromUtf8("预约编号"), QString::fromUtf8("读者"), QString::fromUtf8("书名"),
          QString::fromUtf8("状态"), QString::fromUtf8("预约时间"), QString::fromUtf8("排队位置"),
          QString::fromUtf8("读者编号"), QString::fromUtf8("取书截止"),
          QString::fromUtf8("图书编号")}},
        {"accounts",
         {QString::fromUtf8("账号"), QString::fromUtf8("角色"), QString::fromUtf8("账号状态")}},
        {"myloans",
         {QString::fromUtf8("借阅编号"), QString::fromUtf8("书名"), QString::fromUtf8("册条码"),
          QString::fromUtf8("借出时间"), QString::fromUtf8("应还时间"),
          QString::fromUtf8("归还时间"), QString::fromUtf8("状态"), QString::fromUtf8("已续借次数"),
          "应计演示罚金（元）"}},
        {"myreservations",
         {QString::fromUtf8("预约编号"), QString::fromUtf8("书名"), QString::fromUtf8("状态"),
          QString::fromUtf8("预约时间"), QString::fromUtf8("取书截止"),
          QString::fromUtf8("排队位置"), QString::fromUtf8("图书编号")}},
        {"profile",
         {QString::fromUtf8("读者编号"), QString::fromUtf8("姓名"), QString::fromUtf8("读者类型"),
          QString::fromUtf8("学院／单位"), QString::fromUtf8("邮箱"), QString::fromUtf8("有效期"),
          QString::fromUtf8("账号"), QString::fromUtf8("读者状态"), "性别", "联系电话", "家庭住址",
          "办证日期", "备注"}},
        {"rules",
         {QString::fromUtf8("读者类型"), QString::fromUtf8("借阅上限"),
          QString::fromUtf8("借期（天）"), QString::fromUtf8("续借次数"),
          QString::fromUtf8("续借延长（天）"), QString::fromUtf8("预约上限")}}};
    data.headers = labels.value(m_resource);
    if (data.headers.size() != record.count()) {
        data.error = QString::fromUtf8("查询结果列数与页面定义不匹配。");
        return data;
    }
    while (q.next()) {
        if (m_exporting && data.rows.size() >= 5000) {
            data.rows.clear();
            data.error = "导出超过5000条，请缩小筛选范围；未生成不完整报表。";
            return data;
        }
        QVector<QVariant> row;
        for (int i = 0; i < record.count(); ++i)
            row << q.value(i);
        data.rows << row;
    }
    if (q.lastError().isValid()) {
        data.rows.clear();
        data.error = "读取中断，请重试；未生成不完整报表。";
        return data;
    }
    if (m_page.size == 0)
        data.totalRows = data.rows.size();
    data.success = true;
    return data;
}
TableData DataService::exportData(const QString &resource, const QString &search, bool withdrawn,
                                  bool closed, const ReportFilter &filter, PageRequest page) {
    const QStringList normal = {"catalog", "readers", "loans", "myloans"};
    const QStringList reports = {"loanhistory",    "overdue",       "reservationhistory",
                                 "stats_overview", "stats_popular", "stats_monthly",
                                 "stats_category"};
    if (!normal.contains(resource) && !reports.contains(resource))
        return {false, "该页面不支持导出。", {}, {}};
    QScopedValueRollback<bool> scope(m_exporting, true);
    return reports.contains(resource) ? report(resource, filter, page)
                                      : load(resource, search, withdrawn, closed, page);
}
TableData DataService::overview() {
    m_page = {};
    m_resource = m_session.isGuest()   ? "overview_guest"
                 : m_session.isAdmin() ? "overview_admin"
                                       : "overview_reader";
    QString error;
    if (!authorize(error))
        return {false, error, {}, {}};
    if (m_session.isGuest())
        return query(
            "SELECT (SELECT COUNT(*) FROM books WHERE status='active'),(SELECT COALESCE(SUM(available_copies),0) FROM v_book_catalog),'游客','只读'");
    if (m_session.isAdmin())
        return query(QString::fromUtf8(
            "SELECT (SELECT COUNT(*) FROM books WHERE status='active') AS `图书种类`,(SELECT COUNT(*) FROM readers) AS `登记读者`,(SELECT COUNT(*) FROM loans WHERE returned_at IS NULL) AS `当前借阅`,(SELECT COUNT(*) FROM loans WHERE returned_at IS NULL AND due_at<NOW()) AS `超期未还`"));
    return query(
        QString::fromUtf8(
            "SELECT active_loans AS `我的借阅`,max_loans AS `借阅上限`,overdue_loans AS `超期未还`,(SELECT COUNT(*) FROM reservations WHERE reader_id=? AND status IN('waiting','notified')) AS `我的预约` FROM v_reader_summary WHERE reader_id=?"),
        {m_session.readerId, m_session.readerId});
}
TableData DataService::load(const QString &resource, const QString &search, bool includeWithdrawn,
                            bool includeClosed, PageRequest page) {
    m_page = page;
    m_resource = resource;
    QString error;
    if (!authorize(error))
        return {false, error, {}, {}};
    if (resource == "catalog") {
        if (includeWithdrawn && !m_session.isAdmin())
            return {false, QString::fromUtf8("没有权限查看已注销图书。"), {}, {}};
        QString sql =
            "SELECT v.catalog_no,v.title,v.author,v.category,v.publisher,v.total_copies,v.available_copies,v.borrowed_copies,CASE v.status WHEN 'active' THEN '在馆' ELSE '已注销' END,b.price,b.publication_date,b.page_count,b.remarks FROM v_book_catalog v JOIN books b ON b.id=v.book_id WHERE ";
        sql += includeWithdrawn ? "1=1" : "v.status='active'";
        QList<QVariant> values;
        if (!search.trimmed().isEmpty()) {
            sql +=
                " AND (v.title LIKE ? OR v.author LIKE ? OR v.catalog_no LIKE ? OR v.category LIKE ? OR v.publisher LIKE ? OR b.keywords LIKE ?)";
            const auto keyword = "%" + search.trimmed() + "%";
            values = {keyword, keyword, keyword, keyword, keyword, keyword};
        }
        return query(sql + " ORDER BY v.book_id", values);
    }
    if (resource == "rules")
        return query(QString::fromUtf8(
            "SELECT name AS `读者类型`,max_loans AS `借阅上限`,loan_days AS `借期（天）`,max_renewals AS `续借次数`,renewal_days AS `续借延长（天）`,max_reservations AS `预约上限` FROM reader_types ORDER BY id"));
    if (m_session.isGuest())
        return {
            false, QString::fromUtf8("游客只能查询公开馆藏和规则，请登录后使用读者服务。"), {}, {}};
    if (m_session.isAdmin()) {
        if (resource == "categories")
            return query(
                "SELECT bc.id,bc.name,(SELECT COUNT(*) FROM books b WHERE b.category_id=bc.id) FROM book_categories bc ORDER BY bc.id");
        if (resource == "readers") {
            QString sql =
                "SELECT r.reader_no,r.name,v.reader_type,u.username,r.department,v.active_loans,v.overdue_loans,r.valid_until,CASE r.status WHEN 'active' THEN '正常' WHEN 'suspended' THEN '暂停借阅' ELSE '已注销' END,CASE u.status WHEN 'active' THEN '启用' ELSE '停用' END FROM readers r JOIN users u ON u.id=r.user_id JOIN v_reader_summary v ON v.reader_id=r.id WHERE ";
            sql += includeClosed ? "1=1" : "r.status<>'closed'";
            QList<QVariant> values;
            if (!search.trimmed().isEmpty()) {
                sql +=
                    " AND (r.reader_no LIKE ? OR r.name LIKE ? OR CONVERT(u.username USING utf8mb4) LIKE ? OR r.department LIKE ? OR v.reader_type LIKE ?)";
                const auto keyword = "%" + search.trimmed() + "%";
                values = {keyword, keyword, keyword, keyword, keyword};
            }
            return query(sql + " ORDER BY r.id", values);
        }
        if (resource == "loans")
            return query(QString::fromUtf8(
                "SELECT loan_id AS `借阅编号`,reader_name AS `读者`,title AS `书名`,barcode AS `册条码`,borrowed_at AS `借出时间`,due_at AS `应还时间`,CASE WHEN due_at<NOW() THEN GREATEST(CEIL(TIMESTAMPDIFF(SECOND,due_at,NOW())/86400),1) ELSE 0 END AS `超期天数` FROM v_current_loans ORDER BY loan_id"));
        if (resource == "reservations")
            return query(QString::fromUtf8(
                "SELECT v.reservation_id AS `预约编号`,v.reader_name AS `读者`,v.title AS `书名`,CASE v.status WHEN 'waiting' THEN '排队中' ELSE '待取书' END AS `状态`,v.reserved_at AS `预约时间`,v.queue_position AS `排队位置`,v.reader_no,v.pickup_deadline,b.catalog_no FROM v_reservation_queue v JOIN reservations rs ON rs.id=v.reservation_id JOIN books b ON b.id=rs.book_id ORDER BY v.title,v.queue_position"));
        if (resource == "accounts")
            return query(QString::fromUtf8(
                "SELECT username AS `账号`,CASE role WHEN 'admin' THEN '管理员' ELSE '读者' END AS `角色`,CASE status WHEN 'active' THEN '启用' ELSE '停用' END AS `账号状态` FROM users ORDER BY id"));
    } else {
        if (resource == "myloans")
            return query(
                QString::fromUtf8(
                    "SELECT l.id AS `借阅编号`,b.title AS `书名`,c.barcode AS `册条码`,l.borrowed_at AS `借出时间`,l.due_at AS `应还时间`,l.returned_at AS `归还时间`,CASE WHEN l.returned_at IS NOT NULL THEN '已归还' WHEN l.due_at<NOW() THEN '已超期' ELSE '借阅中' END AS `状态`,l.renewal_count,ROUND(CASE WHEN COALESCE(l.returned_at,NOW())>l.due_at THEN GREATEST(CEIL(TIMESTAMPDIFF(SECOND,l.due_at,COALESCE(l.returned_at,NOW()))/86400),1)*l.fine_rate ELSE 0 END,2) FROM loans l JOIN readers r ON r.id=l.reader_id JOIN book_copies c ON c.id=l.copy_id JOIN books b ON b.id=c.book_id WHERE r.user_id=? ORDER BY l.id DESC"),
                {m_session.userId});
        if (resource == "myreservations")
            return query(
                QString::fromUtf8(
                    "SELECT rs.id AS `预约编号`,b.title AS `书名`,CASE rs.status WHEN 'waiting' THEN '排队中' WHEN 'notified' THEN '待取书' WHEN 'fulfilled' THEN '已完成' WHEN 'cancelled' THEN '已取消' ELSE '已过期' END AS `状态`,rs.reserved_at AS `预约时间`,rs.pickup_deadline AS `取书截止`,v.queue_position AS `排队位置`,b.catalog_no FROM reservations rs JOIN readers r ON r.id=rs.reader_id JOIN books b ON b.id=rs.book_id LEFT JOIN v_reservation_queue v ON v.reservation_id=rs.id WHERE r.user_id=? ORDER BY rs.id DESC"),
                {m_session.userId});
        if (resource == "profile")
            return query(
                QString::fromUtf8(
                    "SELECT r.reader_no AS `读者编号`,r.name AS `姓名`,rt.name AS `读者类型`,r.department AS `学院／单位`,r.email AS `邮箱`,r.valid_until AS `有效期`,u.username AS `账号`,CASE r.status WHEN 'active' THEN '正常' WHEN 'suspended' THEN '暂停借阅' ELSE '已注销' END,r.gender,r.phone,r.address,COALESCE(r.card_date,DATE(r.created_at)),r.remarks FROM readers r JOIN users u ON u.id=r.user_id JOIN reader_types rt ON rt.id=r.reader_type_id WHERE r.user_id=?"),
                {m_session.userId});
    }
    return {false, QString::fromUtf8("没有权限访问该页面。"), {}, {}};
}

namespace {
QString literalLike(QString text) {
    text = text.trimmed();
    text.replace("=", "==");
    text.replace("%", "=%");
    text.replace("_", "=_");
    return "%" + text + "%";
}
void dates(QString &sql, QList<QVariant> &values, const QString &field,
           const ReportFilter &filter) {
    if (!filter.from.isValid())
        return;
    sql += " AND " + field + ">=? AND " + field + "<?";
    values << filter.from << filter.to.addDays(1);
}
void keywords(QString &sql, QList<QVariant> &values, const ReportFilter &filter, bool hasBarcode) {
    if (!filter.readerKeyword.trimmed().isEmpty()) {
        sql +=
            " AND (r.reader_no LIKE ? ESCAPE '=' OR r.name LIKE ? ESCAPE '=' OR CONVERT(u.username USING utf8mb4) LIKE ? ESCAPE '=')";
        const auto value = literalLike(filter.readerKeyword);
        values << value << value << value;
    }
    if (!filter.bookKeyword.trimmed().isEmpty()) {
        sql +=
            " AND (b.catalog_no LIKE ? ESCAPE '=' OR b.title LIKE ? ESCAPE '=' OR b.author LIKE ? ESCAPE '='";
        const auto value = literalLike(filter.bookKeyword);
        values << value << value << value;
        if (hasBarcode) {
            sql += " OR c.barcode LIKE ? ESCAPE '='";
            values << value;
        }
        sql += ")";
    }
}
}

TableData DataService::report(const QString &resource, const ReportFilter &filter,
                              PageRequest page) {
    m_page = page;
    m_resource = resource;
    QString error;
    if (!authorize(error))
        return {false, error, {}, {}};
    if (!m_session.isAdmin())
        return {false, QString::fromUtf8("只有管理员可以查看全馆查询与统计。"), {}, {}};
    if (filter.readerKeyword.size() > 150 || filter.bookKeyword.size() > 255)
        return {false, QString::fromUtf8("查询关键词过长，请缩短后重试。"), {}, {}};
    if (filter.from.isValid() != filter.to.isValid() ||
        (filter.from.isValid() &&
         (filter.from > filter.to || filter.from.year() < 1900 || filter.to.year() > 9998)))
        return {false, QString::fromUtf8("日期范围无效：开始日期不能晚于结束日期。"), {}, {}};
    const QString status = filter.status.isEmpty() ? "all" : filter.status;
    if (resource.startsWith("stats_") &&
        (!filter.readerKeyword.trimmed().isEmpty() || !filter.bookKeyword.trimmed().isEmpty() ||
         status != "all"))
        return {false, QString::fromUtf8("统计页不支持读者、图书或状态筛选。"), {}, {}};
    if ((resource == "stats_overview" || resource == "stats_category") && filter.from.isValid())
        return {false, QString::fromUtf8("当前库存统计不支持历史日期筛选。"), {}, {}};
    QList<QVariant> values;
    QString sql;
    if (resource == "loanhistory" || resource == "overdue") {
        static const QHash<QString, QString> conditions = {
            {"all", ""},
            {"current", " AND l.returned_at IS NULL"},
            {"returned", " AND l.returned_at IS NOT NULL"},
            {"overdue", " AND l.returned_at IS NULL AND l.due_at<NOW()"}};
        if (!conditions.contains(status) ||
            (resource == "overdue" && status != "all" && status != "overdue"))
            return {false, QString::fromUtf8("借阅状态筛选无效。"), {}, {}};
        sql =
            "SELECT l.id,r.reader_no,r.name,b.catalog_no,b.title,c.barcode,l.borrowed_at,l.due_at,l.returned_at,CASE WHEN l.returned_at IS NOT NULL THEN '已归还' WHEN l.due_at<NOW() THEN '超期未还' ELSE '借阅中' END,l.renewal_count,CASE WHEN COALESCE(l.returned_at,NOW())>l.due_at THEN GREATEST(CEIL(TIMESTAMPDIFF(SECOND,l.due_at,COALESCE(l.returned_at,NOW()))/86400),1) ELSE 0 END,ROUND(CASE WHEN COALESCE(l.returned_at,NOW())>l.due_at THEN GREATEST(CEIL(TIMESTAMPDIFF(SECOND,l.due_at,COALESCE(l.returned_at,NOW()))/86400),1)*l.fine_rate ELSE 0 END,2) FROM loans l JOIN readers r ON r.id=l.reader_id JOIN users u ON u.id=r.user_id JOIN book_copies c ON c.id=l.copy_id JOIN books b ON b.id=c.book_id WHERE 1=1";
        sql += resource == "overdue" ? conditions.value("overdue") : conditions.value(status);
        keywords(sql, values, filter, true);
        dates(sql, values, "l.borrowed_at", filter);
        sql += resource == "overdue" ? " ORDER BY l.due_at,l.id"
                                     : " ORDER BY l.borrowed_at DESC,l.id DESC";
        return query(sql, values);
    }
    if (resource == "reservationhistory") {
        const QStringList states = {"all",       "waiting",   "notified",
                                    "fulfilled", "cancelled", "expired"};
        if (!states.contains(status))
            return {false, QString::fromUtf8("预约状态筛选无效。"), {}, {}};
        sql =
            "SELECT rs.id,r.reader_no,r.name,b.catalog_no,b.title,CASE rs.status WHEN 'waiting' THEN '排队中' WHEN 'notified' THEN '待取书' WHEN 'fulfilled' THEN '已完成' WHEN 'cancelled' THEN '已取消' ELSE '已过期' END,rs.reserved_at,rs.pickup_deadline,rs.closed_at,v.queue_position FROM reservations rs JOIN readers r ON r.id=rs.reader_id JOIN users u ON u.id=r.user_id JOIN books b ON b.id=rs.book_id LEFT JOIN v_reservation_queue v ON v.reservation_id=rs.id WHERE 1=1";
        if (status != "all") {
            sql += " AND rs.status=?";
            values << status;
        }
        keywords(sql, values, filter, false);
        dates(sql, values, "rs.reserved_at", filter);
        return query(sql + " ORDER BY rs.reserved_at DESC,rs.id DESC", values);
    }
    if (resource == "stats_overview") {
        return query(QString::fromUtf8(R"(
SELECT '在馆图书种类',(SELECT COUNT(*) FROM books WHERE status='active'),'按图书资料计数，已注销图书不计入'
UNION ALL SELECT '登记实体册',(SELECT COUNT(*) FROM book_copies),'全部登记册，包含维修、丢失和已注销册'
UNION ALL SELECT '在馆实体册',(SELECT COUNT(*) FROM book_copies c JOIN books b ON b.id=c.book_id WHERE b.status='active' AND c.status<>'withdrawn'),'在馆图书的未注销册，包含维修和丢失册'
UNION ALL SELECT '可借实体册',(SELECT COALESCE(SUM(available_copies),0) FROM v_book_catalog),'正常流通且未借出的实体册；办理时仍须遵守预约顺序'
UNION ALL SELECT '当前借阅',(SELECT COUNT(*) FROM loans WHERE returned_at IS NULL),'尚未归还的借阅记录'
UNION ALL SELECT '超期未还',(SELECT COUNT(*) FROM loans WHERE returned_at IS NULL AND due_at<NOW()),'已超过应还时间且尚未归还'
UNION ALL SELECT '累计借阅',(SELECT COUNT(*) FROM loans),'每次借出计一次，续借不额外增加借阅次数'
UNION ALL SELECT '累计归还',(SELECT COUNT(*) FROM loans WHERE returned_at IS NOT NULL),'已经填写归还时间的借阅记录'
UNION ALL SELECT '登记读者',(SELECT COUNT(*) FROM readers),'包含暂停和已注销的历史读者'
UNION ALL SELECT '有效读者',(SELECT COUNT(*) FROM readers r JOIN users u ON u.id=r.user_id WHERE r.status='active' AND u.status='active' AND r.valid_until>=CURRENT_DATE()),'账号启用、资格正常、证件未过期'
UNION ALL SELECT '有效预约',(SELECT COUNT(*) FROM reservations WHERE status IN('waiting','notified')),'排队中与待取书预约'
UNION ALL SELECT '累计预约',(SELECT COUNT(*) FROM reservations),'包含已完成、已取消、已过期记录'
)"));
    }
    if (resource == "stats_popular") {
        sql =
            "SELECT ROW_NUMBER() OVER(ORDER BY COUNT(*) DESC,b.id),b.catalog_no,b.title,bc.name,COUNT(*),SUM(l.returned_at IS NOT NULL),SUM(l.returned_at IS NULL) FROM loans l JOIN book_copies c ON c.id=l.copy_id JOIN books b ON b.id=c.book_id JOIN book_categories bc ON bc.id=b.category_id WHERE 1=1";
        dates(sql, values, "l.borrowed_at", filter);
        return query(
            sql +
                " GROUP BY b.id,b.catalog_no,b.title,bc.name ORDER BY COUNT(*) DESC,b.id LIMIT 10",
            values);
    }
    if (resource == "stats_monthly") {
        sql =
            "SELECT DATE_FORMAT(event_at,'%Y-%m'),SUM(kind='borrow'),SUM(kind='return') FROM (SELECT borrowed_at AS event_at,'borrow' AS kind FROM loans UNION ALL SELECT returned_at AS event_at,'return' AS kind FROM loans WHERE returned_at IS NOT NULL) events WHERE 1=1";
        dates(sql, values, "event_at", filter);
        return query(sql + " GROUP BY DATE_FORMAT(event_at,'%Y-%m') ORDER BY 1 DESC", values);
    }
    if (resource == "stats_category") {
        return query(
            "SELECT bc.name,COUNT(v.book_id),COALESCE(SUM(v.total_copies),0),COALESCE(SUM(v.available_copies),0),COALESCE(SUM(v.borrowed_copies),0) FROM book_categories bc LEFT JOIN v_book_catalog v ON v.category=bc.name AND v.status='active' GROUP BY bc.id,bc.name ORDER BY bc.id");
    }
    return {false, QString::fromUtf8("没有找到该查询页面。"), {}, {}};
}
