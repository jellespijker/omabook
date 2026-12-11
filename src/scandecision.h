#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <expected>
#include <variant>

#include "bookmeta.h"
#include "scans.h"

// What becomes of what a scan read (#382, #399): the rules, as one function of
// what was read, what was found out about it and the copies the library has,
// which asks no model, no catalog and no library and writes nothing. The scan
// (ScanPipeline) finds out, asks here, and then does what is said; so does a
// finding corrected by the person (ScanSettling, #398), for which the rules
// also say when a catalog's answer to a title is sure (agreeing).
namespace ScanDecision {

// What a lookup that is sure says of a reading.
struct Known {
    qint64 book = 0; // the library's own book of it, 0 when it has none
    // Which book it is, among books the library has not: two readings with
    // the same are of one book (the same ISBN read twice, say).
    QString work;
};

// One reading and what was found out about it: what it is, or why that is not known.
struct Seen {
    Scans::Reading reading;
    std::expected<Known, Scans::Finding::Why> looked;
    qsizetype photo = 0; // the photo it was seen in, by its place among the scan's
};

// A paper copy the library has, as the rules are told of it.
struct Standing {
    qint64 copy = 0;
    qint64 book = 0;
    QString isbn; // the copy's own, empty when it has none
    QString spot; // where it stands (SpotTree::standing), empty for nowhere said
};

// What the rules are asked of: what a scan saw, the spot each of its photos
// shows (by the photo's place; empty for a photo of no spot said), the
// library's copies, and the take each photo is a frame of (by the photo's
// place: frames of one video share a number other than 0; 0, or none said,
// for a photo on its own, #387).
struct Scene {
    QList<Seen> seen;
    QStringList spots;
    QList<Standing> copies;
    QList<qsizetype> takes = {};
};

// A paper copy of a book the library has.
struct CopyOfBook {
    qint64 book = 0;
    bool operator==(const CopyOfBook &) const = default;
};
// A new book, with one paper copy.
struct NewBook {
    bool operator==(const NewBook &) const = default;
};
// A paper copy of the new book another reading of this scan makes: the one at `first` in what was seen.
struct CopyOfNewBook {
    qsizetype first = 0;
    bool operator==(const CopyOfNewBook &) const = default;
};
// Nothing is added: the finding waits for the person.
struct Wait {
    Scans::Finding::Why why = Scans::Finding::Why::None;
    bool operator==(const Wait &) const = default;
};
// The reading is of a copy the library has, which stands in the photo's spot
// already, or stood in none said and stands there from now on (`places`).
// One that has no ISBN gains the one read (`completes`).
struct ThisCopy {
    qint64 copy = 0;
    bool completes = false;
    bool places = false;
    bool operator==(const ThisCopy &) const = default;
};
// The book's copies stand elsewhere: the finding waits for the person to say
// whether this one of them moved to the photo's spot, or this is a second copy.
struct MovedOrSecond {
    qint64 copy = 0;
    bool operator==(const MovedOrSecond &) const = default;
};
// Another photo of the same spot saw this copy too: what becomes of the
// reading at `first` in what was seen is what becomes of it.
struct SameAs {
    qsizetype first = 0;
    bool operator==(const SameAs &) const = default;
};
using Outcome = std::variant<CopyOfBook, NewBook, CopyOfNewBook, Wait, ThisCopy, MovedOrSecond, SameAs>;

struct Decided {
    QList<Outcome> outcomes; // one for each reading seen, in their order
    QList<qint64> notSeen;   // the copies standing in a photo's spot that none of it was, in the order of the copies
};

// What becomes of each reading. One the lookup is not sure of waits. One it is
// sure of, in a photo of no spot, is a paper copy: of the library's book when
// it has it, else of a new book, which the first reading of it makes and every
// later one in the scan gets another copy of (two of the same book on the
// table are two copies).
//
// In a photo of a spot (#399), the readings of one book in that photo are
// that many copies of it there: the first is its first copy there, the
// second its second. Photos of one spot may overlap, so the first copy one
// photo sees there is the first another sees: it is the same copy, said once
// (SameAs). So do the frames of one video (#387), also of no spot: there
// the first copy one frame sees is the first another sees, and a copy so seen
// is then a copy as in a photo of no spot. Each copy seen in a spot is, in
// this order, a copy of the book that stands in the spot; one that stands in
// none said; one that stands elsewhere, which waits as moved, or a second
// copy; and else a new copy, as in a photo of no spot. A copy is only ever
// the one reading's, and only one
// whose ISBN is the one read, or that has none: another edition is another
// copy. The copies in a photo's spot that no reading was are not seen, and
// left as they are.
[[nodiscard]] Decided decide(const Scene &scene);

// What a person typed of a book: its title, and its authors when they gave them.
struct Typed {
    QString title;
    QStringList authors;
};

// Which of the catalogs' answers to a title someone typed is that book, by
// its place among them: the first that agrees with what was typed, and only
// when the answers that agree are all of one work. An answer agrees when it
// is the same book by the tidy's sure rules (Curation::duplicates: the same
// title however it is written, by one of the same authors; a title that only
// agrees once a subtitle is left off is not sure), an author being asked of
// it only when one was typed. Not sure, and why: no answer agrees (Unknown,
// or NotLookedUp when a catalog could not answer, so one of those may know
// it), or those that agree are of several works (Several: the same title by
// different authors, say).
[[nodiscard]] std::expected<qsizetype, Scans::Finding::Why> agreeing(const Typed &typed, const QList<BookMeta> &answers,
                                                                     bool everyCatalogAnswered);

} // namespace ScanDecision
