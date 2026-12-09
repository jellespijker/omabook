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
// with a finding for each barcode a reader saw in them. A photo may show a
// spot, which the copies found in it stand in (#399). A finding that waits
// is settled by the person (#398): it made a paper copy after all, or it is
// dismissed; a scan is open for as long as one waits, and is kept after.
//
// A scan is one's own on every computer one has (#401): it and its findings
// are in the change log of the personal space, each by a global id
// (ChangeLogScans), and in no other space; its photos, files under the
// library's folder, go beside the log to those computers (ScanPhotoSync).
// Numbers here (a scan's, a finding's, a photo's, a finding's paper copy)
// are this computer's alone.
namespace Scans {

// What was read off a barcode: a book's ISBN, as 13 digits.
struct BarcodeRead {
    QString isbn;

    bool operator==(const BarcodeRead &) const = default;
};
// What was read off a spine (#385): the title and the author exactly as
// printed, each empty where none could be read, and whether only part of the
// title could be (hidden, worn, cut off at the photo's edge). The reading is
// trusted, not a catalog (#369, #370): a title read whole is the book's.
struct SpineRead {
    QString title;
    QString author;
    bool partly = false;
    // Whether the new book it made was given a catalog's description, cover
    // and language too, the one work a catalog knows by both the title and the
    // author read; else it was added as read.
    bool catalog = false;

    bool operator==(const SpineRead &) const = default;
};
// What a reader read at one place: a closed set, one kind for each kind of reader.
using Read = std::variant<BarcodeRead, SpineRead>;
// "barcode" or "spine": the kind's name where a finding is kept and shown.
[[nodiscard]] QString kindOf(const Read &read);
// What was read, as it is kept and shown: {"isbn"} of a barcode; {"title",
// "author"} of a spine, with "partly" when only part of its title was read
// and "catalog" when its book was given a catalog's details.
[[nodiscard]] QJsonObject readJson(const Read &read);
// The ISBN read, empty for a reading that carries none (a spine's).
[[nodiscard]] QString isbnOf(const Read &read);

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
    QString spot; // the spot it shows, by its id (Spot::id); empty for none said

    [[nodiscard]] QJsonObject toJson() const;
};

// One barcode or spine a scan saw, and what became of it.
struct Finding {
    // Added: it made a paper copy. Waiting: for the person to say what it is.
    // Dismissed: the person said it is nothing to add (#398). Seen: it is a
    // copy the library has, which stands in its photo's spot, now at least
    // (#399). Same: another photo of the spot saw it first (`same`), and it
    // is what that finding is.
    enum class State : std::uint8_t { Added, Waiting, Dismissed, Seen, Same };
    // Why one waits: no catalog knows what was read, or what the person typed
    // of it since (Unknown); none could be asked (NotLookedUp); the catalogs
    // know several books by what was typed (Several, #398); or the book's
    // copies stand elsewhere, and it may be one of them that moved to the
    // photo's spot (`copy`), or a second copy (Moved, #399); no title could
    // be read off the spine (Unread), or only part of it (Partly, #385).
    enum class Why : std::uint8_t { None, Unknown, NotLookedUp, Several, Moved, Unread, Partly };

    qint64 id = 0; // its number in this library, which no other finding is ever given
    qint64 scan = 0;
    qint64 photo = 0; // the scan's photo it was seen in
    QRectF area;      // where in that photo (Reading::area)
    Read read;        // what was read; a paper copy has no place for its ISBN yet (#395), so this is where it is
    State state = State::Waiting;
    // The paper copy it made, when added; the one it is, when seen; the one
    // that may have moved, when it waits as moved. The number stays when the copy is removed.
    qint64 copy = 0;
    Why why = Why::None;
    qint64 same = 0; // the finding it is the same as, when it is

    // {"id", "scan", "photo", "region": {"x", "y", "width", "height"}, "kind", "read", "state"},
    // with "copy" when it has one, "why" when waiting and "same" when the same
    // as another, and of a spine that was added "added_as": "read" or "catalog".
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

// A book that came from a scan: one its findings made paper copies of, with
// those of the copies that are still there.
struct Came {
    qint64 book = 0;
    QList<qint64> copies; // in the order they were made

    bool operator==(const Came &) const = default;
};

// The library's step to the format that keeps them.
[[nodiscard]] QStringList step();

// Adds to a library of any format what keeps a photo's spot and the finding
// another is the same as (#399), where it is missing: columns, which need no
// format of their own, as a copy's spot needs none (ADR 0024).
void withSpots(const Library &library);

// Starts a scan of these photos, each kept under the library's folder, in the
// order given, each showing the spot at its place in `spots` (an id; empty, or
// none there, for none said).
[[nodiscard]] std::expected<Scan, Failure> start(const Library &library, std::span<const ScanPhoto> photos, const QStringList &spots = {});
// Records a finding of a scan (its scan, photo, area, what was read and what
// became of it), and answers it with its number.
[[nodiscard]] std::expected<Finding, Failure> record(const Library &library, Finding finding);

// Every scan with its photos and findings, the first started first.
[[nodiscard]] QList<Scan> all(const Library &library);
// The scan of that number, when there is one.
[[nodiscard]] std::optional<Scan> scan(const Library &library, qint64 id);
// The finding of that number, when there is one.
[[nodiscard]] std::optional<Finding> finding(const Library &library, qint64 id);
// The finding that made this paper copy, or the last that saw it, by the
// copy's number, when a scan's did: where to show it in the photo it was
// seen in (#400).
[[nodiscard]] std::optional<Finding> findingOf(const Library &library, qint64 copy);
// The photo of that number, when there is one.
[[nodiscard]] std::optional<Photo> photo(const Library &library, qint64 id);
// The book a finding's paper copy is of, by its number, while the copy is
// there, for one that is added or seen; else 0.
[[nodiscard]] qint64 bookOf(const Library &library, const Finding &finding);
// The books that came from a scan, in the order it first saw them: of an open
// scan so far, of a closed one for as long as it is kept.
[[nodiscard]] QList<Came> books(const Library &library, const Scan &scan);

// What becomes of a finding that waits (#398), each answered with the finding
// as it then is, and refused for a number that is no finding's (NoSuchFinding)
// and for a finding that does not wait (FindingNotWaiting): what was added or
// dismissed stays that. It made this paper copy after all;
[[nodiscard]] std::expected<Finding, Failure> added(const Library &library, qint64 finding, qint64 copy);
// it is this copy, which was there already (#399);
[[nodiscard]] std::expected<Finding, Failure> seen(const Library &library, qint64 finding, qint64 copy);
// it waits on, for this reason now, and as moved with the copy that may have;
[[nodiscard]] std::expected<Finding, Failure> waits(const Library &library, qint64 finding, Finding::Why why, qint64 copy = 0);
// or it is nothing to add.
[[nodiscard]] std::expected<Finding, Failure> dismiss(const Library &library, qint64 finding);
// Closes a scan: every finding of it that still waits is dismissed. The scan
// is kept, with its photos and findings. Refused for a number that is no
// scan's (NoSuchScan); a scan in which nothing waits is answered as it is.
[[nodiscard]] std::expected<Scan, Failure> close(const Library &library, qint64 scan);

// A scan as another computer says it, by what it is called everywhere: when
// it was started and the size and spot of each of its photos, in their order.
struct SaidPhoto {
    QSize size;
    QString spot;
};
struct SaidScan {
    QString id;
    qint64 started = 0;
    QList<SaidPhoto> photos;
};
// Takes one in when it isn't here: made, with a place kept for each photo,
// whose file comes once a sync brings it. Whether it was made. Nothing is
// said of it in the log: the log said it.
bool take(const Library &library, const SaidScan &said);
// A finding as another computer says it, by what it is called everywhere,
// of a scan here: its photo by its place in the scan, counted from 1, the
// rest as it is kept (Finding::toJson's names, the area as a page region's),
// the paper copy by its number here, 0 for none here, and so the finding it
// is the same as.
struct SaidFinding {
    QString id;
    qint64 scan = 0;
    int photo = 0;
    QString area, kind, read, state, why;
    qint64 copy = 0;
    qint64 same = 0;
};
// Takes one in: made here when it isn't, else what became of it as said.
// Whether that changed anything.
bool take(const Library &library, const SaidFinding &said);

} // namespace Scans
