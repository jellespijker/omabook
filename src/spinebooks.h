#pragma once

#include <QString>
#include <QStringList>
#include <expected>

#include "failure.h"
#include "isbnlookup.h"
#include "scandecision.h"
#include "scans.h"

class Library;

// What a spine read by a scan is, and the book it makes (#385). The reading
// is trusted, not a catalog (#369, #370): a title read whole is the
// library's book of that title and author when it has one (AsRead, by the
// rules it finds a book by everywhere), and else a new book exactly as
// printed. A spine with no title read, or only part of one, waits.
//
// A catalog only adds to a new book, and only where it agrees with both what
// was read: asked by the title and the author, it gives a description, a
// cover and a language when exactly one work it knows is that book
// (ScanDecision::agreeing). The title and the author stay as printed, and
// nothing of an edition (an ISBN, a year, a publisher) is taken from a spine.
namespace SpineBooks {

// What the rules (ScanDecision) are told of a spine: the library's book of
// it, or the new book it would be, or why it waits (Unread, Partly).
[[nodiscard]] std::expected<ScanDecision::Known, Scans::Finding::Why> known(const Library &library, const Scans::SpineRead &spine);

// What adding a spine made.
struct Made {
    IsbnLookup::Added added;
    bool catalog = false; // whether a catalog's details were given to the new book
    QStringList problems; // catalogs that could not answer, and why
};

// A paper copy of the library's own book `book`, standing in `spot` (an id;
// empty for none said): none of the book's details change. With `book` 0, a
// new book as read, in no collection, with one copy standing there, and a
// catalog's description, cover and language where one agrees. The catalogs
// that are on (BookOps::lookUp) when none are given.
[[nodiscard]] std::expected<Made, Failure> add(Library &library, const Scans::SpineRead &spine, qint64 book, const QString &spot,
                                               const IsbnLookup::Catalogs &catalogs = {});

} // namespace SpineBooks
