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
// They are one's own on every computer one has: each is in the change log of
// the personal space, by its global id (ChangeLogCopies), and in no other
// space. The log still carries the yes or no of the book as it did (the
// `paper` field, written whenever a book gains its first copy or loses its
// last), for an Omabook that knows no copies; nothing here reads it back of a
// book the log knows a copy of (SyncTakeCopies).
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
// The step to the format in which they are in the change log (51, #394): a
// write of one is counted as a write of the books is, which is what the window
// looks at, and marked for the log. It holds the step before it too, so a
// library put back one format, as tests do, is brought up to date whole.
[[nodiscard]] QStringList loggedStep();

// A book's copies, in the order they were added.
[[nodiscard]] QList<PaperCopy> of(const Library &library, qint64 book);
// Every copy in the library, in that order.
[[nodiscard]] QList<PaperCopy> all(const Library &library);
// The copy of that number, when there is one.
[[nodiscard]] std::optional<PaperCopy> copy(const Library &library, qint64 id);
// What a copy is called on every computer of the person, and never used for
// another, also after it is removed. A book's first copy takes the one derived
// from the book's own, so that the copy each computer makes of the same paper
// book by itself (bringing the library up to date, or hearing from another
// that the book is paper) is one copy; every other takes one made up for it.
[[nodiscard]] QString globalId(const Library &library, qint64 id);
// The id a book's first copy takes, here and on every other computer.
[[nodiscard]] QString firstId(const Library &library, qint64 book);
// The number here of the copy called so, also of one that is gone; 0 for one never here.
[[nodiscard]] qint64 numberOf(const Library &library, const QString &globalId);

// Another copy of the book; `at` stamps what is said of the book's reading
// when this is its first (none for now).
[[nodiscard]] std::expected<PaperCopy, Failure> add(const Library &library, qint64 book, std::optional<qint64> at = std::nullopt);
// Removes the copy, whatever else is known of it, and answers what it was.
[[nodiscard]] std::expected<PaperCopy, Failure> remove(const Library &library, qint64 id);

// A book as it is said to be where that is no news of its reading: one added
// as a paper book, and one rebuilt from the change log, which says of a book
// only that it is paper or not (SpaceReplay). Paper said of a book with no
// copy makes one, or brings back those the change log has of it (it was
// removed here, or is on one's other computer); not paper said of a book that
// has copies is left unheard.
void asSaid(const Library &library, qint64 book, bool paper);
// The yes another computer says of a book, which is all an Omabook that knows
// no copies can say of it, and what a manifest says. It is heard only of a
// book that has no copy and of which nothing says one was removed: the book
// then has the copies the change log has of it, or its first. A copy removed
// is so not brought back by a computer that has not heard of it. hears() is
// whether it would be; heard() does it, and answers whether the book became paper.
[[nodiscard]] bool hears(const Library &library, qint64 book);
bool heard(const Library &library, qint64 book);
// A merge of two books: the copies of `other` become copies of `keep`, each as it was.
void carry(const Library &library, qint64 keep, qint64 other);

// A copy as another computer says it, by what it is called everywhere.
struct Said {
    QString id;
    qint64 book = 0; // the book here it is a copy of
    qint64 added = 0;
};
// Takes one in: made here when it isn't, under the number it had when it was
// here before, and else put on the book and at the time said. Whether that
// changed anything. Nothing is said of it in the log: the log said it.
bool take(const Library &library, const Said &said);
// One another computer removed is gone here too, and nothing is said of it
// in the log either. Whether there was one.
bool drop(const Library &library, const QString &globalId);

} // namespace PaperCopies
