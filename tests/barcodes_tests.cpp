// The barcodes read in a picture (#382): EAN-13 barcodes drawn by the tests
// themselves (ean13.h), a book's and another thing's, right and wrong, alone
// and several in one picture.

#include <QImage>
#include <QtTest>

#include "barcodes.h"
#include "ean13.h"
#include "scanpictures.h"

using namespace Qt::StringLiterals;
using ScanPictures::photo;

namespace {

// 978-0-306-40615-7 and 979-10-90636-07-1 are books; 4006381333931 is a pen.
const QString book = "9780306406157";
const QString frenchBook = "9791090636071";
const QString pen = "4006381333931";

[[nodiscard]] QStringList digitsOf(const QList<Barcodes::Ean13> &read) {
    QStringList digits;
    for (const Barcodes::Ean13 &one : read)
        digits << one.digits;
    return digits;
}

} // namespace

class BarcodesTests : public QObject {
    Q_OBJECT

private slots:
    void aBooksBarcodeIsReadWithWhereItStands() {
        const QImage barcode = Ean13::picture(book);
        const QPoint at(300, 200);
        const QList<Barcodes::Ean13> read = Barcodes::ean13(photo({1000, 700}, {{barcode, at}}));
        QCOMPARE(digitsOf(read), QStringList{book});
        // Where it stands is within the barcode as pasted, and most of its width.
        const QRect pasted(at, barcode.size());
        const QRect area = read.first().area;
        QVERIFY2(pasted.contains(area), qPrintable(u"%1,%2 %3x%4"_s.arg(area.x()).arg(area.y()).arg(area.width()).arg(area.height())));
        QVERIFY2(area.width() > barcode.width() * 3 / 4, qPrintable(QString::number(area.width())));
        QVERIFY(area.height() >= 1);
    }

    void aBarcodeWhoseCheckDigitIsWrongIsNotRead() {
        // The same book with its last digit one more: drawn as well as the right one.
        QCOMPARE(digitsOf(Barcodes::ean13(photo({1000, 700}, {{Ean13::picture("9780306406158"), {300, 200}}}))), QStringList{});
    }

    void aBarcodeOfAnotherThingIsReadAsItIs() {
        // Whether it is a book's is not the reader's to say.
        QCOMPARE(digitsOf(Barcodes::ean13(photo({1000, 700}, {{Ean13::picture(pen), {300, 200}}}))), QStringList{pen});
    }

    void aPictureWithoutABarcodeHasNone() {
        QCOMPARE(Barcodes::ean13(photo({1000, 700}, {})), QList<Barcodes::Ean13>{});
        QCOMPARE(Barcodes::ean13(QImage()), QList<Barcodes::Ean13>{});
    }

    void severalInOnePictureAreEachRead() {
        // Three back covers on a table: two straight, one lying on its side; the same book twice.
        const QImage onItsSide = Ean13::picture(frenchBook).transformed(QTransform().rotate(90));
        const QList<Barcodes::Ean13> read = Barcodes::ean13(photo({1600, 1200}, {{Ean13::picture(book), {100, 100}},
                                                                                 {Ean13::picture(pen), {900, 150}},
                                                                                 {onItsSide, {200, 500}},
                                                                                 {Ean13::picture(book, 4), {800, 800}}}));
        // From the top down.
        QCOMPARE(digitsOf(read), (QStringList{book, pen, frenchBook, book}));
        QVERIFY(read.at(0).area != read.at(3).area);
        // The one on its side stands taller than wide.
        QVERIFY(read.at(2).area.height() > read.at(2).area.width());
    }
};

QTEST_GUILESS_MAIN(BarcodesTests)
#include "barcodes_tests.moc"
