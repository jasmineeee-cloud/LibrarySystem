#include "dataservice.h"
#include <QHash>

namespace {
QString literalLike(QString text){
    text=text.trimmed();text.replace("=","==");text.replace("%","=%");text.replace("_","=_");
    return "%"+text+"%";
}
void dates(QString &sql,QList<QVariant> &values,const QString &field,const ReportFilter &filter){
    if(!filter.from.isValid())return;
    sql+=" AND "+field+">=? AND "+field+"<?";
    values<<filter.from<<filter.to.addDays(1);
}
void keywords(QString &sql,QList<QVariant> &values,const ReportFilter &filter,bool hasBarcode){
    if(!filter.readerKeyword.trimmed().isEmpty()){
        sql+=" AND (r.reader_no LIKE ? ESCAPE '=' OR r.name LIKE ? ESCAPE '=' OR CONVERT(u.username USING utf8mb4) LIKE ? ESCAPE '=')";
        const auto value=literalLike(filter.readerKeyword);values<<value<<value<<value;
    }
    if(!filter.bookKeyword.trimmed().isEmpty()){
        sql+=" AND (b.catalog_no LIKE ? ESCAPE '=' OR b.title LIKE ? ESCAPE '=' OR b.author LIKE ? ESCAPE '='";
        const auto value=literalLike(filter.bookKeyword);values<<value<<value<<value;
        if(hasBarcode){sql+=" OR c.barcode LIKE ? ESCAPE '='";values<<value;}
        sql+=")";
    }
}
}

TableData DataService::report(const QString &resource,const ReportFilter &filter,PageRequest page){
    m_page=page;
    m_resource=resource;QString error;
    if(!authorize(error))return {false,error,{},{}};
    if(!m_session.isAdmin())return {false,QString::fromUtf8("只有管理员可以查看全馆查询与统计。"),{},{}};
    if(filter.readerKeyword.size()>150||filter.bookKeyword.size()>255)return {false,QString::fromUtf8("查询关键词过长，请缩短后重试。"),{},{}};
    if(filter.from.isValid()!=filter.to.isValid()||(filter.from.isValid()&&(filter.from>filter.to||filter.from.year()<1900||filter.to.year()>9998)))return {false,QString::fromUtf8("日期范围无效：开始日期不能晚于结束日期。"),{},{}};
    const QString status=filter.status.isEmpty()?"all":filter.status;
    if(resource.startsWith("stats_")&&(!filter.readerKeyword.trimmed().isEmpty()||!filter.bookKeyword.trimmed().isEmpty()||status!="all"))return {false,QString::fromUtf8("统计页不支持读者、图书或状态筛选。"),{},{}};
    if((resource=="stats_overview"||resource=="stats_category")&&filter.from.isValid())return {false,QString::fromUtf8("当前库存统计不支持历史日期筛选。"),{},{}};
    QList<QVariant> values;QString sql;
    if(resource=="loanhistory"||resource=="overdue"){
        static const QHash<QString,QString> conditions={
            {"all",""},{"current"," AND l.returned_at IS NULL"},{"returned"," AND l.returned_at IS NOT NULL"},
            {"overdue"," AND l.returned_at IS NULL AND l.due_at<NOW()"}
        };
        if(!conditions.contains(status)||(resource=="overdue"&&status!="all"&&status!="overdue"))return {false,QString::fromUtf8("借阅状态筛选无效。"),{},{}};
        sql="SELECT l.id,r.reader_no,r.name,b.catalog_no,b.title,c.barcode,l.borrowed_at,l.due_at,l.returned_at,CASE WHEN l.returned_at IS NOT NULL THEN '已归还' WHEN l.due_at<NOW() THEN '超期未还' ELSE '借阅中' END,l.renewal_count,CASE WHEN COALESCE(l.returned_at,NOW())>l.due_at THEN GREATEST(CEIL(TIMESTAMPDIFF(SECOND,l.due_at,COALESCE(l.returned_at,NOW()))/86400),1) ELSE 0 END,ROUND(CASE WHEN COALESCE(l.returned_at,NOW())>l.due_at THEN GREATEST(CEIL(TIMESTAMPDIFF(SECOND,l.due_at,COALESCE(l.returned_at,NOW()))/86400),1)*l.fine_rate ELSE 0 END,2) FROM loans l JOIN readers r ON r.id=l.reader_id JOIN users u ON u.id=r.user_id JOIN book_copies c ON c.id=l.copy_id JOIN books b ON b.id=c.book_id WHERE 1=1";
        sql+=resource=="overdue"?conditions.value("overdue"):conditions.value(status);
        keywords(sql,values,filter,true);dates(sql,values,"l.borrowed_at",filter);
        sql+=resource=="overdue"?" ORDER BY l.due_at,l.id":" ORDER BY l.borrowed_at DESC,l.id DESC";
        return query(sql,values);
    }
    if(resource=="reservationhistory"){
        const QStringList states={"all","waiting","notified","fulfilled","cancelled","expired"};
        if(!states.contains(status))return {false,QString::fromUtf8("预约状态筛选无效。"),{},{}};
        sql="SELECT rs.id,r.reader_no,r.name,b.catalog_no,b.title,CASE rs.status WHEN 'waiting' THEN '排队中' WHEN 'notified' THEN '待取书' WHEN 'fulfilled' THEN '已完成' WHEN 'cancelled' THEN '已取消' ELSE '已过期' END,rs.reserved_at,rs.pickup_deadline,rs.closed_at,v.queue_position FROM reservations rs JOIN readers r ON r.id=rs.reader_id JOIN users u ON u.id=r.user_id JOIN books b ON b.id=rs.book_id LEFT JOIN v_reservation_queue v ON v.reservation_id=rs.id WHERE 1=1";
        if(status!="all"){sql+=" AND rs.status=?";values<<status;}
        keywords(sql,values,filter,false);dates(sql,values,"rs.reserved_at",filter);
        return query(sql+" ORDER BY rs.reserved_at DESC,rs.id DESC",values);
    }
    if(resource=="stats_overview"){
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
    if(resource=="stats_popular"){
        sql="SELECT ROW_NUMBER() OVER(ORDER BY COUNT(*) DESC,b.id),b.catalog_no,b.title,bc.name,COUNT(*),SUM(l.returned_at IS NOT NULL),SUM(l.returned_at IS NULL) FROM loans l JOIN book_copies c ON c.id=l.copy_id JOIN books b ON b.id=c.book_id JOIN book_categories bc ON bc.id=b.category_id WHERE 1=1";
        dates(sql,values,"l.borrowed_at",filter);
        return query(sql+" GROUP BY b.id,b.catalog_no,b.title,bc.name ORDER BY COUNT(*) DESC,b.id LIMIT 10",values);
    }
    if(resource=="stats_monthly"){
        sql="SELECT DATE_FORMAT(event_at,'%Y-%m'),SUM(kind='borrow'),SUM(kind='return') FROM (SELECT borrowed_at AS event_at,'borrow' AS kind FROM loans UNION ALL SELECT returned_at AS event_at,'return' AS kind FROM loans WHERE returned_at IS NOT NULL) events WHERE 1=1";
        dates(sql,values,"event_at",filter);
        return query(sql+" GROUP BY DATE_FORMAT(event_at,'%Y-%m') ORDER BY 1 DESC",values);
    }
    if(resource=="stats_category"){
        return query("SELECT bc.name,COUNT(v.book_id),COALESCE(SUM(v.total_copies),0),COALESCE(SUM(v.available_copies),0),COALESCE(SUM(v.borrowed_copies),0) FROM book_categories bc LEFT JOIN v_book_catalog v ON v.category=bc.name AND v.status='active' GROUP BY bc.id,bc.name ORDER BY bc.id");
    }
    return {false,QString::fromUtf8("没有找到该查询页面。"),{},{}};
}
