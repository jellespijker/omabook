#pragma once

#include <QHash>
#include <QSet>
#include <QString>

#include "library.h"
#include "spacereducer.h"
#include "syncplan.h"

// What each side of a sync between two Omabooks that speak the change log
// takes in of the paper copies (#394), once both hold the same operations:
// each copy as the log's rules merge both sides' (of each field the latest),
// made here, put on the book here it is of, or removed here to match. One of
// a book this side doesn't have waits for the book, as a bookmark does. A copy
// keeps what it is called: the one a merge elsewhere moved to another book
// is moved here, never made anew.
//
// A book's first copy is called by its book (PaperCopies::firstId), so that
// two computers that each made it are speaking of one copy. Where they know
// the book by two ids, linked since, they called it by two names: the name
// another computer gave it stands for this computer's own, and each keeps its
// own.
//
// The yes or no of a book (its field `paper`) is what an Omabook that knows no
// copies says and reads. It is heard only of a book the log knows no copy of,
// removed or not (hears()): such a book said to be paper by the other
// computer gets its first copy, as its reading is taken (SyncTake::fillReading).
// Of any other book the copies speak, so one removed is not brought back by a
// computer that still says yes.
//
// The copies are taken before the books' reading is, so that a book is
// written into the log once with both; what this computer then says of a
// book's own yes or no (settle()) is said as its reading is: at the time the
// log has of it, never the time it is taken at (#243).
namespace SyncTakeCopies {

// The log as a take folds it (SyncTakeLog): both sides' operations merged,
// and the id each book's id stands for (SpaceReducer::sameAs).
struct Log {
    const ReducedState &merged;          // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived
    const QHash<QString, QString> &same; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived
};

// What a take did, or on a dry run would do.
struct Taken {
    QSet<qint64> changed;      // the books here whose copies changed
    QHash<qint64, bool> paper; // of those, the ones that became paper (true) or stopped being it
    QSet<qint64> spoken;       // the books here the log knows a copy of, removed or not
};

// `books` is this side's books by the id they stand for. On a dry run nothing is written.
[[nodiscard]] Taken take(Library &library, const Log &log, const QHash<QString, qint64> &books, bool dryRun);

// Whether the yes of an Omabook that knows no copies is heard of a book: the
// log knows no copy of it, and it never had its first one here.
[[nodiscard]] bool hears(const Library &library, const Taken &taken, qint64 book);

// Once the books' reading is taken: each book that became paper, or stopped
// being it, goes into `plan`, when there is one (the sync guard's, #187), and
// but on a dry run says so in the log, for an Omabook that knows no copies.
void settle(const Library &library, const Log &log, const Taken &taken, bool dryRun, SyncPlan *plan);

} // namespace SyncTakeCopies
