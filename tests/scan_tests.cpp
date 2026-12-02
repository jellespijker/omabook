// A scan of photos of barcodes (#382). The whole path, as an agent meets it:
// a photo the test draws is given to the tools of the real binary, which
// reads its barcodes, with a catalog of the test's own in place of the real
// ones, and the tools are then asked what the library and the scan say. And
// the scan itself, handed a reader the test scripts in place of the barcode
// reader: it reads with whatever it is handed.

#include <QImage>
#include <QtTest>

#include "catalogstandin.h"
#include "ean13.h"
#include "library.h"
#include "mcpharness.h"
#include "papercopies.h"
#include "scanpictures.h"
#include "scanpipeline.h"
#include "scans.h"

using CatalogStandIn::askedOf;
using CatalogStandIn::catalog;
using CatalogStandIn::noRealCatalogs;
using McpHarness::Machine;
using McpHarness::Server;
using Scans::Finding;
using namespace Qt::StringLiterals;

namespace {

// Two books a catalog knows, one it does not, the first with its check digit wrong, and a pen.
const QString dispossessed = "9780306406157";
const QString lathe = "9781416556961";
const QString unknown = "9791090636071";
const QString misprinted = "9780306406158";
const QString pen = "4006381333931";
const QByteArray dispossessedAnswer = R"({"candidates": [{"title": "The Dispossessed", "authors": ["Ursula K. Le Guin"],
    "isbn": "9780306406157", "description": "Two worlds, one physicist."}]})";
const QByteArray latheAnswer =
    R"({"candidates": [{"title": "The Lathe of Heaven", "authors": ["Ursula K. Le Guin"], "isbn": "9781416556961"}]})";

// The numbers of a book's paper copies, as the tool lists them.
[[nodiscard]] QList<qint64> copiesOf(Server &server, qint64 book) {
    QList<qint64> numbers;
    for (const QJsonValue &copy : server.data("copies_list", {{"book", book}}).value("copies").toArray())
        numbers << copy.toObject().value("id").toInteger();
    return numbers;
}

// A scan's findings as a tool answered them, each by the ISBN that was read.
[[nodiscard]] QHash<QString, QJsonObject> byIsbn(const QJsonObject &scan) {
    QHash<QString, QJsonObject> findings;
    for (const QJsonValue &finding : scan.value("findings").toArray())
        findings.insert(finding.toObject().value("read").toObject().value("isbn").toString(), finding.toObject());
    return findings;
}

// The catalogs as a scan in this process is handed them: the two books, by their ISBN; a third the
// catalogs could not be asked about; nothing for any other.
[[nodiscard]] BookOps::LookUp scripted(const BookMeta &details) {
    BookOps::LookUp answer;
    if (details.isbn == dispossessed)
        answer.candidates << MetaCandidate::fromJson(
            QJsonDocument::fromJson(dispossessedAnswer).object().value("candidates").toArray().first().toObject(), "script");
    if (details.isbn == lathe)
        answer.candidates << MetaCandidate::fromJson(
            QJsonDocument::fromJson(latheAnswer).object().value("candidates").toArray().first().toObject(), "script");
    if (details.isbn == "9781861972712")
        answer.problems << "The script is closed today.";
    return answer;
}

// A machine with a catalog that knows the two books, and a photo of five
// things on a table, taken with the phone on its side: the photo says so, and
// where it was taken. Upright it is 1200 wide and 1600 tall.
struct Table {
    static constexpr QPoint latheAt{700, 100};
    Machine machine;
    QString photo = machine.dir.filePath("table.jpg");
    bool set = false;

    Table() {
        noRealCatalogs(machine);
        const QImage table = ScanPictures::photo({1600, 1200}, {{Ean13::picture(dispossessed), {100, 100}},
                                                                {Ean13::picture(lathe), latheAt},
                                                                {Ean13::picture(pen), {1200, 150}},
                                                                {Ean13::picture(unknown), {100, 500}},
                                                                {Ean13::picture(misprinted), {700, 500}}});
        set = catalog(machine, "shelf", {{dispossessed, dispossessedAnswer}, {lathe, latheAnswer}})
              && Fixtures::write(photo, ScanPictures::withCameraDetails(table));
    }
};

// A photo of nothing much, let in, `width` pixels wide.
[[nodiscard]] ScanPhoto plainPhoto(const QTemporaryDir &dir, int width) {
    const QString file = dir.filePath(u"plain-%1.png"_s.arg(width));
    Fixtures::write(file, Fixtures::picture(width, 300, Qt::darkCyan));
    return *ScanPhoto::admit(file);
}

} // namespace

class ScanTests : public QObject {
    Q_OBJECT

private slots:
    void aPhotoOfBarcodesBecomesPaperCopies() {
        const Table table;
        QVERIFY(table.set);
        Server server(table.machine);
        // One of the books is in the library already, on paper.
        const qint64 mine = server
                                .data("book_add_entry", {{"title", "The Dispossessed"},
                                                         {"authors", QJsonArray{"Ursula K. Le Guin"}},
                                                         {"description", "Mine."},
                                                         {"paper", true}})
                                .value("id")
                                .toInteger();
        QVERIFY2(mine > 0, qPrintable(server.noise().join('\n')));
        const QList<qint64> before = copiesOf(server, mine);
        QCOMPARE(before.size(), 1);

        const QJsonObject scan = server.data("scan_start", {{"photos", QJsonArray{table.photo}}});
        QVERIFY2(scan.value("id").toInteger() > 0, qPrintable(server.noise().join('\n')));
        // The three ISBNs are findings; the pen and the misprint are nothing.
        const QHash<QString, QJsonObject> findings = byIsbn(scan);
        QCOMPARE(scan.value("findings").toArray().size(), 3);
        QCOMPARE(QSet<QString>(findings.keyBegin(), findings.keyEnd()), (QSet<QString>{dispossessed, lathe, unknown}));
        for (const QJsonObject &finding : findings)
            QCOMPARE(finding.value("kind").toString(), "barcode");

        // The library's own book gained a copy, and none of its details changed.
        const QJsonObject again = findings.value(dispossessed);
        QCOMPARE(again.value("state").toString(), "added");
        QCOMPARE(again.value("book").toInteger(), mine);
        const qint64 second = again.value("copy").toInteger();
        QCOMPARE(copiesOf(server, mine), before + QList<qint64>{second});
        QCOMPARE(server.data("book_get", {{"id", mine}}).value("description").toString(), "Mine.");

        // The other became a new book with one copy; the ISBN read is the finding's, not the book's own.
        const QJsonObject added = findings.value(lathe);
        QCOMPARE(added.value("state").toString(), "added");
        QCOMPARE(added.value("title").toString(), "The Lathe of Heaven");
        const qint64 made = added.value("book").toInteger();
        QVERIFY(made > 0 && made != mine);
        QCOMPARE(copiesOf(server, made), QList<qint64>{added.value("copy").toInteger()});
        const QJsonObject details = server.data("book_get", {{"id", made}});
        QCOMPARE(details.value("title").toString(), "The Lathe of Heaven");
        QCOMPARE(details.value("held").toString(), "paper");
        QCOMPARE(details.value("isbn").toString(), QString());
        QCOMPARE(server.data("books_search").value("total").toInt(), 2);

        // What no catalog knows waits, and made nothing.
        const QJsonObject waits = findings.value(unknown);
        QCOMPARE(waits.value("state").toString(), "waiting");
        QCOMPARE(waits.value("why").toString(), "unknown");
        QVERIFY(!waits.contains("copy") && !waits.contains("book"));
        QCOMPARE(scan.value("open").toBool(), true);
        // The catalog was asked for the three, once each, and for neither of the others.
        QStringList asked = askedOf(table.machine, "shelf");
        asked.sort();
        QCOMPARE(asked, (QStringList{dispossessed, lathe, unknown}));
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    void aScanKeepsItsPhotoAndSaysWhereEachFindingWasSeen() {
        const Table table;
        QVERIFY(table.set);
        Server server(table.machine);
        const QJsonObject scan = server.data("scan_start", {{"photos", QJsonArray{table.photo}}});
        // The photo is kept as it was let in: upright, and saying nothing of the camera or the place.
        QCOMPARE(scan.value("photos").toArray().size(), 1);
        const QJsonObject kept = scan.value("photos").toArray().first().toObject();
        QFile file(kept.value("file").toString());
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.fileName()));
        const QByteArray bytes = file.readAll();
        QVERIFY(!ScanPictures::saysOfCamera(bytes));
        QCOMPARE(QImage::fromData(bytes).size(), QSize(1200, 1600));
        QCOMPARE(QSize(kept.value("width").toInt(), kept.value("height").toInt()), QSize(1200, 1600));
        QVERIFY(kept.value("file").toString().startsWith(table.machine.library + '/'));
        // A finding says where in its photo it was seen, in the photo's width: the lathe's barcode, a
        // quarter turn clockwise from where it was drawn.
        const QJsonObject added = byIsbn(scan).value(lathe);
        QCOMPARE(added.value("photo").toInteger(), kept.value("id").toInteger());
        const QJsonObject region = added.value("region").toObject();
        const QRectF seen(region.value("x").toDouble() * 1200, region.value("y").toDouble() * 1200, region.value("width").toDouble() * 1200,
                          region.value("height").toDouble() * 1200);
        const QSize barcode = Ean13::picture(lathe).size();
        const QRectF drawn(1200 - Table::latheAt.y() - barcode.height(), Table::latheAt.x(), barcode.height(), barcode.width());
        QVERIFY2(!seen.isEmpty() && drawn.adjusted(-2, -2, 2, 2).contains(seen),
                 qPrintable(u"%1,%2 %3x%4"_s.arg(seen.x()).arg(seen.y()).arg(seen.width()).arg(seen.height())));
        QVERIFY(seen.height() > barcode.width() * 3 / 4);

        // The scan is kept: listed, and shown as it was answered.
        const QJsonArray scans = server.data("scans_list").value("scans").toArray();
        QCOMPARE(scans.size(), 1);
        const QJsonObject listed = scans.first().toObject();
        QCOMPARE(listed.value("id").toInteger(), scan.value("id").toInteger());
        QCOMPARE(listed.value("open").toBool(), true);
        QCOMPARE(listed.value("photos").toInt(), 1);
        QCOMPARE(listed.value("findings").toInt(), 3);
        QCOMPARE(listed.value("added").toInt(), 2);
        QCOMPARE(listed.value("waiting").toInt(), 1);
        QCOMPARE(server.data("scan_show", {{"scan", scan.value("id")}}), scan);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));

        // And as the command says it to a person.
        const Machine::Ran shown =
            table.machine.omabook({"scan", "show", scan.value("id").toVariant().toString(), "--library", table.machine.library});
        QCOMPARE(shown.code, 0);
        QVERIFY2(shown.output.contains("1 photo, 2 added, 1 waiting"), qPrintable(shown.output));
        const QString line = u"added\t%1\tpaper copy %2 of book %3\tThe Lathe of Heaven"_s;
        QVERIFY2(shown.output.contains(line.arg(lathe).arg(added.value("copy").toInteger()).arg(added.value("book").toInteger())),
                 qPrintable(shown.output));
        QVERIFY2(shown.output.contains(u"waiting\t%1\tno catalog that is on knows it"_s.arg(unknown)), qPrintable(shown.output));
    }

    void whatIsNoPhotoIsRefusedAndNothingIsScanned() {
        const Machine machine;
        noRealCatalogs(machine);
        QVERIFY(catalog(machine, "shelf", {{dispossessed, dispossessedAnswer}}));
        const QString photo = machine.dir.filePath("cover.png");
        QVERIFY(ScanPictures::photo({800, 400}, {{Ean13::picture(dispossessed), {100, 100}}}).save(photo));
        const QString words = machine.dir.filePath("list.jpg");
        QVERIFY(Fixtures::write(words, "milk, eggs, a book"));
        Server server(machine);

        // One of the files given is no picture: none of them is scanned.
        const QString unreadable = server.failure("scan_start", {{"photos", QJsonArray{photo, words}}});
        QVERIFY2(unreadable.contains("The file can't be read: list.jpg"), qPrintable(unreadable));
        const QString missing = server.failure("scan_start", {{"photos", QJsonArray{machine.dir.filePath("nowhere.jpg")}}});
        QVERIFY2(missing.contains("There is no such file"), qPrintable(missing));
        QVERIFY(!server.failure("scan_start", {{"photos", QJsonArray{}}}).isEmpty());
        QCOMPARE(server.data("scans_list").value("scans").toArray(), QJsonArray{});
        QCOMPARE(server.data("books_search").value("total").toInt(), 0);
        QVERIFY(askedOf(machine, "shelf").isEmpty());
        QVERIFY2(server.failure("scan_show", {{"scan", 4}}).contains("There is no scan 4"), qPrintable(server.noise().join('\n')));
    }

    void aPhotoWithNoBarcodeIsAScanWithNoFindings() {
        const Machine machine;
        noRealCatalogs(machine);
        const QString photo = machine.dir.filePath("wall.png");
        QVERIFY(ScanPictures::photo({800, 400}, {}).save(photo));
        Server server(machine);
        const QJsonObject scan = server.data("scan_start", {{"photos", QJsonArray{photo}}});
        QCOMPARE(scan.value("photos").toArray().size(), 1);
        QCOMPARE(scan.value("findings").toArray(), QJsonArray{});
        // Nothing waits, so it is not open.
        QCOMPARE(scan.value("open").toBool(), false);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    void aScanReadsWithTheReaderItIsHanded() {
        const QTemporaryDir dir;
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        const std::vector<ScanPhoto> photos{plainPhoto(dir, 400), plainPhoto(dir, 600)};
        // The script: what is "seen" in each photo, told apart by its width; no barcode is in either.
        const QRectF first(0.25, 0.5, 0.125, 0.0625);
        const QRectF second(0.5, 0.25, 0.25, 0.125);
        QList<QSize> given;
        const Scans::Reader reader = [&](const ScanPhoto &photo) -> std::expected<QList<Scans::Reading>, Failure> {
            given << photo.picture().size();
            if (photo.picture().width() == 400)
                return QList<Scans::Reading>{{.area = first, .read = Scans::BarcodeRead{.isbn = dispossessed}}};
            return QList<Scans::Reading>{{.area = second, .read = Scans::BarcodeRead{.isbn = unknown}},
                                         {.area = first, .read = Scans::BarcodeRead{.isbn = "9781861972712"}}};
        };

        const auto ran = ScanPipeline::run(library, photos, reader, scripted);
        QVERIFY2(ran, qPrintable(Fixtures::whyNot(ran)));
        // The reader was handed each photo as it was let in, in their order.
        QCOMPARE(given, (QList<QSize>{{400, 300}, {600, 300}}));
        const Scans::Scan &scan = ran->scan;
        QCOMPARE(scan.photos.size(), 2);
        QCOMPARE(scan.findings.size(), 3);
        // What it read is what the findings are: where, what, and in which photo.
        const Finding &added = scan.findings.at(0);
        QCOMPARE(added.photo, scan.photos.at(0).id);
        QCOMPARE(added.area, first);
        QCOMPARE(added.read, Scans::Read(Scans::BarcodeRead{.isbn = dispossessed}));
        QCOMPARE(added.state, Finding::State::Added);
        const auto copy = PaperCopies::copy(library, added.copy);
        QVERIFY(copy);
        QCOMPARE(library.book(copy->book)->meta.title, "The Dispossessed");
        const Finding &waiting = scan.findings.at(1);
        QCOMPARE(waiting.photo, scan.photos.at(1).id);
        QCOMPARE(waiting.area, second);
        QCOMPARE(waiting.state, Finding::State::Waiting);
        QCOMPARE(waiting.why, Finding::Why::Unknown);
        QCOMPARE(waiting.copy, 0);
        // What the catalogs could not be asked about waits too, and says that.
        QCOMPARE(scan.findings.at(2).state, Finding::State::Waiting);
        QCOMPARE(scan.findings.at(2).why, Finding::Why::NotLookedUp);
        QCOMPARE(library.books().size(), 1);
        // It is kept as it was answered.
        const auto kept = Scans::scan(library, scan.id);
        QVERIFY(kept);
        QCOMPARE(kept->toJson(), scan.toJson());
        QCOMPARE(Scans::all(library).size(), 1);
    }

    void aNewBookSeenTwiceInAScanIsOneBookWithTwoCopies() {
        const QTemporaryDir dir;
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        const std::vector<ScanPhoto> photos{plainPhoto(dir, 400), plainPhoto(dir, 600)};
        int asked = 0;
        const auto catalogs = [&asked](const BookMeta &details) {
            ++asked;
            return scripted(details);
        };
        // The same book in both photos, and another between them.
        const Scans::Reader reader = [](const ScanPhoto &photo) -> std::expected<QList<Scans::Reading>, Failure> {
            const QRectF where(0.25, 0.25, 0.25, 0.125);
            if (photo.picture().width() == 400)
                return QList<Scans::Reading>{{.area = where, .read = Scans::BarcodeRead{.isbn = lathe}},
                                             {.area = where, .read = Scans::BarcodeRead{.isbn = dispossessed}}};
            return QList<Scans::Reading>{{.area = where, .read = Scans::BarcodeRead{.isbn = lathe}}};
        };
        const auto ran = ScanPipeline::run(library, photos, reader, catalogs);
        QVERIFY2(ran, qPrintable(Fixtures::whyNot(ran)));
        QCOMPARE(library.books().size(), 2);
        const auto first = PaperCopies::copy(library, ran->scan.findings.at(0).copy);
        const auto again = PaperCopies::copy(library, ran->scan.findings.at(2).copy);
        QVERIFY(first && again);
        QVERIFY(first->id != again->id);
        QCOMPARE(again->book, first->book);
        QCOMPARE(PaperCopies::of(library, first->book).size(), 2);
        // Each ISBN was asked for once.
        QCOMPARE(asked, 2);
    }

    // The ISBN a barcode was read as is the copy's own (#395): of the copy a
    // new book is made with, and of each further copy of it the scan sees.
    // It is not the book's: that one is part of what the book is across computers.
    void theIsbnThatWasReadIsTheCopysOwn() {
        const QTemporaryDir dir;
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        const std::vector<ScanPhoto> photos{plainPhoto(dir, 400)};
        const Scans::Reader reader = [](const ScanPhoto &) -> std::expected<QList<Scans::Reading>, Failure> {
            const QRectF where(0.25, 0.25, 0.25, 0.125);
            return QList<Scans::Reading>{{.area = where, .read = Scans::BarcodeRead{.isbn = lathe}},
                                         {.area = where, .read = Scans::BarcodeRead{.isbn = dispossessed}},
                                         {.area = where, .read = Scans::BarcodeRead{.isbn = lathe}}};
        };
        const auto ran = ScanPipeline::run(library, photos, reader, scripted);
        QVERIFY2(ran, qPrintable(Fixtures::whyNot(ran)));
        QCOMPARE(ran->scan.findings.size(), 3);
        const QStringList read{lathe, dispossessed, lathe};
        for (qsizetype at = 0; at < read.size(); ++at) {
            const auto copy = PaperCopies::copy(library, ran->scan.findings.at(at).copy);
            QVERIFY(copy);
            QCOMPARE(copy->toJson().value("isbn").toString(), read.at(at));
            QCOMPARE(library.book(copy->book)->meta.isbn, QString());
        }
        QCOMPARE(library.books().size(), 2);
    }

    void aScanWhosePhotosCannotBeKeptIsNoScan() {
        const QTemporaryDir dir;
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        // Where a scan's photos are kept, a file is in the way.
        QVERIFY(Fixtures::write(library.root() + "/.scans", "in the way"));
        const std::vector<ScanPhoto> photos{plainPhoto(dir, 400)};
        const Scans::Reader reader = [](const ScanPhoto &) -> std::expected<QList<Scans::Reading>, Failure> {
            return QList<Scans::Reading>{{.area = QRectF(0.25, 0.25, 0.25, 0.125), .read = Scans::BarcodeRead{.isbn = dispossessed}}};
        };
        const auto ran = ScanPipeline::run(library, photos, reader, scripted);
        QVERIFY(!ran);
        QCOMPARE(ran.error().code(), Failure::Code::LibraryUnwritable);
        // Nothing was added, and no scan without its photo is left.
        QVERIFY(Scans::all(library).isEmpty());
        QVERIFY(library.books().isEmpty());
    }

    void aReaderThatCouldNotLookLeavesNothingBehind() {
        const QTemporaryDir dir;
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        const std::vector<ScanPhoto> photos{plainPhoto(dir, 400), plainPhoto(dir, 600)};
        // It reads the first photo and gives up on the second.
        const Scans::Reader reader = [](const ScanPhoto &photo) -> std::expected<QList<Scans::Reading>, Failure> {
            if (photo.picture().width() == 400)
                return QList<Scans::Reading>{{.area = QRectF(0.25, 0.25, 0.25, 0.125), .read = Scans::BarcodeRead{.isbn = dispossessed}}};
            return std::unexpected(Failure::said("The reader has no eyes today."));
        };
        const auto ran = ScanPipeline::run(library, photos, reader, scripted);
        QVERIFY(!ran);
        QCOMPARE(ran.error().text(), "The reader has no eyes today.");
        QVERIFY(Scans::all(library).isEmpty());
        QVERIFY(library.books().isEmpty());
        QVERIFY(!QDir(library.root() + "/.scans").exists());
    }
};

QTEST_GUILESS_MAIN(ScanTests)
#include "scan_tests.moc"
