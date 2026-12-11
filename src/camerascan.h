#pragma once

#include <QImage>
#include <QString>
#include <QStringList>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include "failure.h"
#include "isbnlookup.h"
#include "scanphoto.h"
#include "scanpipeline.h"

class Library;

// A scan from the computer's camera (#388): books held up to it one by one,
// the barcode on the back toward it. It is a source of photos in front of the
// scan (ScanPipeline), and changes nothing of it: each frame is looked at as
// it comes, and only one that shows a book other than the one taken last is
// let in (ScanPhoto), as a photo given to a scan is, and kept. When the
// person is done, the frames let in are scanned as one scan, with the reader
// of barcodes, and no spot, as photos given to the window are. What brings
// the frames (the window's camera, ScanCamera; the tests' pictures) hands
// each to look(), one at a time.
class CameraScan {
public:
    // What a frame showed.
    enum class Seen : std::uint8_t {
        Nothing, // no book's barcode, or none that could still be read once the frame was let in
        Several, // more than one book's barcode: which is held up is not known, so none is taken
        Again,   // the book taken last, still held up or held up again: it is not taken twice
        Book,    // another book: the frame is let in, and the book taken
    };
    struct Look {
        Seen seen = Seen::Nothing;
        QString isbn; // the book's, 13 digits, when one was shown alone
    };

    // Looks at a frame for the barcode of a book (an ISBN; any other barcode
    // is passed over), and takes the frame when it shows one, alone, that is
    // not the book taken last: the same book over many frames is one book,
    // and another book is another, also a second copy of one taken before.
    [[nodiscard]] Look look(const QImage &frame);

    // The ISBN of each book taken, in the order they were held up.
    [[nodiscard]] const QStringList &read() const noexcept { return m_read; }
    // The frames let in, one for each book taken, in the same order.
    [[nodiscard]] std::span<const ScanPhoto> photos() const noexcept { return m_photos; }

    // The scan of the frames let in, written to the library, and how each
    // book that gained a copy is held, as the graph says it. Refused as the
    // scan is (ScanPipeline::run), with nothing written.
    [[nodiscard]] std::expected<ScanPipeline::Ran, Failure> scan(Library &library, const IsbnLookup::Catalogs &catalogs = {}) const;

private:
    std::vector<ScanPhoto> m_photos;
    QStringList m_read;
};
