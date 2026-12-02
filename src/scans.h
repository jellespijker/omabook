#pragma once

#include <QJsonObject>
#include <QList>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QStringList>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <span>
#include <variant>

#include "failure.h"
#include "scanphoto.h"

class Library;

// Scans and their findings (GLOSSARY; #382): a scan is one batch of photos
// read for books, kept with its photos, as they were let in (ScanPhoto), and
// with a finding for each barcode a reader saw in them.
//
// This computer's own for now: a scan is not in the change log, and its
// photos, files under the library's folder, go nowhere (#401).
namespace Scans {

// What was read off a barcode: a book's ISBN, as 13 digits.
struct BarcodeRead {
    QString isbn;

    bool operator==(const BarcodeRead &) const = default;
};
// What a reader read at one place: a closed set, one kind for each kind of
// reader (a spine's title and author are the next, #385).
using Read = std::variant<BarcodeRead>;
// "barcode": the kind's name where a finding is kept and shown.
[[nodiscard]] QString kindOf(const Read &read);
// {"isbn"}: what was read, as it is kept and shown.
[[nodiscard]] QJsonObject readJson(const Read &read);

// One thing a reader saw in a photo.
struct Reading {
    // Where in the photo, measured across and down in the photo's width (as a
    // PageRegion's area is in its page's), so it is the same place of the
    // photo at any size.
    QRectF area;
    Read read;

    bool operator==(const Reading &) const = default;
};

// A reader: what it sees in a photo, or why it could not look. A scan is
// handed its reader and does not know which one it was given.
using Reader = std::function<std::expected<QList<Reading>, Failure>(const ScanPhoto &photo)>;

// A photo a scan keeps.
struct Photo {
    qint64 id = 0;
    qint64 scan = 0;
    QString file; // where it is kept, as a JPEG file
    QSize size;   // in pixels

    [[nodiscard]] QJsonObject toJson() const;
};

// One barcode a scan saw, and what became of it.
struct Finding {
    // Added: it made a paper copy. Waiting: for the person to say what it is.
    // Dismissed: the person said it is nothing to add (#398).
    enum class State : std::uint8_t { Added, Waiting, Dismissed };
    // Why one waits: no catalog knows what was read (Unknown), or none could be asked (NotLookedUp).
    enum class Why : std::uint8_t { None, Unknown, NotLookedUp };

    qint64 id = 0; // its number in this library, which no other finding is ever given
    qint64 scan = 0;
    qint64 photo = 0; // the scan's photo it was seen in
    QRectF area;      // where in that photo (Reading::area)
    Read read;        // what was read; a paper copy has no place for its ISBN yet (#395), so this is where it is
    State state = State::Waiting;
    qint64 copy = 0; // the paper copy it made, when added; the number stays when the copy is removed
    Why why = Why::None;

    // {"id", "scan", "photo", "region": {"x", "y", "width", "height"}, "kind", "read", "state"},
    // with "copy" when added and "why" when waiting.
    [[nodiscard]] QJsonObject toJson() const;
};

struct Scan {
    qint64 id = 0;      // its number in this library, which no other scan is ever given
    qint64 started = 0; // seconds since the epoch
    QList<Photo> photos;
    QList<Finding> findings; // in the order they were seen

    // A scan is open for as long as one of its findings waits.
    [[nodiscard]] bool open() const;
    // {"id", "started", "open", "photos", "findings"}.
    [[nodiscard]] QJsonObject toJson() const;
};

// The library's step to the format that keeps them.
[[nodiscard]] QStringList step();

// Starts a scan of these photos, each kept under the library's folder, in the order given.
[[nodiscard]] std::expected<Scan, Failure> start(const Library &library, std::span<const ScanPhoto> photos);
// Records a finding of a scan (its scan, photo, area, what was read and what
// became of it), and answers it with its number.
[[nodiscard]] std::expected<Finding, Failure> record(const Library &library, Finding finding);

// Every scan with its photos and findings, the first started first.
[[nodiscard]] QList<Scan> all(const Library &library);
// The scan of that number, when there is one.
[[nodiscard]] std::optional<Scan> scan(const Library &library, qint64 id);

} // namespace Scans
