#pragma once

#include <QList>
#include <expected>

#include "failure.h"
#include "scans.h"

// The reader of barcodes (#382): one of the readers a scan can be handed
// (Scans::Reader). It sees the books' barcodes in a photo, on this computer
// and with no model: an EAN-13 barcode that is an ISBN (978 or 979 in front,
// its check digit right) is a reading, and any other barcode, a price
// sticker's or a jar of jam's, is nothing.
namespace BarcodeReader {

[[nodiscard]] std::expected<QList<Scans::Reading>, Failure> read(const ScanPhoto &photo);

} // namespace BarcodeReader
