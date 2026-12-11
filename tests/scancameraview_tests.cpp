// Books held up to the computer's camera, in the window (#388), with no
// camera: what the tools cannot show. Its key opens it; where there is no
// camera it says so; each book read is listed as it is read, from frames the
// test draws, handed in where the camera hands its frames; and closing it
// scans them, as one scan, says how that went and puts what waits to the
// person. Laid out at every size, in German and right to left.

#include <QCameraDevice>
#include <QQuickStyle>
#include <QtTest>
#include <functional>

#include "desk.h"
#include "ean13.h"
#include "failure.h"
#include "scancamera.h"
#include "scanpictures.h"
#include "scans.h"

using namespace Qt::StringLiterals;

namespace {

// A book a catalog knows, and one none knows.
const QString dispossessed = u"9780306406157"_s;
const QString unknown = u"9791090636071"_s;

[[nodiscard]] BookOps::LookUp scripted(const BookMeta &details) {
    BookOps::LookUp answer;
    if (details.isbn == dispossessed)
        answer.candidates << MetaCandidate::fromJson(
            QJsonObject{{"title", "The Dispossessed"}, {"authors", QJsonArray{"Ursula K. Le Guin"}}, {"isbn", dispossessed}}, "script");
    return answer;
}

// A frame of the camera with these books' barcodes held up in it.
[[nodiscard]] QImage frame(const QStringList &isbns) {
    QList<ScanPictures::Pasted> pasted;
    for (qsizetype at = 0; at < isbns.size(); ++at)
        pasted << ScanPictures::Pasted{.picture = Ean13::picture(isbns.at(at)), .at = QPoint(40, 30 + static_cast<int>(at) * 220)};
    return ScanPictures::photo({640, 480}, pasted);
}

// The dialog, opened by its key, with no camera, and the scan in it the tests hand frames to.
[[nodiscard]] ScanCamera *openedByKey(Desk &desk) {
    QTest::keyClick(desk.window, Qt::Key_M, Qt::ShiftModifier);
    if (!desk.waitForPopup() || !desk.find("scanCamera")->property("opened").toBool())
        return nullptr;
    auto *const reader = qobject_cast<ScanCamera *>(desk.find("scanCameraReader"));
    if (reader == nullptr)
        return nullptr;
    reader->setCameras([] { return QList<QCameraDevice>{}; });
    reader->setCatalogs(scripted);
    QMetaObject::invokeMethod(reader, "start");
    return reader;
}

// Shows the frame until the scan has looked at it: one that comes while another is looked at is passed over.
[[nodiscard]] bool shown(ScanCamera &reader, const QImage &picture, const std::function<bool()> &until) {
    return QTest::qWaitFor([&] {
        reader.see(picture);
        return until();
    });
}

[[nodiscard]] QString textOf(const Desk &desk, const char *name) {
    const QObject *const found = desk.find(QString::fromLatin1(name));
    return found ? found->property("text").toString() : QString();
}

void press(QObject *button) { QMetaObject::invokeMethod(button, "clicked"); }

} // namespace

class ScanCameraViewTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    // Where there is no camera, the dialog says so in the window's words,
    // and shows nothing of one; closing it scans nothing.
    void whereThereIsNoCameraItSaysSo() {
        Desk desk("en", QByteArray(), false);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        ScanCamera *const reader = openedByKey(desk);
        QVERIFY(reader);
        QCOMPARE(reader->running(), false);
        QCOMPARE(textOf(desk, "scanCameraSaid"), Failure(Failure::Code::NoCamera).text());
        QVERIFY(desk.shows("scanCameraSaid"));
        QVERIFY(!desk.shows("scanCameraView"));
        QCOMPARE(textOf(desk, "scanCameraCount"), u"No book read yet."_s);
        press(desk.find("scanCameraDone"));
        QTRY_VERIFY(desk.popups().isEmpty());
        QVERIFY(Scans::all(*desk.backend->library()).isEmpty());
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // Each book read is listed as it is read, once however long it is held
    // up; two in view at once are asked to come one at a time. Done scans
    // them as one scan: the book a catalog knows gets a paper copy, and the
    // one none knows waits in the review list, which is put to the person.
    void eachBookIsListedAsItIsReadAndScannedWhenDone() {
        Desk desk("en", QByteArray(), false);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        ScanCamera *const reader = openedByKey(desk);
        QVERIFY(reader);
        QVERIFY(shown(*reader, frame({dispossessed}), [&] { return reader->read().size() == 1; }));
        QTRY_COMPARE(textOf(desk, "scanCameraRead-0"), u"Barcode: ISBN 9780306406157"_s);
        QCOMPARE(textOf(desk, "scanCameraCount"), u"1 book read"_s);
        QVERIFY(shown(*reader, frame({dispossessed, unknown}), [&] { return !reader->said().isEmpty(); }));
        QTRY_COMPARE(textOf(desk, "scanCameraSaid"), u"Two books are in view. Hold up one at a time."_s);
        QVERIFY(shown(*reader, frame({unknown}), [&] { return reader->read().size() == 2; }));
        QTRY_COMPARE(textOf(desk, "scanCameraRead-1"), u"Barcode: ISBN 9791090636071"_s);
        QCOMPARE(textOf(desk, "scanCameraCount"), u"2 books read"_s);
        QVERIFY(!desk.shows("scanCameraSaid"));
        QVERIFY(Scans::all(*desk.backend->library()).isEmpty());

        press(desk.find("scanCameraDone"));
        QTRY_COMPARE(Scans::all(*desk.backend->library()).size(), 1);
        QTRY_VERIFY(!reader->busy());
        const Scans::Scan scan = Scans::all(*desk.backend->library()).first();
        QCOMPARE(scan.photos.size(), 2);
        QCOMPARE(scan.findings.size(), 2);
        QTRY_COMPARE(desk.backend->message(), u"1 paper copy added. 1 finding waits for you to say what it is."_s);
        QTRY_VERIFY(desk.find("scanReview") && desk.find("scanReview")->property("opened").toBool());
        // Opened again, it starts afresh.
        press(desk.find("scanReviewClose"));
        QTRY_VERIFY(desk.popups().isEmpty());
        QVERIFY(openedByKey(desk));
        QCOMPARE(textOf(desk, "scanCameraCount"), u"No book read yet."_s);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void atEverySizeInGermanAndRightToLeft() {
        QStringList found;
        for (const QByteArray &language : {QByteArray("de"), QByteArray("ar")}) {
            Desk desk(language, language == "ar" ? lightTheme : QByteArray(), false);
            QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
            desk.quicken();
            if (desk.window->minimumWidth() > 420 || desk.window->minimumHeight() > 360)
                desk.window->setMinimumSize(QSize(420, 360));
            ScanCamera *const reader = openedByKey(desk);
            QVERIFY(reader);
            QVERIFY(shown(*reader, frame({dispossessed}), [&] { return reader->read().size() == 1; }));
            QVERIFY(shown(*reader, frame({unknown}), [&] { return reader->read().size() == 2; }));
            for (const QSize &size : dialogSizes()) {
                QVERIFY(desk.resize(size));
                QVERIFY(desk.pictured());
                Survey survey{desk.window, desk.touch, {}};
                survey.walk();
                for (const QString &problem : std::as_const(survey.problems))
                    found << u"%1 %2x%3: %4"_s.arg(QString::fromLatin1(language)).arg(size.width()).arg(size.height()).arg(problem);
                desk.shot(u"scancamera-%1-%2x%3"_s.arg(QString::fromLatin1(language)).arg(size.width()).arg(size.height()));
            }
            QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
        }
        QVERIFY2(found.isEmpty(), qPrintable(found.mid(0, 30).join(u'\n')));
    }
};

QTEST_MAIN(ScanCameraViewTests)
#include "scancameraview_tests.moc"
