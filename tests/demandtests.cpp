#include "../src/analytics/demandservice.h"
#include "../src/services/circulationservice.h"
#include "../src/services/bookservice.h"
#include <QSqlQuery>
#include <QSqlError>
#include <cstdio>
extern void check(bool, const char *);
void runDemandTests() {
    DemandParameters p;
    p.budgetCents = 6000;
    p.maxPerTitle = 20;
    DemandRow a;
    a.id = 1;
    a.loans = 90;
    a.queue = 6;
    a.circulating = 1;
    a.borrowed = 1;
    a.returnedSamples = 8;
    a.averageDays = 30;
    a.priceCents = 3000;
    DemandRow unknown = a;
    unknown.id = 2;
    unknown.priceCents = -1;
    unknown.queue = 2;
    DemandRow free = a;
    free.id = 3;
    free.priceCents = 0;
    free.queue = 1;
    auto plan = DemandService::plan({a, unknown, free}, p);
    check(plan.success && plan.costCents == 6000, "procurement budget uses exact cents");
    auto planned = [&](qint64 id) {
        for (const auto &r : plan.rows)
            if (r.id == id)
                return r;
        return DemandRow{};
    };
    check(planned(1).wanted == 20 && planned(1).allocated == 2,
          "per-title cap and budget allocation applied");
    check(planned(2).allocated == 0 && plan.unknownPrices == 1,
          "unknown price requires quotation and gets no allocation");
    check(planned(3).allocated == 20, "known zero price remains distinct from missing price");
    check(planned(1).projectedDemand == 30, "planning horizon scales historical demand");
    auto table = DemandService::table(plan);
    bool shape = table.headers.size() == 19;
    for (const auto &row : table.rows)
        shape = shape && row.size() == 19;
    check(shape, "analysis export table has consistent columns");
    bool hasNull = false;
    for (const auto &row : table.rows)
        if (row[16].isNull() && row[17].isNull())
            hasNull = true;
    check(hasNull, "unknown price and amount preserved as null");
    p.windowDays = 6;
    check(!DemandService::plan({}, p).success, "invalid analysis window rejected");
    p.windowDays = 90;
    p.budgetCents = -1;
    check(!DemandService::plan({}, p).success, "negative budget rejected");
    p.budgetCents = 100000000001LL;
    check(!DemandService::plan({}, p).success, "budget upper limit enforced");
    p.budgetCents = 0;
    plan = DemandService::plan({a}, p);
    check(plan.success && plan.costCents == 0 && plan.rows[0].allocated == 0,
          "zero budget produces no paid purchases");
    DemandRow idle;
    idle.id = 10;
    idle.circulating = 3;
    plan = DemandService::plan({idle}, p);
    check(plan.rows[0].idle && plan.rows[0].wanted == 0,
          "idle stock suggested for review rather than automatic withdrawal");
    DemandRow busy = idle;
    busy.borrowed = 1;
    plan = DemandService::plan({busy}, p);
    check(!plan.rows[0].idle, "long borrowed book is not classified as idle");
    DemandRow noSamples = a;
    noSamples.loans = 9;
    noSamples.queue = 0;
    noSamples.returnedSamples = 0;
    noSamples.averageDays = 1;
    p.budgetCents = 1000000;
    plan = DemandService::plan({noSamples}, p);
    check(plan.rows[0].wanted == 3 && plan.rows[0].advice.contains("30天"),
          "sparse turnover samples use explicit thirty-day assumption");
    Database database;
    QString error;
    check(database.open(&error), "demand tests use isolated database");
    auto db = database.connection();
    auto run = [&](const QString &s, const QList<QVariant> &args = QList<QVariant>{}) {
        QSqlQuery q(db);
        q.prepare(s);
        for (const auto &v : args)
            q.addBindValue(v);
        const bool ok = q.exec();
        if (!ok)
            fprintf(stderr, "Demand setup: %s\n", qPrintable(q.lastError().text()));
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
    QVector<Session> readers;
    for (int i = 0; i < 5; ++i) {
        run("INSERT INTO users(username,password_hash,role) VALUES(?,'isolated-only','reader')",
            {QString("demand_reader_%1").arg(i)});
        auto uid = scalar("SELECT LAST_INSERT_ID()").toLongLong();
        run("INSERT INTO readers(user_id,reader_type_id,reader_no,name,department,valid_until) VALUES(?,1,?,'Demand fixture','Test',DATE_ADD(CURRENT_DATE,INTERVAL 2 YEAR))",
            {uid, QString("DM-R%1").arg(i)});
        Session s;
        s.userId = uid;
        s.readerId = scalar("SELECT LAST_INSERT_ID()").toLongLong();
        s.role = "reader";
        readers << s;
    }
    auto book = [&](const QString &code, int category, const QString &keywords, int copies) {
        BookRecord b;
        b.catalogNo = code;
        b.title = code;
        b.author = "Fixture";
        b.publisher = "Fixture";
        b.categoryId = category;
        b.keywords = keywords;
        auto created = BookService(admin).saveBook(b);
        check(created.success, "create supply fixture book");
        if (copies)
            check(BookService(admin)
                      .addCopies(created.id, code + "-C", 1, copies, "Test", QDate::currentDate())
                      .success,
                  "create supply fixture copies");
        return created.id;
    };
    const auto source = book("DM-SOURCE", 1, "cpp, shared", 1),
               alternative = book("DM-ALT", 1, "cpp", 1),
               queuedAlt = book("DM-QUEUED", 1, "shared", 1),
               different = book("DM-DIFFERENT", 2, "other", 1),
               common = book("DM-COMMON", 2, "shared", 1), empty = book("DM-EMPTY", 1, "cpp", 0),
               idleBook = book("DM-IDLE", 2, "", 2);
    Q_UNUSED(alternative);
    Q_UNUSED(different);
    Q_UNUSED(common);
    Q_UNUSED(empty);
    const auto copy =
        scalar("SELECT id FROM book_copies WHERE book_id=" + QString::number(source)).toLongLong();
    for (int i = 0; i < 6; ++i)
        check(
            run("INSERT INTO loans(reader_id,copy_id,borrowed_at,due_at,returned_at) VALUES(?,?,DATE_SUB(NOW(),INTERVAL ? DAY),DATE_SUB(NOW(),INTERVAL ? DAY),DATE_SUB(NOW(),INTERVAL ? DAY))",
                {readers[0].readerId, copy, 20 + i * 10, 5 + i * 10, 10 + i * 10}),
            "insert historical turnover fixture");
    check(
        run("INSERT INTO loans(reader_id,copy_id,borrowed_at,due_at) VALUES(?,?,NOW(),DATE_ADD(NOW(),INTERVAL 8 DAY))",
            {readers[0].readerId, copy}),
        "insert current borrowed fixture");
    auto currentLoan = scalar("SELECT LAST_INSERT_ID()").toLongLong();
    check(
        run("INSERT INTO reservations(reader_id,book_id,reserved_at) VALUES(?,?,DATE_SUB(NOW(),INTERVAL 2 MINUTE)),(?,?,DATE_SUB(NOW(),INTERVAL 1 MINUTE))",
            {readers[1].readerId, source, readers[2].readerId, source}),
        "create FIFO queue fixtures");
    check(
        run("INSERT INTO reservations(reader_id,book_id,status,reserved_at,pickup_deadline) VALUES(?,?,'notified',DATE_SUB(NOW(),INTERVAL 4 DAY),DATE_SUB(NOW(),INTERVAL 1 DAY))",
            {readers[3].readerId, source}),
        "create expired pickup fixture");
    check(run("INSERT INTO reservations(reader_id,book_id) VALUES(?,?)",
              {readers[0].readerId, queuedAlt}),
          "create reserved alternative fixture");
    auto first = DemandService(readers[1]).queue("DM-SOURCE"),
         second = DemandService(readers[2]).queue("DM-SOURCE");
    check(first.success && first.position == 1 && second.position == 2,
          "queue positions follow reservation time and id");
    check(first.queue == 2 && first.staleQueue == 1,
          "expired pickup separated from effective queue");
    check(first.lowDays == 8 && first.highDays >= first.lowDays,
          "head estimate uses actual due date");
    check(second.lowDays > first.lowDays + 9 && second.samples == 6,
          "later queue estimate uses observed turnover samples");
    check(first.canCancel && !first.canReserve, "own active reservation exposes cancel only");
    auto waiting = DemandService(readers[4]).queue("DM-SOURCE");
    check(waiting.success && waiting.canReserve && waiting.position == 0,
          "new reader gets hypothetical join estimate and reservation action");
    auto stale = DemandService(readers[3]).queue("DM-SOURCE");
    check(stale.success && stale.position == 0 && !stale.canCancel && stale.lowDays < 0,
          "expired own pickup gives no active position or estimate");
    auto has = [&](const QueueInsight &r, const QString &code) {
        for (const auto &b : r.alternatives)
            if (b.code == code)
                return true;
        return false;
    };
    check(has(first, "DM-ALT") && has(first, "DM-COMMON"),
          "alternatives match category or literal shared keywords");
    check(!has(first, "DM-QUEUED") && !has(first, "DM-DIFFERENT") && !has(first, "DM-EMPTY") &&
              !has(first, "DM-SOURCE"),
          "alternatives exclude queued unrelated unavailable and original books");
    check(first.alternatives.size() <= 10, "alternatives limited to ten");
    check(
        run("UPDATE loans SET borrowed_at=DATE_SUB(NOW(),INTERVAL 5 DAY),due_at=DATE_SUB(NOW(),INTERVAL 1 DAY) WHERE id=?",
            {currentLoan}),
        "create overdue uncertainty");
    auto overdue = DemandService(readers[1]).queue("DM-SOURCE");
    check(overdue.success && overdue.overdue == 1 && overdue.lowDays < 0 &&
              overdue.estimate.contains("超期"),
          "overdue book suppresses misleading wait forecast");
    run("UPDATE loans SET borrowed_at=NOW(),due_at=DATE_ADD(NOW(),INTERVAL 8 DAY) WHERE id=?",
        {currentLoan});
    check(run("UPDATE books SET price=25.00 WHERE id=?", {source}),
          "set reference procurement price");
    DemandParameters parameters;
    auto auditBefore = scalar("SELECT COUNT(*) FROM audit_log").toInt();
    auto report = DemandService(admin).analyze(parameters);
    check(report.success, "administrator can analyze full supply and demand");
    DemandRow sourceRow, idleRow;
    for (const auto &r : report.rows) {
        if (r.id == source)
            sourceRow = r;
        if (r.id == idleBook)
            idleRow = r;
    }
    check(sourceRow.circulating == 1 && sourceRow.borrowed == 1 && sourceRow.available == 0,
          "stock aggregates do not multiply across loans and reservations");
    check(sourceRow.queue == 2 && sourceRow.staleQueue == 1 && sourceRow.loans == 7 &&
              sourceRow.borrowers == 1,
          "queue and window demand metrics remain distinct");
    check(sourceRow.wanted >= 1 && sourceRow.priceCents == 2500,
          "high queue relative to stock creates priced procurement candidate");
    check(idleRow.idle && idleRow.wanted == 0, "idle collection flagged for redistribution review");
    check(report.costCents <= parameters.budgetCents,
          "database-generated procurement plan stays within budget");
    check(scalar("SELECT COUNT(*) FROM audit_log").toInt() == auditBefore,
          "supply analysis is read-only");
    check(report.snapshot.isValid() && first.snapshot.isValid(),
          "analysis and queue include database snapshot timestamps");
    check(DemandService(admin).authorizeExport().isEmpty() &&
              !DemandService(readers[1]).authorizeExport().isEmpty(),
          "export permission checked independently of cached report");
    check(run("UPDATE users SET status='disabled' WHERE id=1"),
          "temporarily disable isolated administrator");
    check(!DemandService(admin).authorizeExport().isEmpty(),
          "revoked administrator cannot export cached procurement report");
    run("UPDATE users SET status='active' WHERE id=1");
    check(!DemandService(readers[1]).analyze().success,
          "reader cannot access administrative procurement analysis");
    Session forged = readers[1];
    forged.role = "admin";
    check(!DemandService(forged).analyze().success, "forged administrator role rejected");
    forged = readers[1];
    forged.readerId = readers[2].readerId;
    check(!DemandService(forged).queue("DM-SOURCE").success, "forged reader identity rejected");
    Session guest;
    guest.role = "guest";
    check(!DemandService(guest).queue("DM-SOURCE").success, "guest denied private queue helper");
    check(!DemandService(readers[1]).queue("' OR 1=1 --").success,
          "catalog input remains parameterized");
    check(!DemandService(admin).queue(QString(31, 'x')).success, "catalog code length validated");
    check(run("UPDATE users SET status='disabled' WHERE id=?", {readers[1].userId}),
          "disable queue reader fixture");
    check(!DemandService(readers[1]).queue("DM-SOURCE").success,
          "disabled reader denied queue insight");
    run("UPDATE users SET status='active' WHERE id=?", {readers[1].userId});
    const auto sparse = book("DM-SPARSE", 1, "cpp", 1);
    auto sparseCopy =
        scalar("SELECT id FROM book_copies WHERE book_id=" + QString::number(sparse)).toLongLong();
    run("INSERT INTO loans(reader_id,copy_id,borrowed_at,due_at) VALUES(?,?,NOW(),DATE_ADD(NOW(),INTERVAL 7 DAY))",
        {readers[0].readerId, sparseCopy});
    run("INSERT INTO reservations(reader_id,book_id,reserved_at) VALUES(?,?,DATE_SUB(NOW(),INTERVAL 2 MINUTE)),(?,?,NOW())",
        {readers[1].readerId, sparse, readers[2].readerId, sparse});
    auto sparseResult = DemandService(readers[2]).queue("DM-SPARSE");
    check(sparseResult.success && sparseResult.samples == 0 && sparseResult.lowDays < 0 &&
              sparseResult.estimate.contains("样本不足"),
          "sparse turnover cannot support later queue forecast");
    check(DemandService(readers[1]).queue("DM-EMPTY").lowDays < 0,
          "no circulating copies means no wait estimate");
    check(run("UPDATE loans SET returned_at=NOW() WHERE id=?", {currentLoan}),
          "return copy for notified state");
    run("UPDATE reservations SET status='notified',pickup_deadline=DATE_ADD(NOW(),INTERVAL 2 DAY) WHERE reader_id=? AND book_id=?",
        {readers[1].readerId, source});
    auto notified = DemandService(readers[1]).queue("DM-SOURCE");
    check(notified.success && notified.state.contains("已轮到你") && notified.lowDays < 0,
          "notified reader sees pickup deadline instead of forecast");
    auto cancellation = CirculationService(readers[2]).cancel(second.reservationId);
    check(cancellation.success, "helper uses existing authorized cancellation service");
    check(DemandService(readers[2]).queue("DM-SOURCE").reservationId == 0,
          "cancelled reservation removed from own active state");
    check(DemandService(readers[1]).queue("DM-SOURCE").position == 1,
          "cancellation does not reorder existing queue head");
    const auto reserveBook = book("DM-RESERVE", 1, "cpp", 1);
    auto reserveCopy =
        scalar("SELECT id FROM book_copies WHERE book_id=" + QString::number(reserveBook))
            .toLongLong();
    run("INSERT INTO loans(reader_id,copy_id,borrowed_at,due_at) VALUES(?,?,NOW(),DATE_ADD(NOW(),INTERVAL 7 DAY))",
        {readers[0].readerId, reserveCopy});
    auto reserved = CirculationService(readers[4]).reserve("DM-RESERVE");
    check(reserved.success, "helper reservation path retains core eligibility checks");
    auto joined = DemandService(readers[4]).queue("DM-RESERVE");
    check(joined.reservationId == reserved.id && joined.position == 1,
          "new reservation immediately reflected in queue helper");
    check(CirculationService(readers[4]).cancel(reserved.id).success,
          "new helper reservation can be cancelled");
}
