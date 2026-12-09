// A scan between one's own computers (#401): a scan and its findings are
// entities of the personal space's change log, its photos travel as files
// beside it, a finding settled on one computer is settled on the other, and
// nothing of a scan goes into a shared or published space.

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QImage>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>
#include <algorithm>
#include <vector>

#include "catalogstandin.h"
#include "changelog.h"
#include "ean13.h"
#include "fixtures.h"
#include "library.h"
#include "mcpharness.h"
#include "papercopies.h"
#include "publishedspace.h"
#include "remote.h"
#include "replication.h"
#include "scanpictures.h"
#include "scanpipeline.h"
#include "scans.h"
#include "sharedspace.h"
#include "sharedspaces.h"
#include "spots.h"
#include "sync.h"

using Scans::Finding;
using namespace Qt::StringLiterals;

namespace {

// A book a catalog knows, and one it does not.
const QString dispossessed = "9780306406157";
const QString unknown = "9791090636071";

// The catalogs as a scan in this process is handed them: the one book, by its ISBN.
[[nodiscard]] BookOps::LookUp scripted(const BookMeta &details) {
    BookOps::LookUp answer;
    if (details.isbn == dispossessed)
        answer.candidates << MetaCandidate::fromJson(
            {{"title", "The Dispossessed"}, {"authors", QJsonArray{"Ursula K. Le Guin"}}, {"isbn", dispossessed}}, "script");
    return answer;
}

// A photo of nothing much, let in, `width` pixels wide.
[[nodiscard]] ScanPhoto plainPhoto(const QTemporaryDir &dir, int width) {
    const QString file = dir.filePath(u"plain-%1.png"_s.arg(width));
    Fixtures::write(file, Fixtures::picture(width, 300, Qt::darkCyan));
    return *ScanPhoto::admit(file);
}

// A scan of two photos: the book the catalog knows in the first, added; one it does not in the second, waiting.
[[nodiscard]] std::expected<ScanPipeline::Ran, Failure> scanTwo(Library &library, const QTemporaryDir &dir) {
    const std::vector<ScanPhoto> photos{plainPhoto(dir, 400), plainPhoto(dir, 600)};
    const Scans::Reader reader = [](const ScanPhoto &photo) -> std::expected<QList<Scans::Reading>, Failure> {
        if (photo.picture().width() == 400)
            return QList<Scans::Reading>{{.area = QRectF(0.25, 0.5, 0.125, 0.0625), .read = Scans::BarcodeRead{.isbn = dispossessed}}};
        return QList<Scans::Reading>{{.area = QRectF(0.5, 0.25, 0.25, 0.125), .read = Scans::BarcodeRead{.isbn = unknown}}};
    };
    return ScanPipeline::run(library, photos, reader, scripted);
}

// The bytes of a file, empty when there is none.
[[nodiscard]] QByteArray bytesOf(const QString &file) {
    QFile read(file);
    return read.open(QIODevice::ReadOnly) ? read.readAll() : QByteArray();
}

// How many operations a library's log holds of scans and findings.
[[nodiscard]] qint64 scanOps(const Library &library) {
    QSqlQuery query = ChangeLog::query(library, "SELECT COUNT(*) FROM live_ops WHERE entity IN ('scan', 'finding')");
    return query.next() ? query.value(0).toLongLong() : -1;
}

// Whether an operation is of a scan or a finding, or names a photo.
[[nodiscard]] bool speaksOfAScan(const SpaceOperation &op) {
    return op.entity == "scan" || op.entity == "finding" || op.value.contains(".scans/") || op.field == "photos";
}

// Two libraries of one person with the same book, a file, synced once so
// they are paired. "There" is this build's omabook behind a stand-in ssh.
struct TwoComputers {
    TwoComputers() : here(dir.filePath("Here")), there(dir.filePath("There")) {
        QVERIFY(Fixtures::epub(dir.filePath("shared.epub"), "On Two Shelves"));
        QVERIFY(here.open() && there.open());
        QVERIFY(here.add(dir.filePath("shared.epub")).id > 0);
        QVERIFY(there.add(dir.filePath("shared.epub")).id > 0);
        ssh = Fixtures::standInSsh(dir.path(), OMABOOK_BINARY);
        QVERIFY2(sync().isEmpty(), "the first sync");
    }

    // Each command there within two minutes: one that hangs is a sync's problem, said, never a test that waits.
    [[nodiscard]] Remote remote() const { return Remote("laptop:" + dir.filePath("There"), {"timeout", "120", ssh}); }
    [[nodiscard]] QString sync() { return syncLibrary(here, remote()).problems.join('\n'); }

    QTemporaryDir dir;
    Library here, there;
    QString ssh;
};

} // namespace

class ScanSyncTests : public QObject {
    Q_OBJECT

private slots:
    // A scan made here is there after a sync: its photos, as they were kept,
    // and its findings, each where it was seen and as it was left; the one
    // that made a paper copy speaks there of that copy, as it is there. A
    // sync with nothing new writes nothing.
    void aScanArrivesWithItsFindingsAndPhotos() {
        TwoComputers two;
        const auto ran = scanTwo(two.here, two.dir);
        QVERIFY2(ran, qPrintable(Fixtures::whyNot(ran)));
        QCOMPARE(two.sync(), QString());

        const QList<Scans::Scan> scans = Scans::all(two.there);
        QCOMPARE(scans.size(), 1);
        const Scans::Scan &scan = scans.first();
        QCOMPARE(scan.started, ran->scan.started);
        QCOMPARE(scan.photos.size(), 2);
        for (qsizetype photo = 0; photo < scan.photos.size(); ++photo) {
            QCOMPARE(scan.photos.at(photo).size, ran->scan.photos.at(photo).size);
            QVERIFY(!bytesOf(ran->scan.photos.at(photo).file).isEmpty());
            QCOMPARE(bytesOf(scan.photos.at(photo).file), bytesOf(ran->scan.photos.at(photo).file));
        }
        QCOMPARE(scan.findings.size(), 2);
        const Finding &added = scan.findings.at(0);
        QCOMPARE(added.photo, scan.photos.at(0).id);
        QCOMPARE(added.area, QRectF(0.25, 0.5, 0.125, 0.0625));
        QCOMPARE(added.read, Scans::Read(Scans::BarcodeRead{.isbn = dispossessed}));
        QCOMPARE(added.state, Finding::State::Added);
        QCOMPARE(PaperCopies::globalId(two.there, added.copy), PaperCopies::globalId(two.here, ran->scan.findings.at(0).copy));
        QCOMPARE(two.there.book(Scans::bookOf(two.there, added))->meta.title, "The Dispossessed");
        const Finding &waiting = scan.findings.at(1);
        QCOMPARE(waiting.photo, scan.photos.at(1).id);
        QCOMPARE(waiting.state, Finding::State::Waiting);
        QCOMPARE(waiting.why, Finding::Why::Unknown);
        QVERIFY(scan.open());

        // Again: nothing to do, nothing written into either log.
        const qint64 opsHere = scanOps(two.here), opsThere = scanOps(two.there);
        QVERIFY(opsHere > 0);
        QCOMPARE(two.sync(), QString());
        QCOMPARE(scanOps(two.here), opsHere);
        QCOMPARE(scanOps(two.there), opsThere);
        QCOMPARE(Scans::all(two.there).size(), 1);
    }

    // A scan into a spot arrives saying the spot each photo shows, and a
    // finding the same as another, in an overlapping photo, is the same as
    // that one there too (#399).
    void aScanIntoASpotArrivesWithItsSpot() {
        TwoComputers two;
        const auto study = Spots::add(two.here, "Study");
        QVERIFY2(study, qPrintable(Fixtures::whyNot(study)));
        const std::vector<ScanPhoto> photos{plainPhoto(two.dir, 400), plainPhoto(two.dir, 600)};
        const Scans::Reader reader = [](const ScanPhoto &) -> std::expected<QList<Scans::Reading>, Failure> {
            return QList<Scans::Reading>{{.area = QRectF(0.25, 0.5, 0.125, 0.0625), .read = Scans::BarcodeRead{.isbn = dispossessed}}};
        };
        const auto ran = ScanPipeline::run(two.here, photos, reader, scripted, {study->id, study->id});
        QVERIFY2(ran, qPrintable(Fixtures::whyNot(ran)));
        QCOMPARE(ran->scan.findings.at(1).state, Finding::State::Same);
        QCOMPARE(two.sync(), QString());

        const QList<Scans::Scan> scans = Scans::all(two.there);
        QCOMPARE(scans.size(), 1);
        const Scans::Scan &scan = scans.first();
        QCOMPARE(scan.photos.at(0).spot, study->id);
        QCOMPARE(scan.photos.at(1).spot, study->id);
        QCOMPARE(scan.findings.size(), 2);
        QCOMPARE(scan.findings.at(0).state, Finding::State::Added);
        QCOMPARE(PaperCopies::copy(two.there, scan.findings.at(0).copy)->details.spot, study->id);
        QCOMPARE(scan.findings.at(1).state, Finding::State::Same);
        QCOMPARE(scan.findings.at(1).same, scan.findings.at(0).id);
        QVERIFY(!scan.open());
    }

    // A scan made on the other computer comes here with its photos; the
    // finding that waits, dismissed here, is dismissed there, and the scan,
    // in which nothing waits now, is closed on both.
    void aFindingSettledOnOneComputerIsSettledOnTheOther() {
        TwoComputers two;
        const auto ran = scanTwo(two.there, two.dir);
        QVERIFY2(ran, qPrintable(Fixtures::whyNot(ran)));
        QCOMPARE(two.sync(), QString());
        QList<Scans::Scan> scans = Scans::all(two.here);
        QCOMPARE(scans.size(), 1);
        QCOMPARE(bytesOf(scans.first().photos.at(1).file), bytesOf(ran->scan.photos.at(1).file));
        const Finding waiting = scans.first().findings.at(1);
        QCOMPARE(waiting.state, Finding::State::Waiting);

        QVERIFY(Scans::dismiss(two.here, waiting.id));
        QCOMPARE(two.sync(), QString());
        const auto there = Scans::scan(two.there, ran->scan.id);
        QVERIFY(there);
        QCOMPARE(there->findings.at(1).state, Finding::State::Dismissed);
        QCOMPARE(there->findings.at(0).state, Finding::State::Added);
        QVERIFY(!there->open());
        scans = Scans::all(two.here);
        QCOMPARE(scans.first().findings.at(1).state, Finding::State::Dismissed);
        QVERIFY(!scans.first().open());
    }

    // Nothing of a scan leaves one's own computers: a published space and a
    // shared one carry the book it added, and no scan, finding or photo.
    void aScanGoesIntoNoPublishedOrSharedSpace() {
        QTemporaryDir dir;
        Library library(dir.filePath("ada/Library"));
        library.usePersonFile(dir.filePath("ada/home/omabook/person.key"));
        QVERIFY(library.open());
        const auto ran = scanTwo(library, dir);
        QVERIFY2(ran, qPrintable(Fixtures::whyNot(ran)));
        QVERIFY(std::ranges::any_of(Replication::operations(library), speaksOfAScan));
        const qint64 book = Scans::bookOf(library, ran->scan.findings.first());
        const auto shelf = library.addCollection("Our books");
        QVERIFY(shelf && library.putInCollection(*shelf, book, true));

        constexpr PublishedSpace::Parts everything{
            .graph = true, .questions = true, .ratings = true, .reading = true, .files = true, .annotations = true};
        const auto published = PublishedSpace::operations(library, *shelf, everything, "published:test");
        QVERIFY2(published, qPrintable(Fixtures::whyNot(published)));
        QVERIFY(std::ranges::any_of(*published, [](const SpaceOperation &op) { return op.value == "The Dispossessed"; }));
        QVERIFY(std::ranges::none_of(*published, speaksOfAScan));

        const QString folder = dir.filePath("Share");
        QVERIFY(QDir().mkpath(folder));
        const auto created = SharedSpaces::create(library, "Home", {"graph", "annotations"}, "Our books");
        QVERIFY2(created, qPrintable(Fixtures::whyNot(created)));
        const auto synced = SharedSpaces::sync(library, created->space.space, folder);
        QVERIFY2(synced, qPrintable(Fixtures::whyNot(synced)));
        const QList<SpaceOperation> held = SharedSpace::state(library, created->space.space).accepted;
        QVERIFY(std::ranges::any_of(held, [](const SpaceOperation &op) { return op.value == "The Dispossessed"; }));
        QVERIFY(std::ranges::none_of(held, speaksOfAScan));
        // Nor is a photo among the shared space's files.
        QDirIterator files(folder, QDir::Files, QDirIterator::Subdirectories);
        while (files.hasNext())
            QVERIFY2(!files.next().endsWith(".jpg"), qPrintable(files.filePath()));
    }

    // As an agent meets it: a scan made with the tools on one computer is
    // listed by the tools of the other after `omabook sync`, with its photo;
    // what waits, dismissed there, is dismissed here after the next.
    void anAgentSeesOnOneComputerTheScanMadeOnTheOther() {
        const McpHarness::Machine desk, laptop;
        CatalogStandIn::noRealCatalogs(desk);
        const QString lathe = "9781416556961";
        const QString photo = desk.dir.filePath("table.png");
        QVERIFY(CatalogStandIn::catalog(
            desk, "shelf",
            {{lathe, R"({"candidates": [{"title": "The Lathe of Heaven", "authors": ["Ursula K. Le Guin"], "isbn": "9781416556961"}]})"}}));
        QVERIFY(
            ScanPictures::photo({1600, 1200}, {{Ean13::picture(lathe), {100, 100}}, {Ean13::picture(unknown), {700, 500}}}).save(photo));
        // The desk's ssh reaches the laptop: this build's omabook, in a home of its own.
        desk.program("ssh", "exec '" + Fixtures::standInSsh(laptop.dir.path(), OMABOOK_BINARY).toUtf8() + "' \"$@\"\n");
        const QStringList sync{"sync", "laptop:" + laptop.library, "--library", desk.library, "--create"};
        qint64 made = 0;
        {
            McpHarness::Server here(desk);
            made = here.data("scan_start", {{"photos", QJsonArray{photo}}}).value("id").toInteger();
            QVERIFY2(made > 0 && here.noise().isEmpty(), qPrintable(here.noise().join('\n')));
        }
        McpHarness::Machine::Ran ran = desk.omabook(sync);
        QVERIFY2(ran.code == 0, qPrintable(ran.output + ran.errors));
        {
            McpHarness::Server there(laptop);
            const QJsonArray scans = there.data("scans_list").value("scans").toArray();
            QCOMPARE(scans.size(), 1);
            const qint64 id = scans.first().toObject().value("id").toInteger();
            const QJsonObject scan = there.data("scan_show", {{"scan", id}});
            const QString kept = scan.value("photos").toArray().first().toObject().value("file").toString();
            QVERIFY2(QImage(kept).size() == QSize(1600, 1200), qPrintable(kept));
            const QJsonArray waiting = there.data("scan_findings", {{"scan", id}, {"state", "waiting"}}).value("findings").toArray();
            QCOMPARE(waiting.size(), 1);
            QCOMPARE(waiting.first().toObject().value("read").toObject().value("isbn").toString(), unknown);
            const QJsonArray added = there.data("scan_findings", {{"scan", id}, {"state", "added"}}).value("findings").toArray();
            QCOMPARE(added.size(), 1);
            QCOMPARE(there.data("book_get", {{"id", added.first().toObject().value("book").toInteger()}}).value("title").toString(),
                     "The Lathe of Heaven");
            QVERIFY(there.failure("scan_finding_dismiss", {{"findings", QJsonArray{waiting.first().toObject().value("id")}}}).isEmpty());
            QVERIFY2(there.noise().isEmpty(), qPrintable(there.noise().join('\n')));
        }
        ran = desk.omabook(sync);
        QVERIFY2(ran.code == 0, qPrintable(ran.output + ran.errors));
        McpHarness::Server here(desk);
        QCOMPARE(here.data("scan_findings", {{"scan", made}, {"state", "dismissed"}}).value("findings").toArray().size(), 1);
        QCOMPARE(here.data("scan_show", {{"scan", made}}).value("open").toBool(), false);
        QVERIFY2(here.noise().isEmpty(), qPrintable(here.noise().join('\n')));
    }
};

QTEST_GUILESS_MAIN(ScanSyncTests)
#include "scansync_tests.moc"
