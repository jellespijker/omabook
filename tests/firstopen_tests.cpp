// The first open of a library the change log has not taken in yet (its
// baseline, written as a snapshot since #54), and reconciling one a write
// bypassed (#104): what they write, and how long they take for a large
// library.

#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>
#include <ctime>
#include <functional>
#include <map>
#include <utility>

#include "changelog.h"
#include "compaction.h"
#include "library.h"
#include "samples.h"

namespace {

// Runs `fill` on a connection of its own to the database at `dbPath`, in one transaction.
void withDatabase(const QString &dbPath, const std::function<void(QSqlDatabase &)> &fill) {
    const QString connection = "raw-" + QUuid::createUuid().toString(QUuid::Id128);
    {
        QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", connection);
        database.setDatabaseName(dbPath);
        QVERIFY(database.open());
        QVERIFY(QSqlQuery(database).exec("PRAGMA foreign_keys = ON"));
        QVERIFY(database.transaction());
        fill(database);
        QVERIFY(database.commit());
        database.close();
    }
    QSqlDatabase::removeDatabase(connection);
}

void run(QSqlDatabase &database, const QString &sql) {
    QSqlQuery query(database);
    QVERIFY2(query.exec(sql), qPrintable(query.lastError().text() + "\n" + sql));
}

// Takes a library back to before the change log knew of it, as one from
// before the log is when it is first opened: no operations, nothing marked
// as logged, the tenants not placed. Its computer and its clock are fixed,
// the clock far ahead of any row and of today, so each tick of it is the
// next of the last and what is written is the same in every run.
void forgetTheLog(const QString &dbPath) {
    withDatabase(dbPath, [](QSqlDatabase &database) {
        for (const char *table :
             {"ops", "snapshot_ops", "snapshot_marks", "seen", "member_vectors", "log_ids", "log_dirty", "space_members", "spaces"})
            run(database, QString("DELETE FROM %1").arg(table));
        run(database, "UPDATE library_state SET value = -1 WHERE key LIKE 'logged_%' OR key = 'tenancy_one'");
        run(database, "INSERT OR REPLACE INTO library_state (key, value) VALUES ('hlc', 4102444800 * 65536), ('clock_offset', 0)");
        run(database, "INSERT OR REPLACE INTO global_ids (entity, local_id, global_id) "
                      "VALUES ('device', 0, 'the-computer-of-the-tests')");
    });
}

// What the log holds, every byte of it that is written, with the names its
// numbers stand for (log_ids), but without the signatures or whose they
// are: the person's key is made anew in each run.
QByteArray logOf(const Library &library) {
    QByteArray dump;
    // `asked` is what is run, where that is not what is written down.
    const auto add = [&](const QString &sql, const QString &asked = {}) {
        dump += sql.toUtf8() + '\n';
        for (QSqlQuery query = ChangeLog::query(library, asked.isEmpty() ? sql : asked); query.next();) {
            QStringList row;
            for (int column = 0; column < query.record().count(); ++column)
                row << query.value(column).toString();
            dump += row.join('\x1f').toUtf8() + '\n';
        }
    };
    add("SELECT id, CASE WHEN id IN (SELECT signer FROM ops) THEN 'the signer' ELSE name END FROM log_ids ORDER BY id");
    for (const char *table : {"snapshot_ops", "ops"})
        add(QString("SELECT space, device, seq, hlc, author, entity, id, field, value, signer IS NOT NULL FROM %1 "
                    "ORDER BY space, device, seq")
                .arg(table));
    add("SELECT space, device, seq FROM snapshot_marks ORDER BY space, device");
    add("SELECT space, device, seq, hlc FROM seen ORDER BY space, device");
    add("SELECT id, kind, name, owner, created FROM spaces ORDER BY id");
    add("SELECT space, person, role, added FROM space_members ORDER BY space, person");
    add("SELECT key, value FROM library_state WHERE key = 'hlc' OR key LIKE 'logged_%' ORDER BY key");
    // Without what a paper copy is called here (#393): the log's own names say it.
    add("SELECT entity, local_id, global_id FROM global_ids ORDER BY entity, local_id",
        "SELECT entity, local_id, global_id FROM global_ids WHERE entity <> 'copy' ORDER BY entity, local_id");
    return dump;
}

QString digest(const QByteArray &dump) { return QString::fromLatin1(QCryptographicHash::hash(dump, QCryptographicHash::Sha256).toHex()); }

// Writes that bypass the log (another program, an older Omabook): a book's
// details, a thing gone with its relations, a fact and a sighting changed,
// a bookmark gone, a book removed.
void bypass(const QString &dbPath) {
    withDatabase(dbPath, [](QSqlDatabase &database) {
        run(database, "UPDATE books SET title = title || ' (revised)', details_at = 1700000000 WHERE id = (SELECT MIN(id) FROM books)");
        run(database, "DELETE FROM graph_nodes WHERE id = (SELECT MAX(id) FROM graph_nodes)");
        run(database, "UPDATE graph_facts SET value = value || '!' WHERE id = (SELECT MIN(id) FROM graph_facts)");
        run(database, "UPDATE graph_seen SET section = section + 1 WHERE rowid = (SELECT MIN(rowid) FROM graph_seen)");
        run(database, "DELETE FROM annotations WHERE id = (SELECT MAX(id) FROM annotations)");
        run(database, "DELETE FROM books WHERE id = (SELECT MAX(id) FROM books)");
    });
}

// Rows written straight into a database, by statements prepared once.
class Rows {
public:
    explicit Rows(QSqlDatabase &database) : m_database(database) {}

    void add(const QString &sql, const QVariantList &values) {
        auto kept = m_prepared.find(sql);
        if (kept == m_prepared.end()) {
            QSqlQuery made(m_database);
            QVERIFY2(made.prepare(sql), qPrintable(made.lastError().text()));
            kept = m_prepared.emplace(sql, std::move(made)).first;
        }
        // An empty string, never NULL, for the columns that take none, as Library::exec binds one.
        for (int at = 0; at < values.size(); ++at)
            kept->second.bindValue(at, values.at(at).typeId() == QMetaType::QString && values.at(at).toString().isNull()
                                           ? QVariant(QString(""))
                                           : values.at(at));
        QVERIFY2(kept->second.exec(), qPrintable(kept->second.lastError().text()));
    }
    // A thing of the graph: its id.
    qint64 thing(const QString &kind, const QString &name, const QVariant &bookId) {
        ++m_things;
        add("INSERT INTO graph_nodes (id, scope, kind, name, summary, data, book_id, updated) VALUES (?, '', ?, ?, ?, '{}', ?, ?)",
            {m_things, kind, name, kind == "book" ? QString("") : "A " + kind + " of the library.", bookId, when + m_things});
        return m_things;
    }
    void relate(qint64 source, qint64 target, const QString &kind, qint64 bookId = 0, int section = 0) {
        add("INSERT OR IGNORE INTO graph_edges (source, target, kind, note, book_id, section, fraction) VALUES (?, ?, ?, '', ?, ?, 0.25)",
            {source, target, kind, bookId, section});
    }

    static constexpr qint64 when = 1700000000;

private:
    QSqlDatabase &m_database;
    std::map<QString, QSqlQuery> m_prepared;
    qint64 m_things = 0;
};

// What the books share: their authors, tags and series.
struct Shared {
    QList<qint64> authors, tags, series;
};

// A book with a file, its reading for some, and its thing related to what it shares.
void addBook(Rows &rows, const Shared &shared, int id) {
    const bool inSeries = id % 3 != 0;
    rows.add("INSERT INTO books (id, title, authors, series, series_index, publisher, language, isbn, published, description, tags, "
             "path, added, details_at, shelf, rating) VALUES (?, ?, ?, ?, ?, 'A Publisher', 'en', ?, '2001', ?, ?, ?, ?, ?, ?, ?)",
             {id, QString("Book %1").arg(id), QString("Author %1").arg(id % shared.authors.size()),
              inSeries ? QString("Series %1").arg(id % shared.series.size()) : QString(), inSeries ? id % 7 + 1 : 0,
              QString("97800000%1").arg(id, 5, 10, QChar('0')), QString("What book %1 is about, told at some length. ").arg(id).repeated(6),
              QString("Tag %1, Tag %2").arg(id % shared.tags.size()).arg((id * 7) % shared.tags.size()), QString("Book %1").arg(id),
              Rows::when + id, Rows::when + id, id % 5 == 0 ? "read" : "", id % 4});
    rows.add("INSERT INTO formats (book_id, format, file, size, hash) VALUES (?, 'epub', ?, ?, ?)",
             {id, QString("Book %1.epub").arg(id), 100000 + id,
              QCryptographicHash::hash(QByteArray::number(id), QCryptographicHash::Sha256).toHex()});
    if (id % 3 == 0)
        rows.add("INSERT INTO progress (book_id, section, fraction, percent, updated) VALUES (?, ?, 0.5, ?, ?)",
                 {id, id % 20, id % 100, Rows::when + id});
    const qint64 self = rows.thing("book", QString("Book %1").arg(id), id);
    rows.relate(self, shared.authors.at(id % shared.authors.size()), "written by");
    if (id % 2 == 0)
        rows.relate(self, shared.authors.at((id * 13) % shared.authors.size()), "written by");
    for (int tag = 0; tag < 6; ++tag)
        rows.relate(self, shared.tags.at((id * (tag + 1)) % shared.tags.size()), "tagged");
    if (inSeries)
        rows.relate(self, shared.series.at(id % shared.series.size()), "in series");
}

// A book's story graph: the characters and places met in it, what was
// learned of them, and how they relate.
void addStory(Rows &rows, qint64 bookId) {
    QList<qint64> cast;
    for (int at = 0; at < 56; ++at) {
        cast << rows.thing(at % 4 == 0 ? "place" : "character", QString("Someone %1 of book %2").arg(at).arg(bookId), bookId);
        if (at < 54)
            rows.add("INSERT OR IGNORE INTO graph_seen (node_id, book_id, section, fraction, anchor) VALUES (?, ?, ?, 0.5, 'where')",
                     {cast.last(), bookId, at % 30});
    }
    for (int at = 0; at < 98; ++at)
        rows.add("INSERT INTO graph_facts (node_id, kind, value, book_id, section, fraction, anchor) "
                 "VALUES (?, 'summary', ?, ?, ?, 0.5, 'a few words')",
                 {cast.at(at % cast.size()), QString("Learned %1 of them.").arg(at), bookId, at % 30});
    for (int at = 0; at < 160; ++at)
        rows.relate(cast.at(at % cast.size()), cast.at((at * 7 + 1) % cast.size()), at % 2 == 0 ? "knows" : "fights", bookId, at % 30);
}

// How a real library is made up (the analysis of 2026-11-20, of a library
// of 1,511 books), `scale` times over: per book a thing for it and its
// authors, tags and series, related to them; a story graph for 27 books in
// 1,511; collections, a few at the top with some inside them, and bookmarks.
void fillLikeARealLibrary(const QString &dbPath, int scale) {
    withDatabase(dbPath, [scale](QSqlDatabase &database) {
        Rows rows(database);
        const int books = 1511 * scale;
        Shared shared;
        for (int at = 0; at < 1450 * scale; ++at)
            shared.authors << rows.thing("author", QString("Author %1").arg(at), {});
        for (int at = 0; at < 30 * scale; ++at)
            shared.tags << rows.thing("tag", QString("Tag %1").arg(at), {});
        for (int at = 0; at < 1050 * scale; ++at)
            shared.series << rows.thing("series", QString("Series %1").arg(at), {});
        for (int id = 1; id <= books; ++id)
            addBook(rows, shared, id);
        for (int told = 0; told < 27 * scale; ++told)
            addStory(rows, 1 + (told * 53) % books);
        for (int id = 1; id <= 12; ++id) {
            rows.add("INSERT INTO collections (id, name, rule, updated, parent) VALUES (?, ?, '', ?, ?)",
                     {id, QString("Collection %1").arg(id), Rows::when, id > 6 ? id - 6 : 0});
            for (int at = id; at <= books; at += 9 + id)
                rows.add("INSERT OR IGNORE INTO collection_books (collection_id, book_id, included) VALUES (?, ?, 1)", {id, at});
        }
        for (int at = 0; at < 300 * scale; ++at)
            rows.add(
                "INSERT INTO annotations (book_id, kind, section, fraction, text, note, created) VALUES (?, 'highlight', ?, 0.5, ?, '', ?)",
                {1 + (at * 17) % books, at % 20, QString("Highlighted %1").arg(at), Rows::when + at});
    });
}

// How long `work` takes, in seconds.
double secondsOf(const std::function<void()> &work) {
    QElapsedTimer timer;
    timer.start();
    work();
    return static_cast<double>(timer.nsecsElapsed()) / 1e9;
}

// How long `work` takes on the clock and in this process's own processor time.
// The processor time doesn't grow when other programs share the machine, as on
// a build machine running several tickets' checks at once (#403); the clock
// still counts the waits on the disk that writing row by row would add (#104).
struct Took {
    double wall = 0;
    double processor = 0;
};
Took tookBy(const std::function<void()> &work) {
    const std::clock_t started = std::clock();
    const double wall = secondsOf(work);
    return {wall, static_cast<double>(std::clock() - started) / CLOCKS_PER_SEC};
}

// Whether a first open or a reconcile took long enough to be a regression:
// three seconds of processor time for each time the library analysed (the 30 s
// of #104 at ten times), or ten on the clock, which a busy machine stays under
// and the three minutes of #104 at ten times does not.
QString tooSlow(const char *what, const Took &took, int scale) {
    if (took.processor >= 3.0 * scale)
        return QString("%1 took %2 s of processor time").arg(what).arg(took.processor);
    if (took.wall >= 10.0 * scale)
        return QString("%1 took %2 s").arg(what).arg(took.wall);
    return {};
}

// The scale of the large library: 1 (as large as the library analysed),
// or what OMABOOK_FIRSTOPEN_SCALE says (10 for the measure of #104).
int largeScale() {
    bool given = false;
    const int scale = qEnvironmentVariableIntValue("OMABOOK_FIRSTOPEN_SCALE", &given);
    return given && scale > 0 ? scale : 1;
}

} // namespace

class FirstOpenTests : public QObject {
    Q_OBJECT

private slots:
    // What the first open of each sample writes into the log, and what
    // reconciling writes after a write bypassed it, byte for byte, as the
    // change log wrote it before it was written in batches (#104).
    // Since #394 that holds each paper copy too: the copy's own id, the book it
    // is of and when it was added, after everything else of the baseline, and
    // the books counted twice more. Taken out of what is written now, the rest
    // is byte for byte what it was (checked when the digests below were renewed).
    void whatTheFirstOpenAndReconcileWriteIsAsBefore_data() {
        QTest::addColumn<QString>("sample");
        QTest::addColumn<QString>("baseline");
        QTest::addColumn<QString>("reconciled");
        QTest::newRow("0.1.0") << "library-0.1.0.sql" << "67a465eaf0c6eb1b777e8cbe8a65aa5239c0a3f69eeea0340c811ae412a511a5"
                               << "5f2cce2c4f5dd366e4be0bd985d83ba5f6a82dab0a750f423ff083b5bdac5a20";
        QTest::newRow("0.1.2") << "library-0.1.2.sql" << "b177977f29123816b73153632114fe18d364c4bcecd8013d1f166c2506e175c4"
                               << "e2782f64f158dcc0ee707d10a1670f2faa4e207bd08966e08d89831ca1868962";
        QTest::newRow("0.1.3") << "library-0.1.3.sql" << "190b972422241b014c9917213a7eceb467463188f78aa2a819a216dea0b1ac80"
                               << "a790f16e03a9e808ce42bc2042ee65e8f60418d153ba248174d3ee15815e0279";
        QTest::newRow("0.1.4") << "library-0.1.4.sql" << "5f293b308888cfbcb197ec2be257ef1ae72fc92a0f6647ca6ae058c80ed3f071"
                               << "28465f937852d28c82814c443a9d355185a69576ae9cf6a4298e4b26e4e487fc";
        QTest::newRow("0.1.5") << "library-0.1.5.sql" << "5f293b308888cfbcb197ec2be257ef1ae72fc92a0f6647ca6ae058c80ed3f071"
                               << "28465f937852d28c82814c443a9d355185a69576ae9cf6a4298e4b26e4e487fc";
    }
    void whatTheFirstOpenAndReconcileWriteIsAsBefore() {
        QFETCH(QString, sample);
        QFETCH(QString, baseline);
        QFETCH(QString, reconciled);
        QTemporaryDir dir;
        const QString db = dir.filePath("omabook.db");
        int format = 0;
        Samples::loadSqlDump(QFINDTESTDATA("data/" + sample), db, format);
        {
            Library upgraded(dir.path());
            QVERIFY(upgraded.open());
        }
        forgetTheLog(db);
        QString first;
        {
            Library library(dir.path());
            QVERIFY(library.open());
            const QByteArray dump = logOf(library);
            QVERIFY(dump.count('\n') > 20);
            first = digest(dump);
        }
        bypass(db);
        Library library(dir.path());
        QVERIFY(library.open());
        // Both at once, so a difference in either shows what both are.
        QCOMPARE(first + " " + digest(logOf(library)), baseline + " " + reconciled);
    }

    // The first open of a large library, its baseline and its tenants, and
    // reconciling it after a write bypassed the log, each well within a
    // minute: about 3 minutes at ten times the library analysed, before
    // they were written in batches (#104).
    void aLargeLibraryOpensTheFirstTimeQuickly() {
        const int scale = largeScale();
        QTemporaryDir dir;
        const QString db = dir.filePath("omabook.db");
        {
            Library made(dir.path());
            QVERIFY(made.open());
        }
        const double filling = secondsOf([&] { fillLikeARealLibrary(db, scale); });
        forgetTheLog(db);
        qint64 operations = 0;
        const Took first = tookBy([&] {
            Library library(dir.path());
            QVERIFY(library.open());
            QSqlQuery count = ChangeLog::query(library, "SELECT COUNT(*) FROM snapshot_ops");
            operations = count.next() ? count.value(0).toLongLong() : 0;
        });
        bypass(db);
        qint64 reconciled = 0;
        const Took reconcile = tookBy([&] {
            Library library(dir.path());
            QVERIFY(library.open());
            QSqlQuery count = ChangeLog::query(library, "SELECT COUNT(*) FROM ops");
            reconciled = count.next() ? count.value(0).toLongLong() : 0;
        });
        const double again = secondsOf([&] {
            Library library(dir.path());
            QVERIFY(library.open());
        });
        Library library(dir.path());
        QVERIFY(library.open());
        const double compacting = secondsOf([&] { Compaction::compact(library); });
        qInfo().noquote() << QString("at %1x (%2 books, filled in %3 s): first open %4 writing %5 operations, reconcile %6 writing %9, "
                                     "open again %7 s, compaction %8 s")
                                 .arg(scale)
                                 .arg(1511 * scale)
                                 .arg(filling, 0, 'f', 1)
                                 .arg(QString("%1 s (%2 s of processor time)").arg(first.wall, 0, 'f', 2).arg(first.processor, 0, 'f', 2))
                                 .arg(operations)
                                 .arg(QString("%1 s (%2 s of processor time)").arg(reconcile.wall, 0, 'f', 2).arg(reconcile.processor, 0, 'f', 2))
                                 .arg(again, 0, 'f', 2)
                                 .arg(compacting, 0, 'f', 2)
                                 .arg(reconciled);
        QVERIFY(operations > 10000 * scale);
        QVERIFY(reconciled > 0);
        const QString firstOpen = tooSlow("the first open", first, scale);
        QVERIFY2(firstOpen.isEmpty(), qPrintable(firstOpen));
        const QString reconciling = tooSlow("reconciling", reconcile, scale);
        QVERIFY2(reconciling.isEmpty(), qPrintable(reconciling));
    }
};

QTEST_GUILESS_MAIN(FirstOpenTests)
#include "firstopen_tests.moc"
