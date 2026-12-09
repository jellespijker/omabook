// A scan into a spot, and the same spot scanned again (#399). As an agent
// meets it: photos the test draws are given to the tools of the real binary,
// each said to show a spot, with a catalog of the test's own in place of the
// real ones, and the tools are then asked which copies there are and where
// they stand. The rules themselves are asked case by case in
// scandecision_tests.cpp.

#include <QImage>
#include <QtTest>

#include "catalogstandin.h"
#include "ean13.h"
#include "mcpharness.h"
#include "scanpictures.h"

using CatalogStandIn::catalog;
using CatalogStandIn::noRealCatalogs;
using McpHarness::Machine;
using McpHarness::Server;
using namespace Qt::StringLiterals;

namespace {

// Two books a catalog knows by their ISBN.
const QString dispossessed = "9780306406157";
const QString lathe = "9781416556961";
const QByteArray dispossessedAnswer =
    R"({"candidates": [{"title": "The Dispossessed", "authors": ["Ursula K. Le Guin"], "isbn": "9780306406157", "publisher": "Harper", "published": "1974"}]})";
const QByteArray latheAnswer =
    R"({"candidates": [{"title": "The Lathe of Heaven", "authors": ["Ursula K. Le Guin"], "isbn": "9781416556961"}]})";

const QString shelf = u"Study › Shelf 1"_s;

// A machine with a catalog that knows both books, two spots (Study › Shelf 1
// and Hall), and photos of the shelf: the whole of it, with the Dispossessed
// and the Lathe of Heaven twice; the left of it, the Dispossessed alone; and
// a back cover of the Lathe of Heaven on its own.
struct Study {
    Machine machine;
    QString whole = machine.dir.filePath("whole.png");
    QString left = machine.dir.filePath("left.png");
    QString latheAlone = machine.dir.filePath("lathe.png");
    bool set = false;
    QString why; // what of setting it up failed

    Study() {
        noRealCatalogs(machine);
        if (!catalog(machine, "shelf", {{dispossessed, dispossessedAnswer}, {lathe, latheAnswer}})) {
            why = "the catalog";
            return;
        }
        if (!ScanPictures::photo(
                 {1600, 1200},
                 {{Ean13::picture(dispossessed), {100, 100}}, {Ean13::picture(lathe), {700, 100}}, {Ean13::picture(lathe), {100, 600}}})
                 .save(whole)
            || !ScanPictures::photo({1000, 800}, {{Ean13::picture(dispossessed), {100, 100}}}).save(left)
            || !ScanPictures::photo({1000, 800}, {{Ean13::picture(lathe), {100, 100}}}).save(latheAlone)) {
            why = "the photos";
            return;
        }
        if (machine.omabook({"list", "--library", machine.library, "--create"}).code != 0) {
            why = "the library";
            return;
        }
        for (const QString &spot : {u"Study > Shelf 1"_s, u"Hall"_s}) {
            const Machine::Ran added = machine.omabook({"spots", "add", spot, "--library", machine.library});
            if (added.code != 0) {
                why = added.output + added.errors;
                return;
            }
        }
        set = true;
    }
};

// A scan's findings as a tool answered them, in their order: what became of each, and of which ISBN.
[[nodiscard]] QStringList statesOf(const QJsonObject &scan) {
    QStringList states;
    for (const QJsonValue &finding : scan.value("findings").toArray())
        states << finding.toObject().value("state").toString() + ' ' + finding.toObject().value("read").toObject().value("isbn").toString();
    return states;
}

// The paper copies of the book a finding is of, as copies_list lists them.
[[nodiscard]] QJsonArray copiesOf(Server &server, qint64 book) {
    return server.data("copies_list", {{"book", book}}).value("copies").toArray();
}

// Where each of a book's copies stands, by its path, in the order they were added.
[[nodiscard]] QStringList standing(Server &server, qint64 book) {
    QStringList where;
    for (const QJsonValue &copy : copiesOf(server, book))
        where << copy.toObject().value("spot_path").toString();
    return where;
}

// A book on paper the library has already, with its one copy standing in `spot` (none: empty).
[[nodiscard]] qint64 onPaper(Server &server, const QString &title, const QString &spot) {
    const qint64 book = server.data("book_add_entry", {{"title", title}, {"authors", QJsonArray{"Ursula K. Le Guin"}}, {"paper", true}})
                            .value("id")
                            .toInteger();
    const qint64 copy = copiesOf(server, book).first().toObject().value("id").toInteger();
    if (!spot.isEmpty())
        server.data("copy_set", {{"copy", copy}, {"spot", spot}});
    return book;
}

} // namespace

class ScanSpotTests : public QObject {
    Q_OBJECT

private slots:
    // The copies a scan into a spot adds stand there, also the second of a
    // book seen twice; the same photo scanned again adds nothing, and says
    // each copy was there already.
    void aSpotScannedAgainGainsNoSecondCopy() {
        const Study study;
        QVERIFY2(study.set, qPrintable(study.why));
        Server server(study.machine);
        const QJsonObject first = server.data("scan_start", {{"photos", QJsonArray{study.whole}}, {"spot", "Shelf 1"}});
        QVERIFY2(first.value("id").toInteger() > 0, qPrintable(server.noise().join('\n')));
        QCOMPARE(first.value("photos").toArray().first().toObject().value("spot_path").toString(), shelf);
        QCOMPARE(statesOf(first), (QStringList{"added " + dispossessed, "added " + lathe, "added " + lathe}));
        const QJsonArray findings = first.value("findings").toArray();
        const qint64 told = findings.at(0).toObject().value("book").toInteger();
        const qint64 heaven = findings.at(1).toObject().value("book").toInteger();
        QCOMPARE(findings.at(2).toObject().value("book").toInteger(), heaven);
        QCOMPARE(standing(server, told), QStringList{shelf});
        QCOMPARE(standing(server, heaven), (QStringList{shelf, shelf}));
        QCOMPARE(first.value("not_seen").toArray(), QJsonArray{});

        const QJsonObject again = server.data("scan_start", {{"photos", QJsonArray{study.whole}}, {"spot", shelf}});
        QCOMPARE(statesOf(again), (QStringList{"seen " + dispossessed, "seen " + lathe, "seen " + lathe}));
        // Each finding is one of the copies there, each once.
        const QJsonArray seen = again.value("findings").toArray();
        QCOMPARE(seen.at(0).toObject().value("copy"), findings.at(0).toObject().value("copy"));
        QCOMPARE(seen.at(1).toObject().value("copy"), findings.at(1).toObject().value("copy"));
        QCOMPARE(seen.at(2).toObject().value("copy"), findings.at(2).toObject().value("copy"));
        QCOMPARE(again.value("open").toBool(), false);
        QCOMPARE(again.value("books").toArray(), QJsonArray{});
        QCOMPARE(copiesOf(server, told).size(), 1);
        QCOMPARE(copiesOf(server, heaven).size(), 2);
        QCOMPARE(server.data("books_search").value("total").toInt(), 2);
        // A copy the catalog gave details of keeps them, and gains nothing twice.
        QCOMPARE(copiesOf(server, told).first().toObject().value("publisher").toString(), "Harper");
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));

        // As the command says it to a person.
        const Machine::Ran shown =
            study.machine.omabook({"scan", "show", again.value("id").toVariant().toString(), "--library", study.machine.library});
        QVERIFY2(shown.output.contains("0 added, 0 waiting, 0 dismissed, 3 there already"), qPrintable(shown.output));
        QVERIFY2(shown.output.contains(u"seen\t%1\tpaper copy"_s.arg(dispossessed)), qPrintable(shown.output));
    }

    // Two photos of the shelf that overlap: the book in both is one copy, and
    // the finding of the second photo is the same as that of the first.
    void overlappingPhotosOfASpotGiveEachBookOnce() {
        const Study study;
        QVERIFY2(study.set, qPrintable(study.why));
        Server server(study.machine);
        const QJsonObject scan = server.data("scan_start", {{"photos", QJsonArray{study.whole, study.left}}, {"spot", shelf}});
        QCOMPARE(statesOf(scan), (QStringList{"added " + dispossessed, "added " + lathe, "added " + lathe, "same " + dispossessed}));
        const QJsonArray findings = scan.value("findings").toArray();
        QCOMPARE(findings.at(3).toObject().value("same"), findings.at(0).toObject().value("id"));
        QCOMPARE(copiesOf(server, findings.at(0).toObject().value("book").toInteger()).size(), 1);
        QCOMPARE(scan.value("open").toBool(), false);
        // The scan as it is kept is the one answered, but for what it did not see, which was said once.
        QJsonObject answered = scan;
        answered.remove("not_seen");
        QCOMPARE(server.data("scan_show", {{"scan", scan.value("id")}}), answered);
        // Photos of another spot, and of none, are not taken to overlap it: there the book asks whether its copy
        // moved, and in the photo of no spot it is another copy, as on a table.
        const QJsonObject two =
            server.data("scan_start", {{"photos", QJsonArray{study.left, study.left}}, {"spots", QJsonArray{"Hall", ""}}});
        QCOMPARE(statesOf(two), (QStringList{"waiting " + dispossessed, "added " + dispossessed}));
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // A book whose only copy stands elsewhere waits as moved, or a second
    // copy, and either answer can be given; a copy there that was not seen
    // is listed, and left where it stands.
    void aCopyElsewhereIsAskedOf() {
        const Study study;
        QVERIFY2(study.set, qPrintable(study.why));
        Server server(study.machine);
        const qint64 told = onPaper(server, "The Dispossessed", "Hall");
        const qint64 heaven = onPaper(server, "The Lathe of Heaven", "Hall");
        const qint64 other = onPaper(server, "The Word for World Is Forest", shelf);

        const QJsonObject scan = server.data("scan_start", {{"photos", QJsonArray{study.left, study.latheAlone}}, {"spot", shelf}});
        QCOMPARE(statesOf(scan), (QStringList{"waiting " + dispossessed, "waiting " + lathe}));
        const QJsonArray findings = scan.value("findings").toArray();
        for (const QJsonValue &finding : findings) {
            QCOMPARE(finding.toObject().value("why").toString(), "moved");
            QCOMPARE(finding.toObject().value("spot_path").toString(), "Hall");
        }
        QCOMPARE(findings.at(0).toObject().value("book").toInteger(), told);
        QCOMPARE(findings.at(1).toObject().value("book").toInteger(), heaven);
        const QJsonArray unseen = scan.value("not_seen").toArray();
        QCOMPARE(unseen.size(), 1);
        QCOMPARE(unseen.first().toObject().value("book").toInteger(), other);
        QCOMPARE(unseen.first().toObject().value("title").toString(), "The Word for World Is Forest");
        QCOMPARE(standing(server, other), QStringList{shelf});
        QCOMPARE(standing(server, told), QStringList{"Hall"});

        // Said to a person, with what to answer.
        const QString number = findings.at(0).toObject().value("id").toVariant().toString();
        const Machine::Ran listed =
            study.machine.omabook({"scan", "findings", scan.value("id").toVariant().toString(), "--library", study.machine.library});
        QVERIFY2(listed.output.contains(u"moved, or a second copy? Paper copy"_s)
                     && listed.output.contains(u"stands in Hall: omabook scan moved %1, or omabook scan second %1"_s.arg(number)),
                 qPrintable(listed.output));

        // The Dispossessed is a second copy; the Lathe of Heaven's copy moved, and gains the ISBN read.
        const QJsonObject second =
            server.data("scan_finding_answer", {{"findings", QJsonArray{findings.at(0).toObject().value("id")}}, {"answer", "second"}});
        QCOMPARE(second.value("findings").toArray().first().toObject().value("state").toString(), "added");
        QCOMPARE(standing(server, told), (QStringList{"Hall", shelf}));
        QCOMPARE(copiesOf(server, told).at(1).toObject().value("isbn").toString(), dispossessed);
        const QJsonObject moved =
            server.data("scan_finding_answer", {{"findings", QJsonArray{findings.at(1).toObject().value("id")}}, {"answer", "moved"}});
        QCOMPARE(moved.value("findings").toArray().first().toObject().value("state").toString(), "seen");
        QCOMPARE(standing(server, heaven), QStringList{shelf});
        QCOMPARE(copiesOf(server, heaven).first().toObject().value("isbn").toString(), lathe);
        QCOMPARE(server.data("scan_show", {{"scan", scan.value("id")}}).value("open").toBool(), false);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));

        // What does not wait as moved is not answered so.
        const QString refused =
            server.failure("scan_finding_answer", {{"findings", QJsonArray{findings.at(1).toObject().value("id")}}, {"answer", "second"}});
        QVERIFY2(refused.contains("does not wait for that answer"), qPrintable(refused));
        // The scan the not-seen copy was not in left it where it stood.
        QCOMPARE(standing(server, other), QStringList{shelf});
    }

    // A barcode of a book with a copy there that has no ISBN completes that
    // copy; one with a copy that stood in no spot puts it there.
    void aBarcodeCompletesTheCopyThere() {
        const Study study;
        QVERIFY2(study.set, qPrintable(study.why));
        Server server(study.machine);
        const qint64 told = onPaper(server, "The Dispossessed", shelf);
        const qint64 heaven = onPaper(server, "The Lathe of Heaven", {});
        const QJsonObject scan = server.data("scan_start", {{"photos", QJsonArray{study.left, study.latheAlone}}, {"spot", shelf}});
        QCOMPARE(statesOf(scan), (QStringList{"seen " + dispossessed, "seen " + lathe}));
        const QJsonArray copies = copiesOf(server, told);
        QCOMPARE(copies.size(), 1);
        QCOMPARE(copies.first().toObject().value("isbn").toString(), dispossessed);
        QCOMPARE(copies.first().toObject().value("year").toInt(), 1974);
        QCOMPARE(scan.value("findings").toArray().first().toObject().value("copy"), copies.first().toObject().value("id"));
        QCOMPARE(standing(server, heaven), QStringList{shelf});
        QCOMPARE(copiesOf(server, heaven).first().toObject().value("isbn").toString(), lathe);
        QCOMPARE(server.data("books_search").value("total").toInt(), 2);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    void aSpotThatIsNoneIsRefusedAndNothingIsScanned() {
        const Study study;
        QVERIFY2(study.set, qPrintable(study.why));
        Server server(study.machine);
        const QString none = server.failure("scan_start", {{"photos", QJsonArray{study.left}}, {"spot", "Attic"}});
        QVERIFY2(none.contains("There is no spot “Attic”"), qPrintable(none));
        const QString count = server.failure("scan_start", {{"photos", QJsonArray{study.left}}, {"spots", QJsonArray{shelf, "Hall"}}});
        QVERIFY2(count.contains("one for each of them (1)"), qPrintable(count));
        QCOMPARE(server.data("scans_list").value("scans").toArray(), QJsonArray{});
        QCOMPARE(server.data("books_search").value("total").toInt(), 0);
    }
};

QTEST_GUILESS_MAIN(ScanSpotTests)
#include "scanspot_tests.moc"
