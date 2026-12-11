// A photo let in to a scan (#382): what is kept of it, and what a reader is
// given, says nothing of where it was taken or with which camera, and is no
// larger than a reader has a use for.

#include <QImageReader>
#include <QTemporaryDir>
#include <QtTest>

#include "fixtures.h"
#include "scanphoto.h"
#include "scanpictures.h"

using namespace Qt::StringLiterals;

class ScanPhotoTests : public QObject {
    Q_OBJECT

private slots:
    void aPhotoIsLetInWithoutWhatItsCameraWrote() {
        const QTemporaryDir dir;
        // A photo held on its side: wider than tall as the camera kept it, its left half dark.
        QImage taken(400, 300, QImage::Format_RGB32);
        taken.fill(Qt::white);
        QPainter(&taken).fillRect(0, 0, 200, 300, Qt::black);
        const QByteArray file = ScanPictures::withCameraDetails(taken);
        QVERIFY(Fixtures::write(dir.filePath("shelf.jpg"), file));
        // The file is one a reader of pictures takes the camera's details from, and they are in it.
        QVERIFY(ScanPictures::saysOfCamera(file));
        QCOMPARE(QImageReader(dir.filePath("shelf.jpg")).transformation(), QImageIOHandler::TransformationRotate90);

        const auto photo = ScanPhoto::admit(dir.filePath("shelf.jpg"));
        QVERIFY2(photo, qPrintable(Fixtures::whyNot(photo)));
        QVERIFY(photo->jpeg().startsWith("\xFF\xD8"));
        QVERIFY(!ScanPictures::saysOfCamera(photo->jpeg()));
        QVERIFY(!photo->jpeg().contains("GPS"));
        // It stands upright, as the camera said it was held: the dark half on top.
        QCOMPARE(photo->picture().size(), QSize(300, 400));
        QVERIFY(qGray(photo->picture().pixel(150, 100)) < 40);
        QVERIFY(qGray(photo->picture().pixel(150, 300)) > 215);
        // What is kept has that told to nobody, and no need to: read plainly it is the same picture.
        QImageReader kept;
        QBuffer buffer;
        buffer.setData(photo->jpeg());
        kept.setDevice(&buffer);
        QCOMPARE(kept.transformation(), QImageIOHandler::TransformationNone);
        QCOMPARE(kept.read(), photo->picture());
    }

    void whatAPictureSaysInWordsIsLeftBehindToo() {
        const QTemporaryDir dir;
        QImage scanned(200, 100, QImage::Format_ARGB32);
        scanned.fill(Qt::transparent);
        scanned.setText("Description", "Taken at 12 Canal Street");
        QVERIFY(scanned.save(dir.filePath("cover.png")));
        QVERIFY(QImage(dir.filePath("cover.png")).text("Description").contains("Canal Street"));

        const auto photo = ScanPhoto::admit(dir.filePath("cover.png"));
        QVERIFY2(photo, qPrintable(Fixtures::whyNot(photo)));
        QVERIFY(!photo->jpeg().contains("Canal Street"));
        QCOMPARE(photo->picture().textKeys(), QStringList{});
        // What shows through a picture is white paper, not black.
        QVERIFY(qGray(photo->picture().pixel(100, 50)) > 215);
    }

    void aPhotoLargerThanAReaderNeedsIsMadeSmaller_data() {
        QTest::addColumn<QSize>("taken");
        QTest::addColumn<QSize>("kept");
        QTest::newRow("wide") << QSize(6000, 3000) << QSize(4096, 2048);
        QTest::newRow("tall") << QSize(2500, 5000) << QSize(2048, 4096);
        QTest::newRow("as large as is kept") << QSize(4096, 1000) << QSize(4096, 1000);
        QTest::newRow("small") << QSize(640, 480) << QSize(640, 480);
    }
    void aPhotoLargerThanAReaderNeedsIsMadeSmaller() {
        QFETCH(QSize, taken);
        QFETCH(QSize, kept);
        const QTemporaryDir dir;
        QVERIFY(Fixtures::write(dir.filePath("large.jpg"), Fixtures::picture(taken.width(), taken.height(), Qt::darkGreen, "JPG")));
        const auto photo = ScanPhoto::admit(dir.filePath("large.jpg"));
        QVERIFY2(photo, qPrintable(Fixtures::whyNot(photo)));
        QCOMPARE(photo->picture().size(), kept);
        QCOMPARE(QImage::fromData(photo->jpeg()).size(), kept);
    }

    // A frame of the computer's camera comes as pixels, not as a file (#388),
    // and is let in the same way: no larger than is kept, written anew from
    // its pixels alone, what shows through it white. No picture is refused.
    void aFrameIsLetInAsAPhotoIs() {
        QImage frame(8192, 1024, QImage::Format_ARGB32);
        frame.fill(Qt::transparent);
        frame.setText("Description", "Taken at 12 Canal Street");
        const auto photo = ScanPhoto::admit(frame);
        QVERIFY2(photo, qPrintable(Fixtures::whyNot(photo)));
        QCOMPARE(photo->picture().size(), QSize(4096, 512));
        QVERIFY(photo->jpeg().startsWith("\xFF\xD8"));
        QVERIFY(!photo->jpeg().contains("Canal Street"));
        QCOMPARE(photo->picture().textKeys(), QStringList{});
        QCOMPARE(QImage::fromData(photo->jpeg(), "JPG"), photo->picture());
        QVERIFY(qGray(photo->picture().pixel(100, 50)) > 215);
        QVERIFY(!ScanPhoto::admit(QImage()));
    }

    void whatIsNoPictureIsRefused() {
        const QTemporaryDir dir;
        const auto missing = ScanPhoto::admit(dir.filePath("nowhere.jpg"));
        QVERIFY(!missing);
        QCOMPARE(missing.error().code(), Failure::Code::NoSuchFile);
        QVERIFY(Fixtures::write(dir.filePath("list.jpg"), "milk, eggs, a book"));
        const auto words = ScanPhoto::admit(dir.filePath("list.jpg"));
        QVERIFY(!words);
        QCOMPARE(words.error().code(), Failure::Code::FileUnreadable);
        // Which file it was is said.
        QVERIFY2(Fixtures::whyNot(words).contains("list.jpg"), qPrintable(Fixtures::whyNot(words)));
        const auto folder = ScanPhoto::admit(dir.path());
        QVERIFY(!folder);
        QCOMPARE(folder.error().code(), Failure::Code::NoSuchFile);
    }
};

QTEST_GUILESS_MAIN(ScanPhotoTests)
#include "scanphoto_tests.moc"
