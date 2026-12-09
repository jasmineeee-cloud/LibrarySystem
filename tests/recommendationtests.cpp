#include "../src/recommendation/recommendationservice.h"
#include "../src/core/audit.h"
#include "../src/core/authservice.h"
#include "../src/services/bookservice.h"
#include "../src/services/categoryservice.h"
#include "../src/backup/backupservice.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QTemporaryDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QCryptographicHash>
#include <cstdio>
extern void check(bool, const char *);
void runRecommendationTests() {
    Database database;
    QString error;
    check(database.open(&error), "reading test isolated database opens");
    auto db = database.connection();
    auto sql = [&](const QString &s, const QList<QVariant> &args = QList<QVariant>{}) {
        QSqlQuery q(db);
        q.prepare(s);
        for (const auto &v : args)
            q.addBindValue(v);
        bool ok = q.exec();
        if (!ok)
            fprintf(stderr, "Reading setup: %s\n", qPrintable(q.lastError().text()));
        return ok;
    };
    auto scalar = [&](const QString &s) {
        QSqlQuery q(db);
        if (!q.exec(s) || !q.next())
            return QVariant();
        return q.value(0);
    };
    Session admin;
    admin.userId = 1;
    admin.role = "admin";
    admin.username = "admin";
    auto confirmed = [&](const QString &a, const QString &o) {
        auto s = admin;
        s.confirmationToken = Audit::issue(admin, "BackendTest-Only123!", a, o);
        return s;
    };
    check(sql("DROP TABLE reading_feedback,reading_categories,reading_settings"),
          "simulate existing database before recommendation module");
    check(!RecommendationService(admin).install().success,
          "module installation requires confirmation");
    auto installer = confirmed("recommend.enable", "reading");
    check(RecommendationService(installer).install().success,
          "explicit optional module installation");
    installer = confirmed("recommend.enable", "reading");
    check(RecommendationService(installer).install().success,
          "module installation safely repeatable");
    check(!RecommendationService(admin).recommend().success,
          "administrator cannot read personal recommendations");
    Session guest;
    guest.role = "guest";
    check(!RecommendationService(guest).preferences().success, "guest cannot read interests");
    check(RecommendationService::normalizeKeywords(" C++,c++, 数据库；数据库、Qt ") ==
              QStringList({"c++", "数据库", "qt"}),
          "keywords normalized and deduplicated");
    check(
        sql("INSERT INTO users(username,password_hash,role) VALUES('reading_test_user','test-only','reader')"),
        "create reading fixture account");
    qint64 uid = scalar("SELECT LAST_INSERT_ID()").toLongLong();
    check(
        sql("INSERT INTO readers(user_id,reader_type_id,reader_no,name,department,email,valid_until) VALUES(?,1,'READING-TEST','Reading fixture','Test','test@example.invalid',DATE_ADD(CURRENT_DATE,INTERVAL 2 YEAR))",
            {uid}),
        "create reading fixture profile");
    qint64 rid = scalar("SELECT LAST_INSERT_ID()").toLongLong();
    Session reader;
    reader.userId = uid;
    reader.readerId = rid;
    reader.role = "reader";
    Session forged = reader;
    forged.readerId = 1;
    check(!RecommendationService(forged).preferences().success,
          "reader cannot impersonate another profile");
    auto cold = RecommendationService(reader).recommend();
    check(cold.success && cold.profile.contains("尚无兴趣信号"),
          "new reader gets explicit cold-start fallback");
    ReadingPreferences prefs = RecommendationService(reader).preferences();
    check(prefs.success && prefs.categories.size() >= 2 && prefs.selected.isEmpty(),
          "new reader sees categories and empty preferences");
    check(RecommendationService(reader).savePreferences({1}, "C++, 数据库, C++").success,
          "save deduplicated interests with audit");
    prefs = RecommendationService(reader).preferences();
    check(prefs.success && prefs.selected == QSet<int>{1} && prefs.keywords == "c++, 数据库",
          "preferences round trip");
    check(!RecommendationService(reader).savePreferences({999999}, "Changed").success,
          "unknown category rejected");
    check(RecommendationService(reader).preferences().keywords == "c++, 数据库",
          "invalid category leaves previous interests intact");
    check(!RecommendationService(reader).savePreferences({1}, QString(501, 'x')).success,
          "overlong keyword input rejected");
    check(!RecommendationService(reader).savePreferences({1}, "a,b,c,d,e,f,g,h,i,j,k").success,
          "more than ten keywords rejected");
    BookRecord b;
    b.catalogNo = "READING-SCORE";
    b.title = "C++ 数据库基础";
    b.author = "Fixture";
    b.publisher = "Fixture";
    b.categoryId = 1;
    auto book = BookService(admin).saveBook(b);
    check(book.success, "create recommendation score fixture");
    check(BookService(admin)
              .addCopies(book.id, "READING-CP", 1, 1, "Test", QDate::currentDate())
              .success,
          "add available reading fixture copy");
    auto find = [&](qint64 id) {
        auto result = RecommendationService(reader).recommend();
        for (const auto &entry : result.books)
            if (entry.id == id)
                return entry;
        return RecommendedBook{};
    };
    auto ranked = find(book.id);
    check(ranked.id == book.id && ranked.score == 60,
          "score is category30 plus keywords20 plus stock10");
    check(ranked.reason.contains("+30") && ranked.reason.contains("c++") &&
              ranked.reason.contains("+20") && ranked.available == 1,
          "recommendation explains actual score and stock");
    auto again = RecommendationService(reader).recommend();
    check(again.success && again.books.size() <= 20, "recommendations limited to twenty");
    check(RecommendationService(reader).feedback(book.id, "interested").success,
          "interested feedback persists");
    check(find(book.id).score == 70, "interested category feedback adds ten points");
    check(RecommendationService(reader).feedback(book.id, "hidden").success, "hide recommendation");
    check(find(book.id).id == 0, "hidden book excluded");
    check(!RecommendationService(reader).feedback(book.id, "bad-verdict").success,
          "invalid feedback rejected");
    check(!RecommendationService(reader).feedback(999999, "hidden").success,
          "missing book feedback rejected");
    check(RecommendationService(reader).resetFeedback().success && find(book.id).score == 60,
          "reset feedback restores hidden recommendations and clears bonuses");
    check(sql("INSERT INTO reservations(reader_id,book_id,status) VALUES(?,?,'waiting')",
              {rid, book.id}),
          "create active reservation fixture");
    check(find(book.id).id == 0, "own active reservation excluded");
    check(
        sql("UPDATE reservations SET status='cancelled',closed_at=NOW() WHERE reader_id=?", {rid}),
        "cancel fixture reservation");
    check(find(book.id).score == 60, "cancelled reservation does not influence interest history");
    check(
        sql("INSERT INTO loans(reader_id,copy_id,borrowed_at,due_at) SELECT ?,id,NOW(),DATE_ADD(NOW(),INTERVAL 7 DAY) FROM book_copies WHERE book_id=?",
            {rid, book.id}),
        "create active loan fixture");
    check(find(book.id).id == 0, "currently borrowed book excluded");
    check(sql("UPDATE loans SET returned_at=NOW() WHERE reader_id=?", {rid}),
          "return fixture loan");
    ranked = find(book.id);
    check(ranked.id == book.id && ranked.score == 80 && ranked.reason.contains("近90天"),
          "recent borrowing adds explainable category history points");
    check(
        sql("UPDATE loans SET borrowed_at=DATE_SUB(NOW(),INTERVAL 100 DAY),due_at=DATE_SUB(NOW(),INTERVAL 90 DAY) WHERE reader_id=?",
            {rid}),
        "age fixture loan outside recent window");
    check(find(book.id).score == 60, "old history excluded from ninety-day profile");
    check(sql("UPDATE users SET status='disabled' WHERE id=?", {uid}),
          "disable reading fixture account");
    check(!RecommendationService(reader).recommend().success &&
              !RecommendationService(reader).savePreferences({}, "").success,
          "disabled user cannot read or write reading module");
    sql("UPDATE users SET status='active' WHERE id=?", {uid});
    Session other;
    other.userId = 2;
    other.readerId = 1;
    other.role = "reader";
    check(RecommendationService(other).feedback(book.id, "hidden").success,
          "other reader stores independent feedback");
    check(find(book.id).id == book.id, "other reader feedback cannot hide my book");
    check(
        sql("CREATE TRIGGER reading_reject_audit BEFORE INSERT ON audit_log FOR EACH ROW SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT='test reading audit rejection'"),
        "inject reading audit failure");
    check(!RecommendationService(reader).savePreferences({2}, "Changed").success,
          "interest write fails when audit fails");
    check(RecommendationService(reader).preferences().keywords == "c++, 数据库",
          "interest transaction rolls back on audit failure");
    check(!RecommendationService(reader).feedback(book.id, "hidden").success &&
              find(book.id).id == book.id,
          "feedback transaction rolls back on audit failure");
    sql("DROP TRIGGER reading_reject_audit");
    check(RecommendationService(reader).feedback(book.id, "interested").success,
          "prepare feedback for backup");
    QTemporaryDir files("test-runs/reading-backup-XXXXXX");
    QString path = files.path() + "/reading.json";
    check(BackupService(admin).backup(path).success, "backup includes enabled reading module");
    QFile file(path);
    file.open(QIODevice::ReadOnly);
    auto root = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    check(root.value("version").toInt() == 2 &&
              root.value("payload").toObject().value("tables").toObject().size() == 15,
          "version two backup has fifteen tables");
    const QString target = "library_restore_reading";
    auto restored = BackupService(confirmed("database.restore", target)).restore(path, target);
    check(restored.success, "restore reading module data");
    check(scalar("SELECT keywords FROM `" + target +
                 "`.reading_settings WHERE reader_id=" + QString::number(rid))
                  .toString() == "c++, 数据库",
          "restored interests match source");
    check(scalar("SELECT verdict FROM `" + target + "`.reading_feedback WHERE reader_id=" +
                 QString::number(rid) + " AND book_id=" + QString::number(book.id))
                  .toString() == "interested",
          "restored feedback matches source");

    auto before = RecommendationService(reader).recommend();
    bool sorted = true, unique = true;
    QSet<qint64> seen;
    for (int i = 0; i < before.books.size(); ++i) {
        const auto &entry = before.books[i];
        if (seen.contains(entry.id))
            unique = false;
        seen.insert(entry.id);
        if (i && before.books[i - 1].score < entry.score)
            sorted = false;
    }
    check(sorted && unique, "ranking sorted descending without duplicate books");
    b.id = 0;
    b.catalogNo = "READING-WITHDRAWN";
    auto gone = BookService(admin).saveBook(b);
    auto withdrawer = confirmed("book.withdraw", QString::number(gone.id));
    check(gone.success && BookService(withdrawer).withdrawBook(gone.id).success,
          "create withdrawn recommendation fixture");
    check(find(gone.id).id == 0 &&
              !RecommendationService(reader).feedback(gone.id, "interested").success,
          "withdrawn books excluded from recommendations and feedback");
    auto category = CategoryService(admin).save(0, "Reading temporary interest");
    check(category.success, "create interest-only category");
    check(RecommendationService(reader).savePreferences({int(category.id)}, "KeepKeyword").success,
          "select category without books");
    check(CategoryService(admin).remove(category.id).success,
          "unused category deletion safely removes obsolete interest link");
    prefs = RecommendationService(reader).preferences();
    check(prefs.success && prefs.selected.isEmpty() && prefs.keywords == "keepkeyword",
          "category cascade preserves keyword settings");
    check(RecommendationService(reader).savePreferences({}, "").success &&
              RecommendationService(reader).preferences().keywords.isEmpty(),
          "empty preferences explicitly clear saved choices");
    // Produce a genuine old-format manifest with a matching checksum.
    auto payload = root.value("payload").toObject();
    auto tables = payload.value("tables").toObject();
    for (auto name : {"reading_settings", "reading_categories", "reading_feedback"})
        tables.remove(name);
    payload["tables"] = tables;
    root["payload"] = payload;
    root["version"] = 1;
    root["sha256"] = QString::fromLatin1(
        QCryptographicHash::hash(QJsonDocument(payload).toJson(QJsonDocument::Compact),
                                 QCryptographicHash::Sha256)
            .toHex());
    file.open(QIODevice::WriteOnly | QIODevice::Truncate);
    file.write(QJsonDocument(root).toJson());
    file.close();
    check(BackupService(admin).inspect(path).success, "old twelve-table backup remains accepted");
    const QString oldTarget = "library_restore_reading_legacy";
    check(BackupService(confirmed("database.restore", oldTarget)).restore(path, oldTarget).success,
          "legacy backup restores using current template");
    check(scalar("SELECT COUNT(*) FROM `" + oldTarget + "`.reading_settings").toInt() == 0,
          "legacy restore starts with empty recommendation interests");
}
