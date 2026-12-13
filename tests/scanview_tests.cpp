// Scans in the window (#400, and of spines #385): photos dropped on it, or picked in a file
// dialog, start a scan; the review list shows each finding that waits beside
// its piece of the photo, where it is corrected or dismissed, by the pointer
// and by the keyboard, and named for a screen reader; and "show me where" on
// a copy a scan made shows the photo with the place it was seen lit. Laid out
// at every size, in German and right to left (the layout survey).

#include <QQmlContext>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickStyle>
#include <QtTest>
#include <array>
#include <string_view>

#include "desk.h"
#include "papercopies.h"
#include "scanpictures.h"
#include "scans.h"
#include "spots.h"

using namespace Qt::StringLiterals;

namespace {

using Scans::Finding;

// The made-up photo: light grey, with a red block where the first finding
// was seen and a blue one where the second was, in an 800 by 600 picture.
const QRect redAt(100, 300, 200, 100);
const QRect blueAt(500, 100, 120, 160);

// The place in the photo, as a finding keeps it: measured in the photo's width.
[[nodiscard]] QRectF areaOf(const QRect &pixels) {
    constexpr qreal across = 800;
    return {pixels.x() / across, pixels.y() / across, pixels.width() / across, pixels.height() / across};
}

[[nodiscard]] QString photoFile(Desk &desk) {
    QImage red(redAt.size(), QImage::Format_RGB32);
    red.fill(QColor(220, 30, 30));
    QImage blue(blueAt.size(), QImage::Format_RGB32);
    blue.fill(QColor(30, 30, 220));
    const QString file = desk.dir.filePath(u"shelf.png"_s);
    ScanPictures::photo(QSize(800, 600), {{red, redAt.topLeft()}, {blue, blueAt.topLeft()}}).save(file);
    return file;
}

// A scan of the photo with two findings that wait: an ISBN no catalog knows, and one none could be asked about.
[[nodiscard]] QList<qint64> scanned(Desk &desk, const QStringList &spots = {}) {
    const Library &library = *desk.backend->library();
    auto photo = ScanPhoto::admit(photoFile(desk));
    if (!photo)
        return {};
    const std::array photos{std::move(*photo)};
    const auto scan = Scans::start(library, photos, spots);
    if (!scan)
        return {};
    QList<qint64> findings;
    for (const auto &[area, isbn, why] : {std::tuple{redAt, u"9780306406157"_s, Finding::Why::Unknown},
                                          std::tuple{blueAt, u"9780141439518"_s, Finding::Why::NotLookedUp}}) {
        const auto finding = Scans::record(library, {.id = 0,
                                                     .scan = scan->id,
                                                     .photo = scan->photos.first().id,
                                                     .area = areaOf(area),
                                                     .read = Scans::BarcodeRead{.isbn = isbn},
                                                     .state = Finding::State::Waiting,
                                                     .copy = 0,
                                                     .why = why,
                                                     .same = 0});
        findings << (finding ? finding->id : 0);
    }
    return findings;
}

// A scan of the photo with two spines that wait (#385): one of which nothing
// could be read, over the red block, and one read only in part, over the blue.
[[nodiscard]] bool spinesScanned(Desk &desk) {
    const Library &library = *desk.backend->library();
    auto photo = ScanPhoto::admit(photoFile(desk));
    if (!photo)
        return false;
    const std::array photos{std::move(*photo)};
    const auto scan = Scans::start(library, photos);
    if (!scan)
        return false;
    for (const auto &[area, read, why] :
         {std::tuple{redAt, Scans::SpineRead{.title = {}, .author = {}, .partly = false, .catalog = false}, Finding::Why::Unread},
          std::tuple{blueAt,
                     Scans::SpineRead{.title = u"The Left Hand of"_s, .author = u"Ursula K. Le Guin"_s, .partly = true, .catalog = false},
                     Finding::Why::Partly}})
        if (!Scans::record(library, {.id = 0,
                                     .scan = scan->id,
                                     .photo = scan->photos.first().id,
                                     .area = areaOf(area),
                                     .read = read,
                                     .state = Finding::State::Waiting,
                                     .copy = 0,
                                     .why = why,
                                     .same = 0}))
            return false;
    return true;
}

[[nodiscard]] qint64 entry(Desk &desk, const QString &title) {
    BookMeta meta;
    meta.title = title;
    meta.authors = {u"Ann Writer"_s};
    return desk.backend->library()->addEntry(meta, false).id;
}

[[nodiscard]] bool select(Desk &desk, qint64 book) {
    return QTest::qWaitFor(
        [&] {
            desk.call("selectOnShelf", book);
            return desk.find("library")->property("selectedId").toLongLong() == book;
        },
        5000);
}

// The item called `name` inside the item called `under`.
[[nodiscard]] QQuickItem *inside(const Desk &desk, const QString &under, const QString &name) {
    QList<QQuickItem *> items{desk.item(under)};
    while (!items.isEmpty() && items.first() != nullptr) {
        QQuickItem *item = items.takeFirst();
        if (item->objectName() == name)
            return item;
        items << item->childItems();
    }
    return nullptr;
}
[[nodiscard]] QString textIn(const Desk &desk, const QString &under, const QString &name) {
    QQuickItem *item = inside(desk, under, name);
    return item ? item->property("text").toString() : QString();
}
[[nodiscard]] QString spoken(QQuickItem *item) { return QQmlProperty(item, "Accessible.name", qmlContext(item)).read().toString(); }

void press(QObject *button) { QMetaObject::invokeMethod(button, "clicked"); }

// The colour the window shows at the middle of an item, and at a point of it.
[[nodiscard]] QColor shownAt(const Desk &desk, QQuickItem *item, QPointF at) {
    const QPoint point = item->mapToScene(at).toPoint();
    return desk.window->grabWindow().pixelColor(point);
}
[[nodiscard]] QColor shownAt(const Desk &desk, QQuickItem *item) { return shownAt(desk, item, {item->width() / 2, item->height() / 2}); }
[[nodiscard]] bool reddish(const QColor &color) { return color.red() > 160 && color.green() < 90 && color.blue() < 90; }
[[nodiscard]] bool bluish(const QColor &color) { return color.blue() > 160 && color.red() < 90 && color.green() < 90; }

// The review list, opened by its key.
[[nodiscard]] bool reviewByKey(Desk &desk) {
    QTest::keyClick(desk.window, Qt::Key_Z);
    return desk.waitForPopup() && desk.find("scanReview")->property("opened").toBool();
}

} // namespace

class ScanViewTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    // Pictures dropped on the window are scanned, as one scan, and what is
    // no picture is left for what else takes a drop; photos picked in the
    // file dialog are scanned too. How it went is said.
    void photosDroppedOrPickedStartAScan() {
        Desk desk("en", QByteArray(), false);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        const QUrl photo = QUrl::fromLocalFile(photoFile(desk));
        const QString notes = desk.dir.filePath(u"notes.txt"_s);
        Fixtures::write(notes, "not a photo\n");
        const QList<QUrl> rest = desk.backend->scans()->takePhotos({photo, QUrl::fromLocalFile(notes)});
        QCOMPARE(rest, QList<QUrl>{QUrl::fromLocalFile(notes)});
        QTRY_COMPARE(Scans::all(*desk.backend->library()).size(), 1);
        QTRY_VERIFY(!desk.backend->scans()->busy());
        QTRY_COMPARE(desk.backend->message(), u"No book's barcode was seen in the photos."_s);
        QCOMPARE(Scans::all(*desk.backend->library()).first().photos.size(), 1);

        // The key asks for photos in a file dialog; those picked are scanned.
        QVERIFY(desk.run("library.scan"));
        emit desk.picker.picked(FilePicker::ScanPhotos, {photo, photo});
        QTRY_COMPARE(Scans::all(*desk.backend->library()).size(), 2);
        QTRY_VERIFY(!desk.backend->scans()->busy());
        QCOMPARE(Scans::all(*desk.backend->library()).last().photos.size(), 2);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // A video dropped on the window is taken too (#387), and read for its
    // spines: with the AI off here, the scan is refused with why, and nothing
    // is written.
    void aVideoDroppedIsReadForItsSpines() {
        Desk desk("en", QByteArray(), false);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.settings->setAiProvider(u"off"_s);
        const QString video = desk.dir.filePath(u"pan.mp4"_s);
        Fixtures::write(video, "a pan along a shelf");
        QCOMPARE(desk.backend->scans()->takePhotos({QUrl::fromLocalFile(video)}), QList<QUrl>{});
        QTRY_VERIFY(!desk.backend->scans()->busy());
        QTRY_COMPARE(desk.backend->message(), u"AI is turned off in the settings."_s);
        QCOMPARE(Scans::all(*desk.backend->library()).size(), 0);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // Each finding that waits is listed beside its piece of the photo, with
    // what was read and why it waits, named so for a screen reader. One is
    // dismissed; the other is corrected by the keyboard alone, by the title
    // of a book the library has, which gains a paper copy.
    void theReviewListShowsEachFindingBesideItsPiece() {
        Desk desk("en", QByteArray(), false);
        const qint64 book = entry(desk, u"Physics"_s);
        const QList<qint64> findings = scanned(desk);
        QCOMPARE(findings.size(), 2);
        desk.backend->reload();
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.quicken();
        QVERIFY(reviewByKey(desk));
        QVERIFY(desk.pictured());

        QCOMPARE(textIn(desk, u"scanFinding-0"_s, u"findingRead"_s), u"Barcode: ISBN 9780306406157"_s);
        QCOMPARE(textIn(desk, u"scanFinding-0"_s, u"findingWhy"_s),
                 u"No catalog knows it. Type its ISBN or its title, or add the title as you typed it."_s);
        QCOMPARE(textIn(desk, u"scanFinding-1"_s, u"findingRead"_s), u"Barcode: ISBN 9780141439518"_s);
        QCOMPARE(textIn(desk, u"scanFinding-1"_s, u"findingWhy"_s),
                 u"No catalog could be asked. Are the metadata plugins on, and is there a network?"_s);
        // Each beside its own piece of the photo: the red block, and the blue one.
        QVERIFY(reddish(shownAt(desk, inside(desk, u"scanFinding-0"_s, u"findingPiece"_s))));
        QVERIFY(bluish(shownAt(desk, inside(desk, u"scanFinding-1"_s, u"findingPiece"_s))));
        QCOMPARE(spoken(desk.item(u"scanFinding-0"_s)),
                 u"Barcode: ISBN 9780306406157, No catalog knows it. Type its ISBN or its title, or add the title as you typed it."_s);
        QCOMPARE(spoken(inside(desk, u"scanFinding-1"_s, u"findingDismiss"_s)), u"Dismiss Barcode: ISBN 9780141439518"_s);

        press(inside(desk, u"scanFinding-1"_s, u"findingDismiss"_s));
        QTRY_VERIFY(!desk.find("scanFinding-1"));
        QCOMPARE(Scans::finding(*desk.backend->library(), findings.at(1))->state, Finding::State::Dismissed);
        QCOMPARE(desk.find("scanReviewSaid")->property("text").toString(), u"Dismissed."_s);

        // The keyboard reaches the field, and Return adds what was typed.
        QObject *const typed = inside(desk, u"scanFinding-0"_s, u"findingTyped"_s);
        for (int tab = 0; tab < 8 && !typed->property("activeFocus").toBool(); ++tab)
            QTest::keyClick(desk.window, Qt::Key_Tab);
        QVERIFY(typed->property("activeFocus").toBool());
        for (const char letter : std::string_view("Physics"))
            QTest::keyClick(desk.window, letter);
        QTest::keyClick(desk.window, Qt::Key_Return);
        QTRY_VERIFY(!desk.find("scanFinding-0"));
        QTRY_VERIFY(!desk.backend->scans()->busy());
        QTRY_COMPARE(desk.find("scanReviewSaid")->property("text").toString(), u"Added a paper copy of “Physics”."_s);
        const auto added = Scans::finding(*desk.backend->library(), findings.at(0));
        QCOMPARE(added->state, Finding::State::Added);
        QCOMPARE(PaperCopies::of(*desk.backend->library(), book).size(), 1);
        QCOMPARE(PaperCopies::of(*desk.backend->library(), book).first().id, added->copy);
        QVERIFY(desk.find("scanReview")->property("opened").toBool());
        QVERIFY(!Scans::scan(*desk.backend->library(), added->scan)->open());
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // A book whose copy stands elsewhere waits as moved, or a second copy
    // (#399): the row says which copy stands where, and its two answers, named
    // for a screen reader, move that copy to the photo's spot or add another there.
    void aCopyThatStandsElsewhereIsAnsweredMovedOrSecond() {
        Desk desk("en", QByteArray(), false);
        Library &library = *desk.backend->library();
        const auto attic = Spots::add(library, u"Attic"_s);
        const auto study = Spots::add(library, u"Study"_s);
        QVERIFY(attic && study);
        QList<PaperCopy> elsewhere;
        for (const QString &title : {u"Physics"_s, u"Optics"_s}) {
            const auto copy = PaperCopies::add(library, entry(desk, title), std::nullopt,
                                               {.isbn = {}, .edition = {}, .year = 0, .publisher = {}, .note = {}, .spot = attic->id});
            QVERIFY(copy);
            elsewhere << *copy;
        }
        auto photo = ScanPhoto::admit(photoFile(desk));
        QVERIFY(photo);
        const std::array photos{std::move(*photo)};
        const auto scan = Scans::start(library, photos, {study->id});
        QVERIFY(scan);
        QList<qint64> findings;
        for (qsizetype at = 0; at < elsewhere.size(); ++at) {
            const auto finding = Scans::record(library, {.id = 0,
                                                         .scan = scan->id,
                                                         .photo = scan->photos.first().id,
                                                         .area = areaOf(at == 0 ? redAt : blueAt),
                                                         .read = Scans::BarcodeRead{.isbn = u"9780306406157"_s},
                                                         .state = Finding::State::Waiting,
                                                         .copy = elsewhere.at(at).id,
                                                         .why = Finding::Why::Moved,
                                                         .same = 0});
            QVERIFY(finding);
            findings << finding->id;
        }
        desk.backend->reload();
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.quicken();
        QVERIFY(reviewByKey(desk));

        QCOMPARE(textIn(desk, u"scanFinding-0"_s, u"findingWhy"_s),
                 u"Your copy of “Physics” stands in Attic. Did it move here, to Study, or is this a second copy?"_s);
        QCOMPARE(spoken(inside(desk, u"scanFinding-0"_s, u"findingMoved"_s)), u"It moved here: Barcode: ISBN 9780306406157"_s);
        QCOMPARE(spoken(inside(desk, u"scanFinding-1"_s, u"findingSecond"_s)), u"A second copy: Barcode: ISBN 9780306406157"_s);

        press(inside(desk, u"scanFinding-0"_s, u"findingMoved"_s));
        QTRY_COMPARE(desk.find("scanReviewSaid")->property("text").toString(), u"“Physics” stands in Study from now on."_s);
        QCOMPARE(PaperCopies::copy(library, elsewhere.at(0).id)->details.spot, study->id);
        QCOMPARE(Scans::finding(library, findings.at(0))->state, Finding::State::Seen);

        QTRY_COMPARE(textIn(desk, u"scanFinding-0"_s, u"findingRead"_s), u"Barcode: ISBN 9780306406157"_s);
        press(inside(desk, u"scanFinding-0"_s, u"findingSecond"_s));
        QTRY_COMPARE(desk.find("scanReviewSaid")->property("text").toString(), u"Added a paper copy of “Optics”."_s);
        QCOMPARE(PaperCopies::of(library, elsewhere.at(1).book).size(), 2);
        QCOMPARE(PaperCopies::copy(library, elsewhere.at(1).id)->details.spot, attic->id);
        QCOMPARE(Scans::finding(library, findings.at(1))->state, Finding::State::Added);
        QTRY_VERIFY(!desk.find("scanFinding-0"));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // A copy a scan made has "Show Me Where" in the book's details: the
    // photo, dimmed but for the place the copy was seen, which is lit and
    // ringed. A copy no scan made has none.
    void showMeWhereLightsTheCopyInItsPhoto() {
        Desk desk("en", QByteArray(), false);
        const qint64 book = entry(desk, u"Physics"_s);
        const QList<qint64> findings = scanned(desk);
        Library &library = *desk.backend->library();
        const auto copy = PaperCopies::add(library, book);
        QVERIFY(copy && Scans::added(library, findings.at(0), copy->id));
        const qint64 other = entry(desk, u"Optics"_s);
        QVERIFY(PaperCopies::add(library, other));
        desk.backend->reload();
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.quicken();

        QVERIFY(select(desk, other));
        QTRY_VERIFY(inside(desk, u"copyRow-0"_s, u"copyName"_s) != nullptr);
        QVERIFY(!inside(desk, u"copyRow-0"_s, u"copyWhere"_s)->isVisible());

        QVERIFY(select(desk, book));
        QTRY_VERIFY(inside(desk, u"copyRow-0"_s, u"copyWhere"_s) && inside(desk, u"copyRow-0"_s, u"copyWhere"_s)->isVisible());
        QQuickItem *const where = inside(desk, u"copyRow-0"_s, u"copyWhere"_s);
        QCOMPARE(spoken(where), u"Show where the paper copy Copy 1 was seen"_s);
        press(where);
        QVERIFY(desk.waitForPopup());
        QVERIFY(desk.find("scanWhere")->property("opened").toBool());
        QVERIFY(desk.pictured());
        QCOMPARE(desk.find("scanWhereHeading")->property("text").toString(), u"Where Copy 1 was seen"_s);
        QCOMPARE(desk.find("scanWhereRead")->property("text").toString(), u"Barcode: ISBN 9780306406157"_s);
        QCOMPARE(spoken(desk.item(u"scanWhereFrame"_s)), u"The photo it was seen in, with Barcode: ISBN 9780306406157 lit"_s);

        // The ring is around the red block, which is shown as it is; the rest of the photo is dimmed.
        QQuickItem *const photo = desk.item(u"scanWherePhoto"_s);
        QQuickItem *const lit = desk.item(u"scanWhereLit"_s);
        const qreal scale = photo->property("paintedWidth").toReal() / 800;
        const QPointF corner((photo->width() - photo->property("paintedWidth").toReal()) / 2,
                             (photo->height() - photo->property("paintedHeight").toReal()) / 2);
        const QRectF ring = lit->mapRectToItem(photo, QRectF(0, 0, lit->width(), lit->height()));
        QVERIFY2(qAbs(ring.center().x() - (corner.x() + redAt.center().x() * scale)) < 3, qPrintable(QString::number(ring.center().x())));
        QVERIFY2(qAbs(ring.center().y() - (corner.y() + redAt.center().y() * scale)) < 3, qPrintable(QString::number(ring.center().y())));
        QVERIFY(reddish(shownAt(desk, desk.item(u"scanWhereLitPiece"_s))));
        const QColor dimmed = shownAt(desk, photo, corner + QPointF(20 * scale, 20 * scale));
        QVERIFY2(dimmed.lightness() < 150, qPrintable(dimmed.name()));
        QVERIFY(!bluish(shownAt(desk, photo, corner + QPointF(blueAt.center()) * scale)));

        press(desk.find("scanWhereClose"));
        QTRY_VERIFY(desk.popups().isEmpty());
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // The review list with long words, and the photo with a copy lit, and the
    // details with "Show Me Where", at every size, in German and right to
    // left: nothing cut off, nothing over anything else.
    // A spine that waits is listed with what was read off it and why it
    // waits, in the window's words (#385). Photos picked to be read for their
    // spines go to a model only where one may see them: with the AI off here,
    // the scan is refused with why, and nothing is written.
    void aSpineWaitsInItsOwnWordsAndIsReadOnlyWhereAModelMay() {
        Desk desk("en", QByteArray(), false);
        QVERIFY(spinesScanned(desk));
        desk.backend->reload();
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.quicken();
        QVERIFY(reviewByKey(desk));
        QCOMPARE(textIn(desk, u"scanFinding-0"_s, u"findingRead"_s), u"Spine: nothing could be read"_s);
        QCOMPARE(textIn(desk, u"scanFinding-0"_s, u"findingWhy"_s),
                 u"No title could be read on this spine. Type its title, or dismiss it."_s);
        QCOMPARE(textIn(desk, u"scanFinding-1"_s, u"findingRead"_s), u"Spine: “The Left Hand of…” by Ursula K. Le Guin"_s);
        QCOMPARE(textIn(desk, u"scanFinding-1"_s, u"findingWhy"_s),
                 u"Only part of the title could be read. Type the whole title, or dismiss it."_s);
        QVERIFY(reddish(shownAt(desk, inside(desk, u"scanFinding-0"_s, u"findingPiece"_s))));

        desk.settings->setAiProvider(u"off"_s);
        const qsizetype before = Scans::all(*desk.backend->library()).size();
        desk.backend->scans()->scan({QUrl::fromLocalFile(photoFile(desk))}, true);
        QTRY_VERIFY(!desk.backend->scans()->busy());
        QTRY_COMPARE(desk.backend->message(), u"AI is turned off in the settings."_s);
        QCOMPARE(Scans::all(*desk.backend->library()).size(), before);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // Closed with Escape, the review list gives the keyboard back to the shelf
    // (#446) once its closing has ended, as every dialog does: the shelf's keys
    // move the selection and read the book, as before it was opened. Closed at
    // once too, before it has finished growing into place.
    void escapeGivesTheShelfItsKeysBack() {
        Desk desk("en", QByteArray(), false);
        for (const QString &title : {u"Alpha"_s, u"Beta"_s}) {
            const QString file = desk.dir.filePath(title + u".epub"_s);
            QVERIFY(Fixtures::epub(file, title));
            QVERIFY(desk.backend->library()->add(file).id > 0);
        }
        desk.backend->reload();
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        const auto selected = [&] { return desk.find("library")->property("selectedId").toLongLong(); };
        QTRY_VERIFY(selected() > 0);
        const qint64 first = selected();

        QVERIFY(reviewByKey(desk));
        QTest::keyClick(desk.window, Qt::Key_Escape);
        QTRY_VERIFY(desk.popups().isEmpty());
        QTRY_VERIFY(desk.find("shelfLoader")->property("item").value<QQuickItem *>()->hasActiveFocus());
        QTest::keyClick(desk.window, Qt::Key_Right);
        QTRY_VERIFY(selected() != first);

        QTest::keyClick(desk.window, Qt::Key_Z);
        QTest::keyClick(desk.window, Qt::Key_Escape);
        QTRY_VERIFY(desk.popups().isEmpty());
        QTest::keyClick(desk.window, Qt::Key_Space);
        QTRY_VERIFY(desk.reader->isOpen());
        QCOMPARE(desk.reader->bookId(), selected());
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // A key pressed straight after Escape, while the dialog would still be
    // fading out, is not lost (#448): the dialog is gone at once, and the
    // shelf has the keyboard and its keys, as win.keys says.
    void aKeyStraightAfterEscapeIsNotLost() {
        Desk desk("en", QByteArray(), false);
        for (const QString &title : {u"Alpha"_s, u"Beta"_s}) {
            const QString file = desk.dir.filePath(title + u".epub"_s);
            QVERIFY(Fixtures::epub(file, title));
            QVERIFY(desk.backend->library()->add(file).id > 0);
        }
        desk.backend->reload();
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        const auto selected = [&] { return desk.find("library")->property("selectedId").toLongLong(); };
        QTRY_VERIFY(selected() > 0);
        const qint64 first = selected();

        QVERIFY(reviewByKey(desk));
        QTest::keyClick(desk.window, Qt::Key_Escape);
        QVERIFY(desk.window->property("keys").toBool());
        QTest::keyClick(desk.window, Qt::Key_Right);
        QTRY_VERIFY(selected() != first);

        QVERIFY(reviewByKey(desk));
        QTest::keyClick(desk.window, Qt::Key_Escape);
        QTest::keyClick(desk.window, Qt::Key_Space);
        QTRY_VERIFY(desk.reader->isOpen());
        QCOMPARE(desk.reader->bookId(), selected());
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void atEverySizeInGermanAndRightToLeft() {
        QStringList found;
        for (const QByteArray &language : {QByteArray("de"), QByteArray("ar")}) {
            Desk desk(language, language == "ar" ? lightTheme : QByteArray(), false);
            const qint64 book = entry(desk, u"Physics for Scientists and Engineers with Modern Physics"_s);
            Library &library = *desk.backend->library();
            const auto shelf = Spots::add(library, u"The big study upstairs > The left glass cabinet by the window > Second row"_s);
            const auto attic = Spots::add(library, u"A box of grandfather's letters and postcards in the attic"_s);
            QVERIFY(shelf && attic);
            const QList<qint64> findings = scanned(desk, {shelf->id});
            // A third that waits as moved, or a second copy, of a book whose copy is in the attic.
            const auto away = PaperCopies::add(library, entry(desk, u"The Unabridged and Thoroughly Annotated Chronicle"_s), std::nullopt,
                                               {.isbn = {}, .edition = {}, .year = 0, .publisher = {}, .note = {}, .spot = attic->id});
            QVERIFY(away);
            QVERIFY(Scans::record(library, {.id = 0,
                                            .scan = Scans::all(library).first().id,
                                            .photo = Scans::all(library).first().photos.first().id,
                                            .area = areaOf(redAt),
                                            .read = Scans::BarcodeRead{.isbn = u"9780306406157"_s},
                                            .state = Finding::State::Waiting,
                                            .copy = away->id,
                                            .why = Finding::Why::Moved,
                                            .same = 0}));
            const auto copy = PaperCopies::add(library, book, std::nullopt,
                                               {.isbn = {},
                                                .edition = {},
                                                .year = 0,
                                                .publisher = {},
                                                .note = u"grandfather's, with his notes in the margins"_s,
                                                .spot = {}});
            QVERIFY(copy && Scans::added(library, findings.at(1), copy->id));
            desk.backend->reload();
            QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
            desk.quicken();
            if (desk.window->minimumWidth() > 420 || desk.window->minimumHeight() > 360)
                desk.window->setMinimumSize(QSize(420, 360));
            const auto look = [&](const QString &state) {
                QVERIFY(desk.pictured());
                Survey survey{desk.window, desk.touch, {}};
                survey.walk();
                for (const QString &problem : std::as_const(survey.problems))
                    found << u"%1 %2x%3 %4: %5"_s.arg(QString::fromLatin1(language))
                                 .arg(desk.window->width())
                                 .arg(desk.window->height())
                                 .arg(state, problem);
                desk.shot(
                    u"scan-%1-%2-%3x%4"_s.arg(QString::fromLatin1(language), state).arg(desk.window->width()).arg(desk.window->height()));
            };
            QVERIFY(reviewByKey(desk));
            inside(desk, u"scanFinding-0"_s, u"findingTyped"_s)->setProperty("text", u"The Unabridged Chronicle"_s);
            for (const QSize &size : dialogSizes()) {
                QVERIFY(desk.resize(size));
                look(u"review"_s);
            }
            press(desk.find("scanReviewClose"));
            QTRY_VERIFY(desk.popups().isEmpty());

            QVERIFY(select(desk, book));
            QTRY_VERIFY(inside(desk, u"copyRow-0"_s, u"copyWhere"_s) && inside(desk, u"copyRow-0"_s, u"copyWhere"_s)->isVisible());
            for (const QSize &size : sizes()) {
                QVERIFY(desk.resize(size));
                look(u"details"_s);
            }
            press(inside(desk, u"copyRow-0"_s, u"copyWhere"_s));
            QVERIFY(desk.waitForPopup());
            for (const QSize &size : dialogSizes()) {
                QVERIFY(desk.resize(size));
                look(u"where"_s);
            }
            QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
        }
        QVERIFY2(found.isEmpty(), qPrintable(found.mid(0, 30).join(u'\n')));
    }
};

QTEST_MAIN(ScanViewTests)
#include "scanview_tests.moc"
