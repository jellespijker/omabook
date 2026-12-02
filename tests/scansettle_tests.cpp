// A scan's findings settled (#398): listed by what became of them, corrected
// by typing an ISBN or a title, dismissed, and the scan closed, on the day it
// was made or another. As an agent meets it: a photo the test draws is
// scanned by the real binary, with a catalog of the test's own in place of
// the real ones, and the tools are then asked to settle what waits and what
// the library and the scan say afterwards. And, with catalogs the test
// scripts in this process, what a catalog that could not answer leaves behind.

#include <QImage>
#include <QtTest>

#include "catalogstandin.h"
#include "ean13.h"
#include "library.h"
#include "mcpharness.h"
#include "scanpictures.h"
#include "scanpipeline.h"
#include "scansettling.h"

using CatalogStandIn::askedOf;
using CatalogStandIn::catalog;
using CatalogStandIn::noRealCatalogs;
using McpHarness::Machine;
using McpHarness::Server;
using namespace Qt::StringLiterals;

namespace {

// A book the catalog knows by its ISBN, and three no catalog knows by theirs (the third sorts before the second).
const QString lathe = "9781416556961";
const QString first = "9791090636071";
const QString second = "9780141439518";
const QString third = "9780140449136";
const QByteArray latheAnswer =
    R"({"candidates": [{"title": "The Lathe of Heaven", "authors": ["Ursula K. Le Guin"], "isbn": "9781416556961"}]})";
// Two more the catalog knows by their ISBN, neither on the table: 0-306-40615-2 is the first as ten digits.
const QString dispossessed = "9780306406157";
const QString forest = "9780261103573";
const QByteArray dispossessedAnswer = R"({"candidates": [{"title": "The Dispossessed", "authors": ["Ursula K. Le Guin"],
    "isbn": "9780306406157", "description": "Two worlds, one physicist."}]})";
const QByteArray forestAnswer = R"({"candidates": [{"title": "The Word for World Is Forest", "authors": ["Ursula K. Le Guin"],
    "isbn": "9780261103573", "description": "A forest, and those who would fell it."}]})";

// A machine with a catalog that knows one book, and a photo of four back
// covers: the scan of it adds that book and leaves the three others waiting.
struct Table {
    Machine machine;
    QString photo = machine.dir.filePath("table.png");
    bool set = false;

    Table() {
        noRealCatalogs(machine);
        set = catalog(machine, "shelf", {{lathe, latheAnswer}, {dispossessed, dispossessedAnswer}, {forest, forestAnswer}})
              && ScanPictures::photo({1600, 1200}, {{Ean13::picture(lathe), {100, 100}},
                                                    {Ean13::picture(first), {700, 100}},
                                                    {Ean13::picture(second), {100, 500}},
                                                    {Ean13::picture(third), {700, 500}}})
                     .save(photo);
    }
};

// The ISBNs read of a scan's findings in that state (every state when none is named), sorted.
[[nodiscard]] QStringList isbnsOf(Server &server, qint64 scan, const QString &state = {}) {
    QJsonObject asked{{"scan", scan}};
    if (!state.isEmpty())
        asked.insert("state", state);
    QStringList isbns;
    for (const QJsonValue &finding : server.data("scan_findings", asked).value("findings").toArray()) {
        if (!state.isEmpty() && finding.toObject().value("state").toString() != state)
            return {u"a finding that is "_s + finding.toObject().value("state").toString()};
        isbns << finding.toObject().value("read").toObject().value("isbn").toString();
    }
    isbns.sort();
    return isbns;
}

// The number of the scan's finding that read this ISBN.
[[nodiscard]] qint64 findingOf(const QJsonObject &scan, const QString &isbn) {
    for (const QJsonValue &finding : scan.value("findings").toArray())
        if (finding.toObject().value("read").toObject().value("isbn").toString() == isbn)
            return finding.toObject().value("id").toInteger();
    return 0;
}

// The numbers of a book's paper copies, as the tool lists them.
[[nodiscard]] QList<qint64> copiesOf(Server &server, qint64 book) {
    QList<qint64> numbers;
    for (const QJsonValue &copy : server.data("copies_list", {{"book", book}}).value("copies").toArray())
        numbers << copy.toObject().value("id").toInteger();
    return numbers;
}

// A book the library has before anything is scanned: The Dispossessed, known of and not yet on paper.
[[nodiscard]] qint64 theDispossessed(Server &server) {
    return server
        .data("book_add_entry",
              {{"title", "The Dispossessed"}, {"authors", QJsonArray{"Ursula K. Le Guin"}}, {"description", "Mine."}, {"paper", false}})
        .value("id")
        .toInteger();
}

} // namespace

class ScanSettleTests : public QObject {
    Q_OBJECT

private slots:
    void findingsAreListedByWhatBecameOfThemAndAWaitingOneIsDismissed() {
        const Table table;
        QVERIFY(table.set);
        Server server(table.machine);
        const QJsonObject scan = server.data("scan_start", {{"photos", QJsonArray{table.photo}}});
        const qint64 id = scan.value("id").toInteger();
        QVERIFY2(id > 0, qPrintable(server.noise().join('\n')));

        // A finding is added or waiting to begin with.
        QStringList every{lathe, first, second, third};
        every.sort();
        QCOMPARE(isbnsOf(server, id), every);
        QCOMPARE(isbnsOf(server, id, "added"), QStringList{lathe});
        QCOMPARE(isbnsOf(server, id, "waiting"), (QStringList{third, second, first}));
        QCOMPARE(isbnsOf(server, id, "dismissed"), QStringList{});
        QCOMPARE(server.data("scan_findings", {{"scan", id}}).value("open").toBool(), true);

        // One that waits is dismissed: it is nothing to add, and says so from then on.
        const QJsonObject dismissed = server.data("scan_finding_dismiss", {{"findings", QJsonArray{findingOf(scan, first)}}});
        QCOMPARE(dismissed.value("findings").toArray().size(), 1);
        const QJsonObject gone = dismissed.value("findings").toArray().first().toObject();
        QCOMPARE(gone.value("id").toInteger(), findingOf(scan, first));
        QCOMPARE(gone.value("state").toString(), "dismissed");
        QVERIFY(!gone.contains("why") && !gone.contains("copy"));
        QCOMPARE(isbnsOf(server, id, "dismissed"), QStringList{first});
        QCOMPARE(isbnsOf(server, id, "waiting"), (QStringList{third, second}));
        // The scan is open for as long as one waits.
        QCOMPARE(server.data("scan_show", {{"scan", id}}).value("open").toBool(), true);
        QCOMPARE(server.data("scan_finding_dismiss", {{"findings", QJsonArray{findingOf(scan, second), findingOf(scan, third)}}})
                     .value("findings")
                     .toArray()
                     .size(),
                 2);
        QCOMPARE(server.data("scan_show", {{"scan", id}}).value("open").toBool(), false);
        const QJsonObject listed = server.data("scans_list").value("scans").toArray().first().toObject();
        QCOMPARE(listed.value("open").toBool(), false);
        QCOMPARE(listed.value("waiting").toInt(), 0);
        QCOMPARE(listed.value("dismissed").toInt(), 3);
        // Dismissing made and removed nothing.
        QCOMPARE(server.data("books_search").value("total").toInt(), 1);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));

        // Only what waits can be dismissed: not what was added, not what was dismissed, not what is no finding.
        const QString added = server.failure("scan_finding_dismiss", {{"findings", QJsonArray{findingOf(scan, lathe)}}});
        QVERIFY2(added.contains(u"Finding %1 does not wait"_s.arg(findingOf(scan, lathe))), qPrintable(added));
        const QString again = server.failure("scan_finding_dismiss", {{"findings", QJsonArray{findingOf(scan, first)}}});
        QVERIFY2(again.contains(u"Finding %1 does not wait"_s.arg(findingOf(scan, first))), qPrintable(again));
        const QString none = server.failure("scan_finding_dismiss", {{"findings", QJsonArray{999}}});
        QVERIFY2(none.contains("There is no finding 999 in the library."), qPrintable(none));
        QVERIFY2(server.failure("scan_findings", {{"scan", 7}}).contains("There is no scan 7"), qPrintable(server.noise().join('\n')));
        QCOMPARE(isbnsOf(server, id, "added"), QStringList{lathe});
    }

    void aFindingCorrectedWithAnIsbnIsLookedUpAndBecomesAPaperCopy() {
        const Table table;
        QVERIFY(table.set);
        Server server(table.machine);
        const qint64 mine = theDispossessed(server);
        QVERIFY2(mine > 0, qPrintable(server.noise().join('\n')));
        const QJsonObject scan = server.data("scan_start", {{"photos", QJsonArray{table.photo}}});
        const qint64 id = scan.value("id").toInteger();
        QCOMPARE(isbnsOf(server, id, "waiting"), (QStringList{third, second, first}));

        // The ISBN typed is of a book the library has: that book gains a copy, and none of its details change.
        const QJsonObject copied = server.data("scan_finding_correct", {{"finding", findingOf(scan, first)}, {"isbn", "0-306-40615-2"}});
        QJsonObject finding = copied.value("finding").toObject();
        QCOMPARE(finding.value("id").toInteger(), findingOf(scan, first));
        QCOMPARE(finding.value("state").toString(), "added");
        QCOMPARE(finding.value("book").toInteger(), mine);
        QCOMPARE(finding.value("title").toString(), "The Dispossessed");
        QCOMPARE(copied.value("new_book").toBool(true), false);
        QCOMPARE(copiesOf(server, mine), QList<qint64>{finding.value("copy").toInteger()});
        QCOMPARE(server.data("book_get", {{"id", mine}}).value("description").toString(), "Mine.");
        // What the scan read there stays what it read.
        QCOMPARE(finding.value("read").toObject().value("isbn").toString(), first);

        // One the library has not becomes a new book with one copy, as a book added by its bare ISBN.
        const QJsonObject made = server.data("scan_finding_correct", {{"finding", findingOf(scan, second)}, {"isbn", forest}});
        finding = made.value("finding").toObject();
        QCOMPARE(finding.value("state").toString(), "added");
        QCOMPARE(finding.value("title").toString(), "The Word for World Is Forest");
        QCOMPARE(made.value("new_book").toBool(), true);
        const qint64 added = finding.value("book").toInteger();
        QVERIFY(added > 0 && added != mine);
        QCOMPARE(copiesOf(server, added), QList<qint64>{finding.value("copy").toInteger()});
        const QJsonObject details = server.data("book_get", {{"id", added}});
        QCOMPARE(details.value("held").toString(), "paper");
        QCOMPARE(details.value("description").toString(), "A forest, and those who would fell it.");
        QCOMPARE(details.value("isbn").toString(), QString());
        QCOMPARE(server.data("books_search").value("total").toInt(), 3);
        QCOMPARE(isbnsOf(server, id, "waiting"), QStringList{third});
        QCOMPARE(isbnsOf(server, id, "added"), (QStringList{second, lathe, first}));

        // An ISBN no catalog knows adds nothing: the finding waits on, and says why.
        const QJsonObject unsure = server.data("scan_finding_correct", {{"finding", findingOf(scan, third)}, {"isbn", second}});
        finding = unsure.value("finding").toObject();
        QCOMPARE(finding.value("state").toString(), "waiting");
        QCOMPARE(finding.value("why").toString(), "unknown");
        QVERIFY(!finding.contains("copy") && !unsure.contains("new_book"));
        QCOMPARE(server.data("books_search").value("total").toInt(), 3);
        QCOMPARE(server.data("scan_show", {{"scan", id}}).value("open").toBool(), true);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));

        // What is no ISBN is refused, and so is a finding that does not wait, or is none; nothing changes.
        const QString misprint = server.failure("scan_finding_correct", {{"finding", findingOf(scan, third)}, {"isbn", "9780306406158"}});
        QVERIFY2(misprint.contains("is not an ISBN"), qPrintable(misprint));
        const QString nothing = server.failure("scan_finding_correct", {{"finding", findingOf(scan, third)}});
        QVERIFY2(nothing.contains("Say what the finding is"), qPrintable(nothing));
        const QString settled = server.failure("scan_finding_correct", {{"finding", findingOf(scan, first)}, {"isbn", forest}});
        QVERIFY2(settled.contains(u"Finding %1 does not wait"_s.arg(findingOf(scan, first))), qPrintable(settled));
        const QString none = server.failure("scan_finding_correct", {{"finding", 999}, {"isbn", forest}});
        QVERIFY2(none.contains("There is no finding 999"), qPrintable(none));
        QCOMPARE(isbnsOf(server, id, "waiting"), QStringList{third});
        QCOMPARE(copiesOf(server, added).size(), 1);
    }

    void aFindingCorrectedWithATitleIsTheLibrarysBookOrWhatTheCatalogsAreSureOf() {
        const Table table;
        QVERIFY(table.set);
        // A catalog that knows one book called Planet of Exile, and two called Solaris.
        const QByteArray exile = R"({"candidates": [{"title": "Planet of Exile", "authors": ["Ursula K. Le Guin"],
            "description": "Winter is coming to Werel."}]})";
        const QByteArray solaris = R"({"candidates": [{"title": "Solaris", "authors": ["Someone Else"]},
            {"title": "Solaris", "authors": ["Stanislaw Lem"], "description": "An ocean that thinks."}]})";
        QVERIFY(catalog(table.machine, "titles", {{{}, exile, "Planet of Exile"}, {{}, solaris, "Solaris"}}));
        Server server(table.machine);
        const qint64 mine = theDispossessed(server);
        const QJsonObject scan = server.data("scan_start", {{"photos", QJsonArray{table.photo}}});
        const qint64 id = scan.value("id").toInteger();
        QVERIFY2(id > 0 && mine > 0, qPrintable(server.noise().join('\n')));
        const qsizetype askedBefore = askedOf(table.machine, "titles").size();

        // The library is searched first: its own book of that title gains the copy, and no catalog is asked.
        QJsonObject answer = server.data("scan_finding_correct", {{"finding", findingOf(scan, first)}, {"title", "the dispossessed"}});
        QJsonObject finding = answer.value("finding").toObject();
        QCOMPARE(finding.value("state").toString(), "added");
        QCOMPARE(finding.value("book").toInteger(), mine);
        QCOMPARE(answer.value("new_book").toBool(true), false);
        QCOMPARE(copiesOf(server, mine), QList<qint64>{finding.value("copy").toInteger()});
        QCOMPARE(server.data("book_get", {{"id", mine}}).value("description").toString(), "Mine.");
        QCOMPARE(askedOf(table.machine, "titles").size(), askedBefore);

        // A title the library has not, which the catalogs know as one book, becomes that book with one copy.
        answer = server.data("scan_finding_correct", {{"finding", findingOf(scan, second)}, {"title", "Planet of Exile"}});
        finding = answer.value("finding").toObject();
        QCOMPARE(finding.value("state").toString(), "added");
        QCOMPARE(answer.value("new_book").toBool(), true);
        const qint64 planet = finding.value("book").toInteger();
        QCOMPARE(copiesOf(server, planet), QList<qint64>{finding.value("copy").toInteger()});
        QJsonObject details = server.data("book_get", {{"id", planet}});
        QCOMPARE(details.value("title").toString(), "Planet of Exile");
        QCOMPARE(details.value("authors").toArray(), QJsonArray{"Ursula K. Le Guin"});
        QCOMPARE(details.value("description").toString(), "Winter is coming to Werel.");
        QCOMPARE(details.value("held").toString(), "paper");

        // A title no catalog knows, and one they know several books by, add nothing: the finding waits on, and says why.
        answer = server.data("scan_finding_correct", {{"finding", findingOf(scan, third)}, {"title", "Nobody Wrote This"}});
        QCOMPARE(answer.value("finding").toObject().value("state").toString(), "waiting");
        QCOMPARE(answer.value("finding").toObject().value("why").toString(), "unknown");
        answer = server.data("scan_finding_correct", {{"finding", findingOf(scan, third)}, {"title", "Solaris"}});
        QCOMPARE(answer.value("finding").toObject().value("state").toString(), "waiting");
        QCOMPARE(answer.value("finding").toObject().value("why").toString(), "several");
        QCOMPARE(isbnsOf(server, id, "waiting"), QStringList{third});
        QCOMPARE(server.data("books_search").value("total").toInt(), 3);
        const Machine::Ran said =
            table.machine.omabook({"scan", "findings", QString::number(id), "--state", "waiting", "--library", table.machine.library});
        QVERIFY2(said.output.contains(u"waiting\t%1\tthe catalogs know several books by that title"_s.arg(third)), qPrintable(said.output));
        // With its author it is one of them.
        answer = server.data("scan_finding_correct",
                             {{"finding", findingOf(scan, third)}, {"title", "Solaris"}, {"authors", QJsonArray{"Stanislaw Lem"}}});
        finding = answer.value("finding").toObject();
        QCOMPARE(finding.value("state").toString(), "added");
        details = server.data("book_get", {{"id", finding.value("book").toInteger()}});
        QCOMPARE(details.value("authors").toArray(), QJsonArray{"Stanislaw Lem"});
        QCOMPARE(details.value("description").toString(), "An ocean that thinks.");
        // Nothing waits any more, so the scan is no longer open.
        QCOMPARE(server.data("scan_show", {{"scan", id}}).value("open").toBool(), false);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    void aFindingAddedAsTypedIsABookExactlyAsGivenWithNoCatalogAsked() {
        const Table table;
        QVERIFY(table.set);
        // A catalog that would answer to the title with other words.
        const QByteArray other =
            R"({"candidates": [{"title": "Notes From the Allotment", "authors": ["A. Catalog"], "description": "Not this."}]})";
        QVERIFY(catalog(table.machine, "titles", {{{}, other, "Notes from the allotment"}}));
        Server server(table.machine);
        const qint64 mine = theDispossessed(server);
        const QJsonObject scan = server.data("scan_start", {{"photos", QJsonArray{table.photo}}});
        const qint64 id = scan.value("id").toInteger();
        QVERIFY2(id > 0 && mine > 0, qPrintable(server.noise().join('\n')));
        const qsizetype askedBefore = askedOf(table.machine, "titles").size();

        // A book no catalog would know: it is taken as typed.
        QJsonObject answer = server.data("scan_finding_correct", {{"finding", findingOf(scan, first)},
                                                                  {"title", "Notes from the allotment"},
                                                                  {"authors", QJsonArray{"Opa Jan"}},
                                                                  {"as_typed", true}});
        QJsonObject finding = answer.value("finding").toObject();
        QCOMPARE(finding.value("state").toString(), "added");
        QCOMPARE(answer.value("new_book").toBool(), true);
        const qint64 notes = finding.value("book").toInteger();
        QCOMPARE(copiesOf(server, notes), QList<qint64>{finding.value("copy").toInteger()});
        const QJsonObject details = server.data("book_get", {{"id", notes}});
        QCOMPARE(details.value("title").toString(), "Notes from the allotment");
        QCOMPARE(details.value("authors").toArray(), QJsonArray{"Opa Jan"});
        QCOMPARE(details.value("description").toString(), QString());
        QCOMPARE(details.value("held").toString(), "paper");

        // The library is still searched first: its own book gains the copy, and is not made twice.
        answer = server.data("scan_finding_correct", {{"finding", findingOf(scan, second)},
                                                      {"title", "The Dispossessed"},
                                                      {"authors", QJsonArray{"Le Guin, Ursula K."}},
                                                      {"as_typed", true}});
        finding = answer.value("finding").toObject();
        QCOMPARE(finding.value("state").toString(), "added");
        QCOMPARE(finding.value("book").toInteger(), mine);
        QCOMPARE(answer.value("new_book").toBool(true), false);
        QCOMPARE(server.data("books_search").value("total").toInt(), 3);
        // Nobody was asked.
        QCOMPARE(askedOf(table.machine, "titles").size(), askedBefore);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));

        // A book needs a title, and as typed goes with a title only.
        const QString untitled =
            server.failure("scan_finding_correct", {{"finding", findingOf(scan, third)}, {"title", "  "}, {"as_typed", true}});
        QVERIFY2(untitled.contains("A book needs a title."), qPrintable(untitled));
        const QString mixed =
            server.failure("scan_finding_correct", {{"finding", findingOf(scan, third)}, {"isbn", forest}, {"as_typed", true}});
        QVERIFY2(mixed.contains("go with a title"), qPrintable(mixed));
        QCOMPARE(isbnsOf(server, id, "waiting"), QStringList{third});
    }

    void closingAScanDismissesWhatWaitsAndItIsKeptWithTheBooksThatCameFromIt() {
        const Machine machine;
        noRealCatalogs(machine);
        QVERIFY(catalog(machine, "shelf", {{lathe, latheAnswer}}));
        // Two of one book on the table, and two things no catalog knows.
        const QString photo = machine.dir.filePath("table.png");
        QVERIFY(ScanPictures::photo({1600, 1200}, {{Ean13::picture(lathe), {100, 100}},
                                                   {Ean13::picture(first), {700, 100}},
                                                   {Ean13::picture(lathe), {100, 500}},
                                                   {Ean13::picture(second), {700, 500}}})
                    .save(photo));
        Server server(machine);
        const QJsonObject scan = server.data("scan_start", {{"photos", QJsonArray{photo}}});
        const qint64 id = scan.value("id").toInteger();
        QVERIFY2(id > 0, qPrintable(server.noise().join('\n')));
        QCOMPARE(scan.value("open").toBool(), true);
        // The scan says which books came from it, each with the copies it made of it.
        QList<qint64> copies;
        qint64 book = 0;
        for (const QJsonValue &finding : scan.value("findings").toArray())
            if (finding.toObject().value("state").toString() == "added"_L1) {
                copies << finding.toObject().value("copy").toInteger();
                book = finding.toObject().value("book").toInteger();
            }
        QCOMPARE(copies.size(), 2);
        std::ranges::sort(copies);
        const QJsonArray books{
            QJsonObject{{"book", book}, {"title", "The Lathe of Heaven"}, {"copies", QJsonArray{copies.at(0), copies.at(1)}}}};
        QCOMPARE(scan.value("books").toArray(), books);

        // Closing it dismisses the two that wait, and adds and removes nothing.
        const QJsonObject closed = server.data("scan_close", {{"scan", id}});
        QCOMPARE(closed.value("id").toInteger(), id);
        QCOMPARE(closed.value("open").toBool(), false);
        QCOMPARE(isbnsOf(server, id, "waiting"), QStringList{});
        QCOMPARE(isbnsOf(server, id, "dismissed"), (QStringList{second, first}));
        QCOMPARE(isbnsOf(server, id, "added"), (QStringList{lathe, lathe}));
        QCOMPARE(server.data("books_search").value("total").toInt(), 1);
        // A closed scan is kept: listed, shown as it was closed, with its photo and the books that came from it.
        const QJsonObject listed = server.data("scans_list").value("scans").toArray().first().toObject();
        QCOMPARE(listed.value("id").toInteger(), id);
        QCOMPARE(listed.value("open").toBool(), false);
        QCOMPARE(listed.value("added").toInt(), 2);
        QCOMPARE(listed.value("dismissed").toInt(), 2);
        const QJsonObject shown = server.data("scan_show", {{"scan", id}});
        QCOMPARE(shown, closed);
        QCOMPARE(shown.value("books").toArray(), books);
        QCOMPARE(shown.value("photos").toArray().size(), 1);
        QVERIFY(QFile::exists(shown.value("photos").toArray().first().toObject().value("file").toString()));
        // Closing it again changes nothing.
        QCOMPARE(server.data("scan_close", {{"scan", id}}), closed);

        // A copy removed since is no longer one that came from it.
        QVERIFY(!server.data("copy_remove", {{"copy", copies.at(0)}}).isEmpty());
        const QJsonArray left{QJsonObject{{"book", book}, {"title", "The Lathe of Heaven"}, {"copies", QJsonArray{copies.at(1)}}}};
        QCOMPARE(server.data("scan_show", {{"scan", id}}).value("books").toArray(), left);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
        QVERIFY2(server.failure("scan_close", {{"scan", 9}}).contains("There is no scan 9 in the library."),
                 qPrintable(server.noise().join('\n')));

        // And as the command says it to a person.
        const Machine::Ran said = machine.omabook({"scan", "show", QString::number(id), "--library", machine.library});
        QCOMPARE(said.code, 0);
        QVERIFY2(said.output.contains("1 photo, 2 added, 0 waiting, 2 dismissed"), qPrintable(said.output));
        QVERIFY2(said.output.contains(u"dismissed\t%1"_s.arg(first)), qPrintable(said.output));
    }

    void anOpenScanIsStillThereAnotherDayAndIsSettledFromTheCommandLine() {
        const Table table;
        QVERIFY(table.set);
        qint64 id = 0;
        QJsonObject scan;
        {
            Server today(table.machine);
            scan = today.data("scan_start", {{"photos", QJsonArray{table.photo}}});
            id = scan.value("id").toInteger();
            QCOMPARE(
                today.data("scan_finding_dismiss", {{"findings", QJsonArray{findingOf(scan, first)}}}).value("findings").toArray().size(),
                1);
            QVERIFY2(today.noise().isEmpty(), qPrintable(today.noise().join('\n')));
        }
        // Omabook is started again: the scan is as it was left, open, with what was settled and what waits.
        Server tomorrow(table.machine);
        const QJsonObject listed = tomorrow.data("scans_list").value("scans").toArray().first().toObject();
        QCOMPARE(listed.value("id").toInteger(), id);
        QCOMPARE(listed.value("open").toBool(), true);
        QCOMPARE(listed.value("waiting").toInt(), 2);
        QCOMPARE(listed.value("dismissed").toInt(), 1);
        QCOMPARE(isbnsOf(tomorrow, id, "waiting"), (QStringList{third, second}));

        // A person goes on with it at a terminal.
        const QStringList library{"--library", table.machine.library};
        const QString scanNumber = QString::number(id);
        Machine::Ran ran = table.machine.omabook(QStringList{"scan", "findings", scanNumber, "--state", "waiting"} + library);
        QCOMPARE(ran.code, 0);
        QCOMPARE(ran.output.trimmed().split('\n').size(), 2);
        QVERIFY2(ran.output.contains(u"%1\twaiting\t%2\tno catalog that is on knows it"_s.arg(findingOf(scan, second)).arg(second)),
                 qPrintable(ran.output));
        ran = table.machine.omabook(QStringList{"scan", "correct", QString::number(findingOf(scan, second)), "--isbn", forest} + library);
        QCOMPARE(ran.code, 0);
        QVERIFY2(ran.output.contains(u"%1\tadded\t%2\tpaper copy"_s.arg(findingOf(scan, second)).arg(second))
                     && ran.output.contains("The Word for World Is Forest"),
                 qPrintable(ran.output));
        ran = table.machine.omabook(QStringList{"scan", "correct", QString::number(findingOf(scan, third)), "--title", "Nobody Wrote This"}
                                    + library);
        QCOMPARE(ran.code, 0);
        QVERIFY2(ran.output.contains(u"%1\twaiting\t%2\tno catalog that is on knows it"_s.arg(findingOf(scan, third)).arg(third)),
                 qPrintable(ran.output));
        // What can't be done says why, and does nothing.
        ran = table.machine.omabook(QStringList{"scan", "dismiss", QString::number(findingOf(scan, third)), "999"} + library);
        QCOMPARE(ran.code, 1);
        QVERIFY2(ran.errors.contains("There is no finding 999 in the library."), qPrintable(ran.errors));
        ran = table.machine.omabook(QStringList{"scan", "findings", scanNumber, "--state", "lost"} + library);
        QCOMPARE(ran.code, 1);
        QVERIFY2(ran.errors.contains("added, waiting or dismissed"), qPrintable(ran.errors));
        QCOMPARE(isbnsOf(tomorrow, id, "waiting"), QStringList{third});
        ran = table.machine.omabook(QStringList{"scan", "close", scanNumber} + library);
        QCOMPARE(ran.code, 0);
        QVERIFY2(ran.output.contains("1 photo, 2 added, 0 waiting, 2 dismissed"), qPrintable(ran.output));

        // And the tools say what the commands did.
        const QJsonObject shown = tomorrow.data("scan_show", {{"scan", id}});
        QCOMPARE(shown.value("open").toBool(), false);
        QCOMPARE(shown.value("books").toArray().size(), 2);
        QCOMPARE(isbnsOf(tomorrow, id, "dismissed"), (QStringList{third, first}));
        QVERIFY2(tomorrow.noise().isEmpty(), qPrintable(tomorrow.noise().join('\n')));
    }

    void aCorrectionTheCatalogsCouldNotBeAskedAboutWaitsAndSaysSo() {
        const QTemporaryDir dir;
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        // A scan that read one barcode, which no catalog knew.
        const QString file = dir.filePath("plain.png");
        QVERIFY(Fixtures::write(file, Fixtures::picture(400, 300, Qt::darkCyan)));
        const std::vector<ScanPhoto> photos{*ScanPhoto::admit(file)};
        const Scans::Reader reader = [](const ScanPhoto &) -> std::expected<QList<Scans::Reading>, Failure> {
            return QList<Scans::Reading>{{.area = QRectF(0.25, 0.25, 0.25, 0.125), .read = Scans::BarcodeRead{.isbn = first}}};
        };
        const auto nobody = [](const BookMeta &) { return BookOps::LookUp{}; };
        const auto ran = ScanPipeline::run(library, photos, reader, nobody);
        QVERIFY2(ran, qPrintable(Fixtures::whyNot(ran)));
        const qint64 finding = ran->scan.findings.first().id;
        QCOMPARE(ran->scan.findings.first().why, Scans::Finding::Why::Unknown);

        // The catalog is closed: by an ISBN and by a title alike, the finding waits on, and says that nobody could be asked.
        const auto closed = [](const BookMeta &) {
            BookOps::LookUp answer;
            answer.problems << "The catalog is closed today.";
            return answer;
        };
        auto settled = ScanSettling::correct(library, finding, ScanSettling::Isbn{.isbn = forest}, closed);
        QVERIFY2(settled, qPrintable(Fixtures::whyNot(settled)));
        QCOMPARE(settled->finding.state, Scans::Finding::State::Waiting);
        QCOMPARE(settled->finding.why, Scans::Finding::Why::NotLookedUp);
        QCOMPARE(settled->problems, QStringList{"The catalog is closed today."});
        QCOMPARE(Scans::finding(library, finding)->why, Scans::Finding::Why::NotLookedUp);
        // Asked again of catalogs that answer and know nothing, it is unknown once more.
        settled = ScanSettling::correct(library, finding, ScanSettling::Title{.title = "Planet of Exile", .authors = {}}, nobody);
        QVERIFY2(settled, qPrintable(Fixtures::whyNot(settled)));
        QCOMPARE(settled->finding.why, Scans::Finding::Why::Unknown);
        settled = ScanSettling::correct(library, finding, ScanSettling::Title{.title = "Planet of Exile", .authors = {}}, closed);
        QVERIFY2(settled, qPrintable(Fixtures::whyNot(settled)));
        QCOMPARE(settled->finding.why, Scans::Finding::Why::NotLookedUp);
        QCOMPARE(settled->problems, QStringList{"The catalog is closed today."});
        // Nothing was added, and the scan is still open.
        QVERIFY(library.books().isEmpty());
        QVERIFY(Scans::scan(library, ran->scan.id)->open());
    }
};

QTEST_GUILESS_MAIN(ScanSettleTests)
#include "scansettle_tests.moc"
