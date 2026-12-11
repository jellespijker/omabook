#include "camerascan.h"

#include <QSet>
#include <algorithm>
#include <utility>

#include "barcodereader.h"
#include "barcodes.h"
#include "bookidentity.h"
#include "graph.h"
#include "scans.h"

namespace {

// The ISBNs of the books' barcodes in a frame, each once: a barcode that is
// not a book's (a price sticker's) is passed over, as the reader passes it over.
[[nodiscard]] QSet<QString> booksIn(const QImage &frame) {
    QSet<QString> isbns;
    for (const Barcodes::Ean13 &barcode : Barcodes::ean13(frame))
        if (const auto isbn = BookIdentity::isbn13(barcode.digits))
            isbns.insert(*isbn);
    return isbns;
}

// Whether the reader of barcodes reads this book, and no other, in the frame as it was let in.
[[nodiscard]] bool readsOnly(const ScanPhoto &photo, const QString &isbn) {
    const auto readings = BarcodeReader::read(photo);
    return readings && !readings->isEmpty()
           && std::ranges::all_of(*readings, [&isbn](const Scans::Reading &reading) { return Scans::isbnOf(reading.read) == isbn; });
}

} // namespace

CameraScan::Look CameraScan::look(const QImage &frame) {
    const QSet<QString> books = booksIn(frame);
    if (books.isEmpty())
        return {};
    if (books.size() > 1)
        return {.seen = Seen::Several, .isbn = {}};
    const QString isbn = *books.cbegin();
    if (!m_read.isEmpty() && m_read.last() == isbn)
        return {.seen = Seen::Again, .isbn = isbn};
    // Only the frame let in is kept and read by the scan: it is taken only
    // when the scan will read in it what was read here.
    auto photo = ScanPhoto::admit(frame);
    if (!photo || !readsOnly(*photo, isbn))
        return {};
    m_photos.push_back(std::move(*photo));
    m_read << isbn;
    return {.seen = Seen::Book, .isbn = isbn};
}

std::expected<ScanPipeline::Ran, Failure> CameraScan::scan(Library &library, const IsbnLookup::Catalogs &catalogs) const {
    auto ran = ScanPipeline::run(library, m_photos, BarcodeReader::read, catalogs);
    if (!ran)
        return ran;
    for (const Scans::Came &came : Scans::books(library, ran->scan))
        Graph(library).bookNode(came.book);
    return ran;
}
