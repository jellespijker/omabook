// Reading the spines of a shelf photo into a scan's findings (#385). The
// reader cuts a photo into tiles and asks a model what it can read on each;
// here the model is a stand-in that answers from a script, and the test
// checks what it was shown, the readings that come back, and what a scan
// handed this reader then writes in a library, with a catalog of the test's
// own. No real model or catalog is asked.

#include <QBuffer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>
#include <vector>

#include "booksetting.h"
#include "fixtures.h"
#include "library.h"
#include "papercopies.h"
#include "scanpipeline.h"
#include "scans.h"
#include "scanshelves.h"
#include "spinereader.h"
#include "spinetiles.h"

using Scans::Finding;
using Scans::SpineRead;
using SpineTiles::Seen;
using namespace Qt::StringLiterals;

namespace {

// A photo of nothing much, let in, `width` by `height` pixels.
[[nodiscard]] ScanPhoto plainPhoto(const QTemporaryDir &dir, int width, int height) {
    const QString file = dir.filePath(u"plain-%1x%2.png"_s.arg(width).arg(height));
    Fixtures::write(file, Fixtures::picture(width, height, Qt::darkCyan));
    return *ScanPhoto::admit(file);
}

// A spine as the model answers it: where in its tile, from 0 to 1 across and down.
[[nodiscard]] QJsonObject spine(const QString &title, const QString &author, double left, double right, bool partly = false) {
    return {{"title", title}, {"author", author}, {"partly", partly}, {"box", QJsonArray{left, 0.05, right, 0.95}}};
}
[[nodiscard]] QString spines(const QJsonArray &said) {
    return QString::fromUtf8(QJsonDocument(QJsonObject{{"spines", said}}).toJson(QJsonDocument::Compact));
}

// The stand-in model: it answers the question of the shelves with one shelf
// from a tenth to nine tenths down, and each tile, in the order it is shown
// them, with the next answer of the script; and it keeps what it was shown.
struct Model {
    QStringList tiles;  // the script, one answer for each tile
    QList<QSize> shown; // the size of each picture it was shown
    QStringList asked;  // and what it was asked of each
    std::optional<Failure> fails;

    [[nodiscard]] SpineReader::Model asModel() {
        return [this](const Seeing::Picture &picture, const QString &prompt) -> std::expected<QString, Failure> {
            shown << QImage::fromData(picture.bytes).size();
            asked << prompt;
            if (fails)
                return std::unexpected(*fails);
            if (prompt == SpineReader::shelvesPrompt())
                return u"Here they are:\n```json\n{\"shelves\": [{\"top\": 0.1, \"bottom\": 0.9}]}\n```"_s;
            const qsizetype tile = asked.count(SpineReader::spinesPrompt()) - 1;
            return tiles.value(tile, spines({}));
        };
    }
};

// A catalog of the test's own, asked by a title and an author: Moby-Dick is
// one work, by another way of writing its title, with an edition's details
// that a spine must not bring; Dune only by another author than the one read.
struct Catalog {
    QStringList asked;

    [[nodiscard]] IsbnLookup::Catalogs asCatalogs() {
        return [this](const BookMeta &details) {
            asked << details.title;
            BookOps::LookUp answer;
            if (details.title == "Moby-Dick")
                answer.candidates << MetaCandidate::fromJson({{"title", "Moby Dick"},
                                                              {"authors", QJsonArray{"Herman Melville"}},
                                                              {"isbn", "9780142437247"},
                                                              {"publisher", "Penguin"},
                                                              {"published", "2003"},
                                                              {"language", "en"},
                                                              {"description", "A whale of a tale."}},
                                                             "script");
            if (details.title == "Dune")
                answer.candidates << MetaCandidate::fromJson(
                    {{"title", "Dune"}, {"authors", QJsonArray{"Brian Herbert"}}, {"description", "Another Dune."}}, "script");
            return answer;
        };
    }
};

// A library with The Dispossessed in it, and a scan of one photo of a shelf
// handed the spine reader, with the stand-in model and catalog.
struct Shelf {
    QTemporaryDir dir;
    Library library{dir.filePath("Library")};
    qint64 had = 0;
    Model model{
        .tiles = {spines({spine("The Dispossessed", "Ursula K. Le Guin", 0.1, 0.15), spine("Moby-Dick", "Herman Melville", 0.3, 0.35),
                          spine("", "", 0.5, 0.55), spine("The Left Hand of", "", 0.6, 0.65, true)}),
                  spines({spine("Dune", "Frank Herbert", 0.4, 0.45), spine("Dune", "Frank Herbert", 0.46, 0.51),
                          spine("Solaris", "", 0.7, 0.75)})},
        .shown = {},
        .asked = {},
        .fails = std::nullopt};
    Catalog catalog;
    std::expected<ScanPipeline::Ran, Failure> ran = std::unexpected(Failure(Failure::Code::AiOff));

    Shelf() {
        if (!library.open())
            return;
        BookMeta mine;
        mine.title = "The Dispossessed";
        mine.authors = {"Ursula K. Le Guin"};
        mine.description = "Mine.";
        const auto book = BookSetting::addEntry(library, mine, true, false);
        had = book ? book->id : 0;
        const std::vector<ScanPhoto> photos{plainPhoto(dir, 1600, 1200)};
        ran = ScanPipeline::run(
            library, photos, [this](const ScanPhoto &one) { return SpineReader::read(one, model.asModel()); }, catalog.asCatalogs());
    }
};

} // namespace

class SpineReaderTests : public QObject {
    Q_OBJECT

private slots:
    // A photo of three shelves, as the spike's (#370), is cut into twelve
    // tiles at its own resolution, four across each shelf, each sharing a
    // strip wider than a spine with the next; together they cover the shelves.
    void aShelfIsCutIntoQuartersThatOverlap() {
        const QSize photo(3648, 2736);
        const QList<SpineTiles::Shelf> shelves{{.top = 0.0, .bottom = 0.33}, {.top = 0.34, .bottom = 0.66}, {.top = 0.67, .bottom = 1.0}};
        const QList<QRect> tiles = SpineTiles::tiles(photo, shelves);
        QCOMPARE(tiles.size(), 12);
        for (qsizetype shelf = 0; shelf < 3; ++shelf) {
            const QList<QRect> across = tiles.mid(shelf * 4, 4);
            QCOMPARE(across.first().left(), 0);
            QCOMPARE(across.last().right(), photo.width() - 1);
            for (const QRect &tile : across) {
                QVERIFY2(tile.width() > 1000 && tile.width() < 1200, qPrintable(QString::number(tile.width())));
                // As tall as the shelf, and a little more.
                QVERIFY(tile.top() <= shelves.at(shelf).top * photo.height());
                QVERIFY(tile.bottom() >= shelves.at(shelf).bottom * photo.height() - 1);
            }
            for (qsizetype next = 1; next < 4; ++next)
                QVERIFY(across.at(next - 1).intersected(across.at(next)).width() >= 200);
        }
        // With no shelves said, rows that overlap alike.
        const QList<QRect> rows = SpineTiles::tiles(QSize(1600, 1200), {});
        QVERIFY(rows.size() >= 8);
        QCOMPARE(rows.last().bottom(), 1199);
        QVERIFY(rows.at(0).intersected(rows.at(4)).height() > 0);
    }

    // A spine in the strip two tiles share is read twice and is one spine,
    // the better reading kept; two of the same book side by side stay two.
    void aSpineSeenInTwoTilesIsOneSpine() {
        const QList<QRect> tiles{QRect(0, 0, 500, 400), QRect(400, 0, 500, 400)};
        const QList<Seen> seen{
            {.tile = 0, .area = QRectF(410, 10, 30, 380), .read = {.title = "Moby-", .author = {}, .partly = true}},
            {.tile = 0, .area = QRectF(450, 10, 30, 380), .read = {.title = "Dune", .author = "Frank Herbert"}},
            {.tile = 0, .area = QRectF(100, 10, 30, 380), .read = {.title = "Solaris", .author = {}}},
            {.tile = 1, .area = QRectF(412, 12, 28, 376), .read = {.title = "Moby-Dick", .author = "Herman Melville"}},
            {.tile = 1, .area = QRectF(451, 10, 30, 380), .read = {.title = "Dune", .author = "Frank Herbert"}},
            {.tile = 1, .area = QRectF(482, 10, 30, 380), .read = {.title = "Dune", .author = "Frank Herbert"}},
        };
        const QList<Seen> one = SpineTiles::reconciled(tiles, seen);
        QCOMPARE(one.size(), 4);
        QCOMPARE(one.at(0).read.title, "Moby-Dick");
        QCOMPARE(one.at(0).read.author, "Herman Melville");
        QVERIFY(!one.at(0).read.partly);
        QCOMPARE(one.at(1).read.title, "Dune");
        QCOMPARE(one.at(2).read.title, "Solaris");
        // The second Dune of the second tile was not seen in the first: it is another copy.
        QCOMPARE(one.at(3).read.title, "Dune");
        QCOMPARE(one.at(3).area, QRectF(482, 10, 30, 380));
    }

    // What a model answers is read leniently: between words, in a block of
    // code, with places from 0 to 1000; an answer that is no JSON is none.
    void aModelsAnswerIsReadAsItIsWritten() {
        const auto read = SpineReader::spinesOf(
            u"Sure!\n```json\n{\"spines\": [{\"title\": \" The  Hobbit \", \"author\": \"J.R.R. Tolkien\", \"box\": [100, 0, 200, 1000]},"
            " {\"title\": \"\", \"author\": \"\"}]}\n```"_s);
        QVERIFY(read);
        QCOMPARE(read->size(), 2);
        QCOMPARE(read->at(0).read.title, "The Hobbit");
        QCOMPARE(read->at(0).box, std::optional(QRectF(0.1, 0, 0.1, 1)));
        QVERIFY(read->at(1).read.title.isEmpty());
        QVERIFY(!read->at(1).box);
        QVERIFY(!SpineReader::spinesOf(u"I see many books."_s));
        QCOMPARE(SpineReader::shelvesOf(u"{\"shelves\": [{\"top\": 0.6, \"bottom\": 0.9}, {\"top\": 0.1, \"bottom\": 0.5}]}"_s),
                 (QList<SpineTiles::Shelf>{{.top = 0.1, .bottom = 0.5}, {.top = 0.6, .bottom = 0.9}}));
        QVERIFY(SpineReader::shelvesOf(u"three shelves"_s).isEmpty());
    }

    // The model is shown the photo made smaller to find its shelves, and then
    // each tile at the photo's own resolution, asked only for what it can
    // read; the readings come back placed in the photo, each spine once. A
    // tile it answers no JSON for is one reading of nothing over that tile.
    void thePhotoIsShownInTilesAtItsOwnResolution() {
        const QTemporaryDir dir;
        const ScanPhoto photo = plainPhoto(dir, 3200, 1200);
        const QList<QRect> tiles = SpineTiles::tiles(photo.picture().size(), {{.top = 0.1, .bottom = 0.9}});
        QCOMPARE(tiles.size(), 4);
        // Moby-Dick stands where the first two tiles meet.
        const QRectF moby(tiles.at(1).left() + 10, 200, 40, 800);
        const auto inTile = [&](qsizetype tile, double x) { return (x - tiles.at(tile).left()) / tiles.at(tile).width(); };
        Model model{.tiles = {spines({spine("Moby-Dick", "Herman Melville", inTile(0, moby.left()), inTile(0, moby.right()))}),
                              spines({spine("Moby-Dick", "Herman Melville", inTile(1, moby.left()), inTile(1, moby.right())),
                                      spine("", "", 0.5, 0.55)}),
                              u"Too blurry, sorry."_s, spines({})},
                    .shown = {},
                    .asked = {},
                    .fails = std::nullopt};

        const auto readings = SpineReader::read(photo, model.asModel());
        QVERIFY2(readings, qPrintable(Fixtures::whyNot(readings)));
        QCOMPARE(model.asked.first(), SpineReader::shelvesPrompt());
        QCOMPARE(model.shown.first(), QSize(1600, 600));
        QCOMPARE(model.asked.count(SpineReader::spinesPrompt()), 4);
        for (qsizetype tile = 0; tile < tiles.size(); ++tile)
            QCOMPARE(model.shown.at(tile + 1), tiles.at(tile).size());
        QVERIFY(SpineReader::spinesPrompt().contains("do not guess"));
        QVERIFY(SpineReader::spinesPrompt().contains("exactly as printed"));

        QCOMPARE(readings->size(), 3);
        const auto read = [&](qsizetype place) { return std::get<SpineRead>(readings->at(place).read); };
        QCOMPARE(read(0).title, "Moby-Dick");
        // Where it was seen, measured in the photo's width.
        const QRectF area = readings->at(0).area;
        QVERIFY2(std::abs(area.left() * 3200 - moby.left()) < 2 && std::abs(area.width() * 3200 - moby.width()) < 2,
                 qPrintable(u"%1 %2"_s.arg(area.left() * 3200).arg(area.width() * 3200)));
        QVERIFY(read(1).title.isEmpty());
        // The tile not understood: nothing read, over the whole of it.
        QVERIFY(read(2).title.isEmpty());
        QCOMPARE(readings->at(2).area.left() * 3200, double(tiles.at(2).left()));
        QCOMPARE(readings->at(2).area.width() * 3200, double(tiles.at(2).width()));
    }

    // A model that can't be asked stops the reading at once, with its reason.
    void aModelThatFailsReadsNothing() {
        const QTemporaryDir dir;
        Model model{.tiles = {}, .shown = {}, .asked = {}, .fails = Failure(Failure::Code::AiOff)};
        const auto readings = SpineReader::read(plainPhoto(dir, 800, 600), model.asModel());
        QVERIFY(!readings);
        QCOMPARE(readings.error().code(), Failure::Code::AiOff);
        QCOMPARE(model.asked.size(), 1);
    }

    // A scan handed the spine reader (Shelf): a title read whole is the library's book
    // when it has one, which gains a copy and keeps its details; else a new
    // book as printed, in no collection. A catalog adds a description, cover
    // and language only to a new book, only with an author read, and only
    // where exactly one work agrees; never an ISBN, year or publisher. What
    // has no title, or part of one, waits. Each finding says how it was added.
    void aScanOfSpinesAddsWhatWasRead() {
        Shelf shelf;
        QVERIFY(shelf.had > 0);
        const auto &ran = shelf.ran;
        QVERIFY2(ran, qPrintable(Fixtures::whyNot(ran)));
        Library &library = shelf.library;
        const qint64 had = shelf.had;
        Catalog &catalog = shelf.catalog;
        const QList<Finding> &findings = ran->scan.findings;
        QCOMPARE(findings.size(), 7);
        for (const Finding &finding : findings)
            QCOMPARE(Scans::kindOf(finding.read), "spine");

        // The library's own book: another copy, its details as they were.
        const Finding &again = findings.at(0);
        QCOMPARE(again.state, Finding::State::Added);
        QCOMPARE(Scans::bookOf(library, again), had);
        QCOMPARE(PaperCopies::of(library, had).size(), 2);
        QCOMPARE(library.book(had)->meta.description, "Mine.");
        QCOMPARE(again.toJson().value("added_as").toString(), "read");

        // A new book as printed, which the one work a catalog knows by both gives its description and language.
        const Finding &moby = findings.at(1);
        QCOMPARE(moby.state, Finding::State::Added);
        const auto whale = library.book(Scans::bookOf(library, moby));
        QVERIFY(whale);
        QCOMPARE(whale->meta.title, "Moby-Dick");
        QCOMPARE(whale->meta.authors, QStringList{"Herman Melville"});
        QCOMPARE(whale->meta.description, "A whale of a tale.");
        QCOMPARE(whale->meta.language, "en");
        QVERIFY(whale->meta.isbn.isEmpty());
        QVERIFY(whale->meta.publisher.isEmpty());
        QVERIFY(whale->meta.published.isEmpty());
        QVERIFY(PaperCopies::of(library, whale->id).first().details.isbn.isEmpty());
        QVERIFY(library.collectionsOf(*whale).isEmpty());
        QCOMPARE(moby.toJson().value("added_as").toString(), "catalog");
        QCOMPARE(std::get<SpineRead>(moby.read).title, "Moby-Dick");

        // Nothing read, and part of a title: they wait.
        QCOMPARE(findings.at(2).state, Finding::State::Waiting);
        QCOMPARE(findings.at(2).why, Finding::Why::Unread);
        QCOMPARE(findings.at(3).state, Finding::State::Waiting);
        QCOMPARE(findings.at(3).why, Finding::Why::Partly);
        QCOMPARE(findings.at(3).toJson().value("why").toString(), "partly_read");
        QCOMPARE(findings.at(3).toJson().value("read").toObject().value("partly").toBool(), true);

        // Two of one book side by side: one new book with two copies; the
        // catalog knows it only by another author, so it stays as read.
        const qint64 dune = Scans::bookOf(library, findings.at(4));
        QVERIFY(dune > 0);
        QCOMPARE(Scans::bookOf(library, findings.at(5)), dune);
        QCOMPARE(PaperCopies::of(library, dune).size(), 2);
        QVERIFY(library.book(dune)->meta.description.isEmpty());
        QCOMPARE(findings.at(4).toJson().value("added_as").toString(), "read");

        // With no author read, no catalog is asked.
        const auto solaris = library.book(Scans::bookOf(library, findings.at(6)));
        QVERIFY(solaris);
        QCOMPARE(solaris->meta.title, "Solaris");
        QVERIFY(solaris->meta.authors.isEmpty());
        QCOMPARE(catalog.asked, (QStringList{"Moby-Dick", "Dune"}));

        // How each was added is kept, and read back as it was written.
        const auto kept = Scans::scan(library, ran->scan.id);
        QVERIFY(kept);
        QCOMPARE(kept->toJson(), ran->scan.toJson());
    }

    // The shelf a scan of spines saw is offered, and no spot is made until
    // one is asked for; then the copies seen on it stand there.
    void aShelfSeenIsMadeASpotOnlyWhenAsked() {
        Shelf shelf;
        QVERIFY2(shelf.ran, qPrintable(Fixtures::whyNot(shelf.ran)));
        Library &library = shelf.library;
        const QList<Finding> &findings = shelf.ran->scan.findings;
        const auto kept = Scans::scan(library, shelf.ran->scan.id);
        QVERIFY(kept);
        // One shelf, with every spine on it, from the left.
        const QList<ScanShelves::Shelf> shelves = ScanShelves::of(*kept);
        QCOMPARE(shelves.size(), 1);
        QCOMPARE(shelves.first().findings.size(), 7);
        QCOMPARE(shelves.first().findings.first(), findings.first().id);
        QVERIFY(SpotTree(library).all().isEmpty());
        const auto spot = ScanShelves::make(library, findings.at(1).id, "Shelf 1");
        QVERIFY2(spot, qPrintable(Fixtures::whyNot(spot)));
        QCOMPARE(PaperCopies::copy(library, findings.at(1).copy)->details.spot, spot->id);
        QCOMPARE(PaperCopies::copy(library, findings.at(4).copy)->details.spot, spot->id);
        // Asked again, the spot there is taken.
        const auto sameSpot = ScanShelves::make(library, findings.at(6).id, "shelf 1");
        QVERIFY(sameSpot);
        QCOMPARE(sameSpot->id, spot->id);
        QCOMPARE(SpotTree(library).all().size(), 1);
    }
};

QTEST_MAIN(SpineReaderTests)
#include "spinereader_tests.moc"
