// A scan from the computer's camera (#388), with no camera: the frames a
// camera would give are pictures the test draws, a book's barcode held up in
// some of them, handed to the scan where the window's camera hands it its
// frames. What the scan made is then asked of the tools of the real binary,
// as an agent would ask: the scan's photos and findings, and the books and
// paper copies the library has.

#include <QImage>
#include <QtTest>

#include "camerascan.h"
#include "ean13.h"
#include "library.h"
#include "mcpharness.h"
#include "metadatasource.h"
#include "scanpictures.h"

using McpHarness::Machine;
using McpHarness::Server;
using Seen = CameraScan::Seen;
using namespace Qt::StringLiterals;

namespace {

// Two books a catalog knows, and a pen.
const QString dispossessed = u"9780306406157"_s;
const QString lathe = u"9781416556961"_s;
const QString pen = u"4006381333931"_s;

// The catalogs, as the scan in this process is handed them: the two books, by their ISBN.
[[nodiscard]] BookOps::LookUp scripted(const BookMeta &details) {
    BookOps::LookUp answer;
    const auto candidate = [](const QString &title, const QString &isbn) {
        return MetaCandidate::fromJson(QJsonObject{{"title", title}, {"authors", QJsonArray{"Ursula K. Le Guin"}}, {"isbn", isbn}},
                                       "script");
    };
    if (details.isbn == dispossessed)
        answer.candidates << candidate(u"The Dispossessed"_s, dispossessed);
    if (details.isbn == lathe)
        answer.candidates << candidate(u"The Lathe of Heaven"_s, lathe);
    return answer;
}

// A frame of the camera, 640 by 480: the room behind, and the barcodes held
// up in it, each where it is said to be; an empty hand for none.
struct Held {
    QString isbn;
    QPoint at;
};
[[nodiscard]] QImage frame(const QList<Held> &held = {}) {
    QList<ScanPictures::Pasted> pasted;
    for (const Held &one : held)
        pasted << ScanPictures::Pasted{.picture = Ean13::picture(one.isbn), .at = one.at};
    return ScanPictures::photo({640, 480}, pasted);
}

// The frames of a book held up for a while: it never stands quite still.
[[nodiscard]] QList<QImage> heldUp(const QString &isbn, int frames) {
    QList<QImage> shown;
    for (int at = 0; at < frames; ++at)
        shown << frame({{isbn, QPoint(140 + (at % 3) * 6, 160 + (at % 2) * 4)}});
    return shown;
}

[[nodiscard]] QList<QImage> nothingFor(int frames) { return QList<QImage>(frames, frame()); }

// A camera scan on a machine of its own: frames are shown to it, and when
// they are done it makes its scan in the machine's library.
struct Session {
    Machine machine;
    CameraScan camera;

    // What each frame showed.
    QList<Seen> show(const QList<QImage> &frames) {
        QList<Seen> seen;
        for (const QImage &one : frames)
            seen << camera.look(one).seen;
        return seen;
    }
    // The scan's number, 0 when none was made.
    [[nodiscard]] qint64 scanned() const {
        Library library(machine.library);
        if (!library.open())
            return 0;
        const auto ran = camera.scan(library, scripted);
        return ran ? ran->scan.id : 0;
    }
};

// A scan's findings, as a tool answered them, each by the ISBN that was read, in their order.
[[nodiscard]] QStringList isbnsOf(const QJsonObject &scan) {
    QStringList isbns;
    for (const QJsonValue &finding : scan.value("findings").toArray())
        isbns << finding.toObject().value("read").toObject().value("isbn").toString();
    return isbns;
}

// The book with this title, as the tools list it, and the number of its paper copies.
[[nodiscard]] qsizetype copiesOf(Server &server, const QString &title) {
    for (const QJsonValue &book : server.data("books_search", {{"query", "title:\"" + title + "\""}}).value("books").toArray())
        if (book.toObject().value("title").toString() == title)
            return server.data("copies_list", {{"book", book.toObject().value("id")}}).value("copies").toArray().size();
    return 0;
}

} // namespace

class CameraScanTests : public QObject {
    Q_OBJECT

private slots:
    // One book held up: its barcode is read in the first frame it is
    // sharp in, that frame is let in, and the frames after it are the same
    // book still. The scan made of it has that one photo, as it was let in,
    // and one finding, which made a new book with a paper copy.
    void oneBookHeldUpIsOneFindingInOneScan() {
        Session session;
        QCOMPARE(session.show(nothingFor(2) + heldUp(dispossessed, 5) + nothingFor(2)),
                 (QList<Seen>{Seen::Nothing, Seen::Nothing, Seen::Book, Seen::Again, Seen::Again, Seen::Again, Seen::Again, Seen::Nothing,
                              Seen::Nothing}));
        QCOMPARE(session.camera.read(), QStringList{dispossessed});
        QCOMPARE(session.camera.photos().size(), 1U);
        const qint64 id = session.scanned();
        QVERIFY(id > 0);

        Server server(session.machine);
        const QJsonObject scan = server.data("scan_show", {{"scan", id}});
        QCOMPARE(isbnsOf(scan), QStringList{dispossessed});
        const QJsonObject finding = scan.value("findings").toArray().first().toObject();
        QCOMPARE(finding.value("kind").toString(), u"barcode"_s);
        QCOMPARE(finding.value("state").toString(), u"added"_s);
        QCOMPARE(scan.value("open").toBool(), false);
        // The frame is kept as a photo of the scan, at the camera's size, written anew as a JPEG.
        const QJsonArray photos = scan.value("photos").toArray();
        QCOMPARE(photos.size(), 1);
        QCOMPARE(photos.first().toObject().value("width").toInt(), 640);
        QFile kept(photos.first().toObject().value("file").toString());
        QVERIFY(kept.open(QIODevice::ReadOnly));
        QVERIFY(kept.readAll().startsWith("\xFF\xD8"));
        QCOMPARE(copiesOf(server, u"The Dispossessed"_s), 1);
        QCOMPARE(server.data("books_search").value("total").toInt(), 1);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // The same book over many frames, put down and held up again, a frame
    // or two blurred on the way: one copy, not one for every frame.
    void theSameBookOverManyFramesIsOneCopy() {
        Session session;
        const QList<Seen> seen = session.show(heldUp(dispossessed, 12) + nothingFor(3) + heldUp(dispossessed, 12));
        QCOMPARE(seen.count(Seen::Book), 1);
        QCOMPARE(seen.count(Seen::Again), 23);
        QCOMPARE(session.camera.read(), QStringList{dispossessed});
        const qint64 id = session.scanned();
        QVERIFY(id > 0);

        Server server(session.machine);
        QCOMPARE(isbnsOf(server.data("scan_show", {{"scan", id}})), QStringList{dispossessed});
        QCOMPARE(copiesOf(server, u"The Dispossessed"_s), 1);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // Two books, one after the other, are two findings in the one scan, with
    // a photo each. A book held up again after another is shown is another
    // copy of it: two of the same book on the table are two copies, as in a
    // photo of them.
    void twoBooksOneAfterTheOtherAreTwoFindingsInOneScan() {
        Session session;
        const QList<Seen> seen = session.show(heldUp(dispossessed, 4) + nothingFor(1) + heldUp(lathe, 4) + heldUp(dispossessed, 4));
        QCOMPARE(seen.count(Seen::Book), 3);
        QCOMPARE(session.camera.read(), (QStringList{dispossessed, lathe, dispossessed}));
        QCOMPARE(session.camera.photos().size(), 3U);
        const qint64 id = session.scanned();
        QVERIFY(id > 0);

        Server server(session.machine);
        const QJsonObject scan = server.data("scan_show", {{"scan", id}});
        QCOMPARE(isbnsOf(scan), (QStringList{dispossessed, lathe, dispossessed}));
        QCOMPARE(scan.value("photos").toArray().size(), 3);
        QCOMPARE(server.data("scans_list").value("scans").toArray().size(), 1);
        QCOMPARE(copiesOf(server, u"The Dispossessed"_s), 2);
        QCOMPARE(copiesOf(server, u"The Lathe of Heaven"_s), 1);
        QCOMPARE(server.data("books_search").value("total").toInt(), 2);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // A barcode that is not a book's, a pen's, is passed over, alone and
    // beside a book's (a price sticker on its back cover): only the book is
    // taken, and the scan has nothing of the pen.
    void aBarcodeThatIsNoBooksIsPassedOver() {
        Session session;
        QCOMPARE(session.show({frame({{pen, {150, 150}}}), frame({{pen, {160, 150}}})}), (QList<Seen>{Seen::Nothing, Seen::Nothing}));
        QVERIFY(session.camera.photos().empty());
        QCOMPARE(session.show({frame({{lathe, {20, 40}}, {pen, {20, 300}}})}), QList<Seen>{Seen::Book});
        QCOMPARE(session.camera.read(), QStringList{lathe});
        const qint64 id = session.scanned();
        QVERIFY(id > 0);

        Server server(session.machine);
        QCOMPARE(isbnsOf(server.data("scan_show", {{"scan", id}})), QStringList{lathe});
        QCOMPARE(server.data("books_search").value("total").toInt(), 1);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // Two books' barcodes in one frame: which one is held up is not known,
    // so neither is taken until one is shown alone.
    void twoBooksInOneFrameAreTakenOnlyOneByOne() {
        Session session;
        const QImage both = frame({{dispossessed, {20, 40}}, {lathe, {20, 300}}});
        QCOMPARE(session.show({both, both}), (QList<Seen>{Seen::Several, Seen::Several}));
        QVERIFY(session.camera.photos().empty());
        QCOMPARE(session.show(heldUp(lathe, 1)), QList<Seen>{Seen::Book});
        QCOMPARE(session.camera.read(), QStringList{lathe});
        QCOMPARE(session.camera.photos().size(), 1U);
    }
};

QTEST_MAIN(CameraScanTests)
#include "camerascan_tests.moc"
