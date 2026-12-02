#include "barcodereader.h"

#include "barcodes.h"
#include "bookidentity.h"

std::expected<QList<Scans::Reading>, Failure> BarcodeReader::read(const ScanPhoto &photo) {
    QList<Scans::Reading> readings;
    // Across and down alike in the photo's width (Scans::Reading::area).
    const double width = photo.picture().width();
    for (const Barcodes::Ean13 &barcode : Barcodes::ean13(photo.picture())) {
        const auto isbn = BookIdentity::isbn13(barcode.digits);
        if (!isbn)
            continue;
        const QRectF area(barcode.area);
        readings.append({.area = QRectF(area.x() / width, area.y() / width, area.width() / width, area.height() / width),
                         .read = Scans::BarcodeRead{.isbn = *isbn}});
    }
    return readings;
}
