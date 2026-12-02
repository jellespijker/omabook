// What each paper copy carries of its own, between one's own computers
// (#395): its ISBN, edition, year, publisher and note are fields of the copy
// in the personal space's change log, of each the latest said winning; and a
// copy's ISBN pairs no books across computers (ADR 0009). As an agent meets
// it: the tools of two computers, and `omabook sync` between them.

#include <QtTest>

#include "fixtures.h"
#include "mcpharness.h"

using McpHarness::Machine;
using McpHarness::Server;
using namespace Qt::StringLiterals;

namespace {

// Two computers of one person. The desk's ssh reaches the laptop: this
// build's omabook, in a home of its own.
struct TwoComputers {
    TwoComputers() { desk.program("ssh", "exec '" + Fixtures::standInSsh(laptop.dir.path(), OMABOOK_BINARY).toUtf8() + "' \"$@\"\n"); }
    // A sync from the desk; what it said when it went wrong.
    [[nodiscard]] QString sync() const {
        const Machine::Ran ran = desk.omabook({"sync", "laptop:" + laptop.library, "--library", desk.library});
        return ran.code == 0 ? QString() : ran.output + ran.errors;
    }
    Machine desk, laptop;
};

// A book with no file and no copy, by its title.
[[nodiscard]] qint64 wished(Server &server, const QString &title, const QString &isbn = {}) {
    QJsonObject book{{"title", title}, {"authors", QJsonArray{"Ann Writer"}}, {"paper", false}};
    if (!isbn.isEmpty())
        book.insert("isbn", isbn);
    return server.data("book_add_entry", book).value("id").toInteger();
}

// What sets a book's copies apart, as the tool lists them: of each its name
// and its details in a line, in the order the copies were added.
[[nodiscard]] QStringList copiesOf(Server &server, qint64 book) {
    QStringList lines;
    for (const QJsonValue &listed : server.data("copies_list", {{"book", book}}).value("copies").toArray()) {
        const QJsonObject copy = listed.toObject();
        lines << u"%1: isbn %2, edition %3, year %4, publisher %5, note %6"_s.arg(
            copy.value("name").toString(), copy.value("isbn").toString(), copy.value("edition").toString(),
            QString::number(copy.value("year").toInt()), copy.value("publisher").toString(), copy.value("note").toString());
    }
    return lines;
}

// The number of a book's first copy.
[[nodiscard]] qint64 firstCopy(Server &server, qint64 book) {
    return server.data("copies_list", {{"book", book}}).value("copies").toArray().first().toObject().value("id").toInteger();
}

// The titles of the books a library has, in order.
[[nodiscard]] QStringList titles(Server &server) {
    QStringList found;
    for (const QJsonValue &book : server.data("books_search").value("books").toArray())
        found << book.toObject().value("title").toString();
    found.sort();
    return found;
}

const QString isbn = "9780306406157";
const QString otherIsbn = "9781861972712";

} // namespace

class CopyDetailSyncTests : public QObject {
    Q_OBJECT

private slots:
    // What is said of a copy on one computer is said of it on the other, a
    // change made there comes back, what was taken away is gone on both, and
    // of one thing said on both the later word is kept.
    void whatSetsACopyApartTravelsAndTheLaterWordWins() {
        const TwoComputers two;
        qint64 mine = 0, theirs = 0;
        {
            Server here(two.desk), there(two.laptop);
            mine = wished(here, "On Two Shelves");
            theirs = wished(there, "On Two Shelves");
            QVERIFY(mine > 0 && theirs > 0);
            here.data("copy_add",
                      {{"book", mine}, {"isbn", isbn}, {"edition", "6th"}, {"year", 1974}, {"publisher", "Harper"}, {"note", "signed"}});
            here.data("copy_add", {{"book", mine}});
            QVERIFY2(here.noise().isEmpty() && there.noise().isEmpty(), qPrintable((here.noise() + there.noise()).join('\n')));
        }
        QCOMPARE(two.sync(), QString());
        const QStringList asAdded{"6th: isbn 9780306406157, edition 6th, year 1974, publisher Harper, note signed",
                                  "Copy 2: isbn , edition , year 0, publisher , note "};
        {
            Server there(two.laptop);
            QCOMPARE(copiesOf(there, theirs), asAdded);
            // Changed there: an edition in place of the other, the note and the year taken away, the second copy given a note.
            const QJsonArray copies = there.data("copies_list", {{"book", theirs}}).value("copies").toArray();
            there.data("copy_set",
                       {{"copy", copies.first().toObject().value("id").toInteger()}, {"edition", "8th"}, {"note", ""}, {"year", 0}});
            there.data("copy_set", {{"copy", copies.last().toObject().value("id").toInteger()}, {"note", "grandfather's"}});
            QVERIFY2(there.noise().isEmpty(), qPrintable(there.noise().join('\n')));
        }
        const QStringList asChanged{"8th: isbn 9780306406157, edition 8th, year 0, publisher Harper, note ",
                                    "grandfather's: isbn , edition , year 0, publisher , note grandfather's"};
        // Now, and after a sync that has nothing new to bring.
        for (int sync = 0; sync < 2; ++sync) {
            QCOMPARE(two.sync(), QString());
            Server here(two.desk), there(two.laptop);
            QCOMPARE(copiesOf(here, mine), asChanged);
            QCOMPARE(copiesOf(there, theirs), asChanged);
        }
        // Said on both between two syncs: the later word is the one both keep.
        {
            Server here(two.desk), there(two.laptop);
            here.data("copy_set", {{"copy", firstCopy(here, mine)}, {"note", "said first, at the desk"}, {"publisher", "Gollancz"}});
            QTest::qWait(1100);
            there.data("copy_set", {{"copy", firstCopy(there, theirs)}, {"note", "said later, on the laptop"}});
        }
        const QString later = "8th: isbn 9780306406157, edition 8th, year 0, publisher Gollancz, note said later, on the laptop";
        for (int sync = 0; sync < 2; ++sync) {
            QCOMPARE(two.sync(), QString());
            Server here(two.desk), there(two.laptop);
            QCOMPARE(copiesOf(here, mine).first(), later);
            QCOMPARE(copiesOf(there, theirs).first(), later);
        }
    }

    // A copy's ISBN pairs no books across computers (ADR 0009): two books
    // without a file that each computer knows by another title stay two
    // books, though each has a copy with the same ISBN. Beside them, two
    // such books that have the same ISBN themselves are found to be one.
    void aCopysIsbnPairsNoBooksAcrossComputers() {
        const TwoComputers two;
        {
            Server here(two.desk), there(two.laptop);
            const qint64 mine = wished(here, "The Lady of Crows");
            const qint64 theirs = wished(there, "The Lady of Crows: A Novel");
            QVERIFY(here.data("copy_add", {{"book", mine}, {"isbn", isbn}}).value("id").toInteger() > 0);
            QVERIFY(there.data("copy_add", {{"book", theirs}, {"isbn", isbn}}).value("id").toInteger() > 0);
            // The same of two books whose own ISBN it is.
            QVERIFY(wished(here, "Dark Water", otherIsbn) > 0);
            QVERIFY(wished(there, "Dark Water: A Novel", otherIsbn) > 0);
            QVERIFY2(here.noise().isEmpty() && there.noise().isEmpty(), qPrintable((here.noise() + there.noise()).join('\n')));
        }
        for (int sync = 0; sync < 2; ++sync) {
            QCOMPARE(two.sync(), QString());
            Server here(two.desk), there(two.laptop);
            // One Dark Water on each, and both Ladies on both.
            for (Server *server : {&here, &there}) {
                QCOMPARE(titles(*server).filter("Dark Water").size(), 1);
                QCOMPARE(titles(*server).filter("Lady"), (QStringList{"The Lady of Crows", "The Lady of Crows: A Novel"}));
            }
            // Each Lady has its one copy, with its ISBN, on both.
            for (Server *server : {&here, &there})
                for (const QJsonValue &book : server->data("books_search", {{"query", "Lady"}}).value("books").toArray())
                    QCOMPARE(copiesOf(*server, book.toObject().value("id").toInteger()),
                             QStringList{"Copy 1: isbn 9780306406157, edition , year 0, publisher , note "});
        }
    }
};

QTEST_GUILESS_MAIN(CopyDetailSyncTests)
#include "copydetailsync_tests.moc"
