#include "audit.h"
#include "revisionservice.h"
#include <QSqlQuery>
#include <QDate>

RevisionResult RevisionService::markRead(qint64 id){QString error;if(!authorize(error)||m_session.isGuest())return {false,error.isEmpty()?"请先登录。":error,0};QSqlQuery q(m_database.connection());q.prepare("UPDATE messages SET is_read=1 WHERE id=? AND user_id=?");q.addBindValue(id);q.addBindValue(m_session.userId);if(!q.exec())return {false,"标记失败。",0};return {true,"仅将自己的消息标记为已读。",id};}
RevisionResult RevisionService::lockOverdue(qint64 loanId){
 QString error;if(!authorize(error,true))return {false,error,0};auto db=m_database.connection();
 if(!Audit::consume(db,m_session,"account.lockoverdue",QString::number(loanId)))return {false,"请再次验证管理员身份。",0};
 if(!db.transaction())return {false,"无法开始操作。",0};QSqlQuery q(db);
 q.prepare("UPDATE users u JOIN readers r ON r.user_id=u.id JOIN loans l ON l.reader_id=r.id SET u.status='disabled' WHERE l.id=? AND l.returned_at IS NULL AND l.due_at<NOW() AND u.role='reader'");q.addBindValue(loanId);
 if(!q.exec()||q.numRowsAffected()<1)return fail("账号锁定失败，记录不是超期未还或账号已经锁定。");q.finish();
 if(!Audit::append(db,m_session,"account.lockoverdue",QString::number(loanId))||!db.commit())return fail("审计或提交失败，操作回滚。");
 return {true,"超期读者账号已锁定；可在账号维护中解锁。",loanId};
}
TableData RevisionService::advancedCatalog(const QVariantMap &filter){
 QString error;if(!authorize(error))return {false,error,{},{}};
 QString sql="SELECT v.catalog_no,v.title,v.author,v.category,v.publisher,v.total_copies,v.available_copies,v.borrowed_copies,'在馆',b.price,b.publication_date,b.page_count,b.remarks FROM v_book_catalog v JOIN books b ON b.id=v.book_id WHERE v.status='active'";QList<QVariant> args;
 const auto keyword=filter.value("keyword").toString().trimmed();if(!keyword.isEmpty()){sql+=" AND (v.title LIKE ? OR v.catalog_no LIKE ? OR v.author LIKE ? OR b.keywords LIKE ?)";for(int i=0;i<4;++i)args<<"%"+keyword+"%";}
 for(const auto &key:QStringList{"publisher","category"})if(!filter.value(key).toString().trimmed().isEmpty()){sql+=" AND v."+key+" LIKE ?";args<<"%"+filter.value(key).toString().trimmed()+"%";}
 bool hasMin=!filter.value("min_price").toString().isEmpty(),hasMax=!filter.value("max_price").toString().isEmpty();double min=0,max=0;bool ok=true;
 if(hasMin){min=filter.value("min_price").toString().toDouble(&ok);if(!ok||min<0)return {false,"最低价格无效。",{},{}};sql+=" AND b.price>=?";args<<QString::number(min,'f',2);}
 if(hasMax){max=filter.value("max_price").toString().toDouble(&ok);if(!ok||max<0|| (hasMin&&min>max))return {false,"最高价格无效或小于最低价格。",{},{}};sql+=" AND b.price<=?";args<<QString::number(max,'f',2);}
 const auto start=filter.value("published_from").toString(),end=filter.value("published_to").toString();if(!start.isEmpty()||!end.isEmpty()){auto from=QDate::fromString(start,Qt::ISODate),to=QDate::fromString(end,Qt::ISODate);if(!from.isValid()||!to.isValid()||from>to)return {false,"出版日期请填写有效的起止 yyyy-MM-dd。",{},{}};sql+=" AND b.publication_date>=? AND b.publication_date<=?";args<<from<<to;}
 return query(sql+" ORDER BY v.book_id",{"图书编号","书名","作者","分类","出版社","登记册数","可借册数","借出册数","状态","价格（元）","出版日期","页数","备注"},args);
}
