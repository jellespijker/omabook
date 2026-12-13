// The sentences of Failure's codes for a library that can't be opened, its paper copies, spots,
// loans, scans and the reading added up (failurecodelibrary.h). %1, %2... are a failure's
// arguments, in order.

#include <array>

#include "failurewords.h"

namespace {

using FailureWords::counted;
using FailureWords::tr;

constexpr auto wordings = std::to_array<FailureWords::Wording>({
    {Failure::Code::LibraryReadOnly,
     tr("The library in %1 is read-only, and Omabook needs to write to it. Give yourself write permission to the folder and the files in "
        "it (chmod -R u+w), or check that its drive isn't mounted read-only.")},
    {Failure::Code::LibraryDiskFull,
     tr("The disk that holds the library in %1 is full, so Omabook can't use it. Free up space there, then try again.")},
    {Failure::Code::LibraryDamaged,
     tr("The library's database %1 is damaged (%2). Restore the library from a snapshot (omabook snapshot list, then omabook snapshot "
        "restore <id> --to <folder>), or put back a copy of the database from %3, where one is kept before an update changes the "
        "library's format.")},
    {Failure::Code::LibraryUnopened, tr("The library's database %1 can't be opened: %2")},
    {Failure::Code::LibraryUnwritable, tr("The library can't be written: %1")},
    {Failure::Code::BookNeedsTitle, tr("A book needs a title.")},
    {Failure::Code::NotOneBook, tr("%1 couldn't be made into one book.")},
    {Failure::Code::NoBooksInside, tr("There are no books inside %1.")},
    {Failure::Code::NoSuchBook, tr("There is no book %1 in the library.")},
    {Failure::Code::NoSuchCopy, tr("There is no paper copy %1 in the library.")},
    {Failure::Code::NotAYear, tr("“%1” is not a year.")},
    {Failure::Code::CopiesHaveDetails,
     tr("The paper copies of book %1 have details of their own, so they are not removed all at once. Remove each by itself.")},
    {Failure::Code::NoSuchSpot, tr("There is no spot “%1”.")},
    {Failure::Code::WhichSpot, tr("More than one spot is called “%1”: %2. Say which by more of its path.")},
    {Failure::Code::SpotNeedsName, tr("A spot needs a name.")},
    {Failure::Code::SpotThere, tr("There is a spot %1 already.")},
    {Failure::Code::SpotNameIsPath, tr("“%1” is a path: a spot's name has no › or > in it.")},
    {Failure::Code::SpotUnderItself, tr("%1 can't go in %2, which is inside it.")},
    {Failure::Code::SpotIsNoRule,
     tr("A collection's rule goes by the books' own details; spot: is for the search, where your spots count.")},
    {Failure::Code::NoSuchLoan, tr("There is no loan %1, or more than one starts so.")},
    {Failure::Code::NoSuchBorrower, tr("Nothing was lent to anyone called %1.")},
    {Failure::Code::LoanNeedsBorrower, tr("A loan needs the name of who borrows the book.")},
    {Failure::Code::LoanNeedsDay, tr("A loan needs a day, written as 2026-03-10.")},
    {Failure::Code::LoanEnded, tr("The loan %1 to %2 ended on %3.")},
    {Failure::Code::CopyAlreadyLent, tr("Paper copy %1 is lent out already: to %2, since %3.")},
    {Failure::Code::CopyLentOut, tr("Paper copy %1 is lent out to %2, since %3. Removing it keeps the loan, open until it is ended.")},
    {Failure::Code::BookLentOut, tr("“%1” has %n paper copies lent out, the first of them copy %2, to %3 since %4. Removing the book keeps "
                                    "the loans, open until they are ended.",
                                    "", counted)},
    {Failure::Code::BookNotOnPaper, tr("“%1” has no paper copy to lend.")},
    {Failure::Code::AllCopiesLent, tr("Every paper copy of “%1” is lent out.")},
    {Failure::Code::WhichCopyToLend, tr("“%1” has more than one paper copy at home; say which to lend: %2.")},
    {Failure::Code::LentIsNoRule,
     tr("A collection's rule goes by the books' own details; is:lent is for the search, where what you lent counts.")},
    {Failure::Code::NotAnIsbn,
     tr("“%1” is not an ISBN: one has 10 or 13 digits, of which the last is a check on the others. Look for a mistyped digit.")},
    {Failure::Code::IsbnUnknown, tr("No catalog that is on knows a book with the ISBN %1. See omabook plugins for the catalogs.")},
    {Failure::Code::IsbnNotLookedUp, tr("The ISBN %1 could not be looked up: %2")},
    {Failure::Code::NoSuchScan, tr("There is no scan %1 in the library.")},
    {Failure::Code::ScanBroughtNoBooks,
     tr("Scan %1 brought in no books to sort: none of its findings made a paper copy that is still in the library.")},
    {Failure::Code::NoSuchFinding, tr("There is no finding %1 in the library.")},
    {Failure::Code::VideoTooLong, tr("%1 would be read in %2 frames, and a video is read in %3 at most: split it, or pan faster.")},
    {Failure::Code::FindingNotWaiting, tr("Finding %1 does not wait for that answer: it was settled already, or waits for another.")},
    {Failure::Code::NoCamera, tr("There is no camera on this computer for Omabook to use. Plug one in, and try again.")},
    {Failure::Code::IsbnCopyThere, tr("Book %2 already has a paper copy with the ISBN %1: copy %3. Nothing was added.")},
    {Failure::Code::InkNotKept, tr("The ink on page %1 could not be kept.")},
    {Failure::Code::NoSuchCollection, tr("There is no collection called %1.")},
    {Failure::Code::NoSuchYear, tr("There is no year %1.")},
    {Failure::Code::GoalUnknownKind, tr("A goal is of books or of hours, not of “%1”.")},
    {Failure::Code::GoalOutOfRange, tr("A goal is a number from 1 to 100000.")},
    {Failure::Code::LibraryBusy, tr("Another program or task has been writing the library for too long; try again once it is done.")},
    {Failure::Code::GoalNotKept, tr("The goal couldn't be kept; try again.")},
    {Failure::Code::LibraryMissing,
     tr("There is no library in %1 now: is its drive connected, or its share mounted? Nothing was made there. Try again once it is, "
        "or start a new library there with omabook libraries --use \"%1\" --create.")},
    {Failure::Code::LibraryEmpty,
     tr("The library's database %1 is empty, but there was a library here, so no new one was started over it. Put back a copy of the "
        "database from %2, or restore the library from a snapshot (omabook snapshot list, then omabook snapshot restore <id> --to "
        "<folder>). To start a new library here and add the books again, first move %1 somewhere else, with the -wal and -shm files "
        "beside it, then run omabook libraries --use \"%3\" --create.")},
    {Failure::Code::LibraryUnnamed, tr("No folder was given for the library.")},
    {Failure::Code::LibraryNotThere,
     tr("There is no library in %1, and none was made there. Check the folder's name, or add --create to start a new library there.")},
});

} // namespace

std::span<const FailureWords::Wording> FailureWords::library() { return wordings; }
