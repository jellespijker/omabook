#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <expected>
#include <optional>

#include "failure.h"

class Library;

// A paper copy: one physical book one has, of a book in the library (GLOSSARY,
// ADR 0021). It is a record of its own under the book, which stays the record
// of the work.
struct PaperCopy {
    qint64 id = 0;    // its number in this library, which no other copy is ever given
    qint64 book = 0;  // the book it is a copy of, by its number
    qint64 added = 0; // seconds since the epoch

    [[nodiscard]] QJsonObject toJson() const;
};

// A book's paper copies, and the only truth for "paper": a book is paper for
// as long as it has one (Book::paper is read from here, BookRows). A book has
// any number of them beside any number of files; the last one removed, the
// book stays, on the wishlist when it has no file either.
//
// This computer's own for now: the copies are not in the change log, which
// still carries the yes or no of the book as it did (the `paper` field,
// written whenever a book gains its first copy or loses its last), so an
// Omabook that knows no copies and one that does stay in step.
//
// Copies know nothing of what is built on them (a loan, say): removing one is
// unconditional here, and a feature that must refuse it does so itself.
namespace PaperCopies {

// The library's step to the format that keeps them (49), and what goes with
// it as the library is brought up to date: every book marked paper gets one
// copy and the mark itself, a column of the book, goes (fromMarks, before
// anything reads a book); the copies so made are then given the ids they
// travel by (nameMigrated, once the books have theirs). Each can be done
// again on a library that had it done.
[[nodiscard]] QStringList step();
void fromMarks(const Library &library);
void nameMigrated(const Library &library);

// A book's copies, in the order they were added.
[[nodiscard]] QList<PaperCopy> of(const Library &library, qint64 book);
// The copy of that number, when there is one.
[[nodiscard]] std::optional<PaperCopy> copy(const Library &library, qint64 id);
// What a copy is called on every computer of the person, and never used for
// another, also after it is removed. A book's first copy takes the one derived
// from the book's own, so that the copy each computer makes of the same paper
// book by itself (bringing the library up to date, or hearing from another
// that the book is paper) is one copy; every other takes one made up for it.
[[nodiscard]] QString globalId(const Library &library, qint64 id);

// Another copy of the book; `at` stamps what is said of the book's reading
// when this is its first (none for now).
[[nodiscard]] std::expected<PaperCopy, Failure> add(const Library &library, qint64 book, std::optional<qint64> at = std::nullopt);
// Removes the copy, whatever else is known of it, and answers what it was.
[[nodiscard]] std::expected<PaperCopy, Failure> remove(const Library &library, qint64 id);

// A book as it is said to be where that is no news of its reading: one added
// as a paper book, and one rebuilt from the change log, which says of a book
// only that it is paper or not (SpaceReplay). Paper said of a book with no
// copy makes one; not paper said of a book that has copies is left unheard.
void asSaid(const Library &library, qint64 book, bool paper);
// A merge of two books: the copies of `other` become copies of `keep`, each as it was.
void carry(const Library &library, qint64 keep, qint64 other);

} // namespace PaperCopies
