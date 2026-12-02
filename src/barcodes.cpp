#include "barcodes.h"

#include <ZXing/BarcodeFormat.h>
#include <ZXing/ImageView.h>
#include <ZXing/ReadBarcode.h>
#include <ZXing/ReaderOptions.h>
#include <algorithm>
#include <exception>
#include <tuple>

namespace {

// The upright rectangle around the four corners the library gives, which for
// a barcode lying at an angle are not those of one.
[[nodiscard]] QRect around(const ZXing::Position &corners) {
    const auto [left, right] =
        std::ranges::minmax({corners.topLeft().x, corners.topRight().x, corners.bottomRight().x, corners.bottomLeft().x});
    const auto [top, bottom] =
        std::ranges::minmax({corners.topLeft().y, corners.topRight().y, corners.bottomRight().y, corners.bottomLeft().y});
    return {QPoint(left, top), QPoint(right, bottom)};
}

// What the library reads in the picture's greys; nothing when it gives up on it.
[[nodiscard]] ZXing::Barcodes readIn(const QImage &grey) {
    // Rows of a QImage are padded to four bytes, so a row is longer than its pixels.
    const ZXing::ImageView view(grey.constBits(), grey.width(), grey.height(), ZXing::ImageFormat::Lum,
                                static_cast<int>(grey.bytesPerLine()));
    ZXing::ReaderOptions options;
    options.formats(ZXing::BarcodeFormats(ZXing::BarcodeFormat::EAN13));
    // The library says what it can't do by throwing; Omabook does not, so it ends here.
    try {
        return ZXing::ReadBarcodes(view, options);
    } catch (const std::exception &) {
        return {};
    }
}

} // namespace

QList<Barcodes::Ean13> Barcodes::ean13(const QImage &picture) {
    if (picture.isNull())
        return {};
    QList<Ean13> read;
    for (const ZXing::Barcode &barcode : readIn(picture.convertToFormat(QImage::Format_Grayscale8))) {
        const QString digits = QString::fromStdString(barcode.text());
        // Only what the library is sure of, and only the thirteen digits themselves.
        if (barcode.isValid() && barcode.format() == ZXing::BarcodeFormat::EAN13 && digits.size() == 13)
            read.append({.digits = digits, .area = around(barcode.position())});
    }
    std::ranges::sort(read, {}, [](const Ean13 &one) { return std::tuple(one.area.top(), one.area.left()); });
    return read;
}
