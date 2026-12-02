#pragma once

#include <QImage>
#include <QList>
#include <QRect>
#include <QString>

// The barcodes in a picture (#382), read by ZXing-cpp, which nothing but this
// module knows: whoever asks gets digits and where they stood, and no type of
// the library's. Only the kind printed on a book's back cover is looked for,
// EAN-13; what a barcode is the barcode of is not this module's to say (a
// scan tells an ISBN from a jar of jam's number).
namespace Barcodes {

struct Ean13 {
    QString digits; // all thirteen, the check digit last, which holds
    QRect area;     // where it stands in the picture, in pixels

    bool operator==(const Ean13 &) const = default;
};

// Every EAN-13 barcode in the picture, at any angle, from the top down and
// then from the left. One whose check digit does not hold was misread, or is
// no barcode, and is left out.
[[nodiscard]] QList<Ean13> ean13(const QImage &picture);

} // namespace Barcodes
