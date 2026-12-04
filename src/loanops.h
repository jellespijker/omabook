#pragma once

#include <QDate>
#include <QList>
#include <QString>
#include <cstdint>
#include <expected>

#include "failure.h"
#include "loans.h"
#include "papercopies.h"

class Library;

// What a person does with loans, written once for every front end (#375,
// #411): the command line and the MCP tools that call it, and the window's
// lending desk and Loans view, which the lend form, the library card and the
// Loans view's lines ask. The rules of one loan are the loans module's
// (Loans); what is here is what a front end would otherwise work out itself:
// which copy of a book is lent when none is named, which of its copies are at
// home and which loans each of the others has open, and which loans a listing
// shows. Nothing here reads the clock or words a failure: the day is given,
// and a refusal is a Failure for the front end to word.
namespace LoanOps {

// A copy lent: the one named (its copy, 0 to let the book's copies at home
// decide), else the book's one copy at home.
struct Lending {
    qint64 book = 0; // the book, when no copy is named
    Loans::Lending loan;
};

// A paper copy of a book and the loans it has open, in the order they were
// lent: none while it is at home, and more than one when two computers each
// lent it while apart, each of which is taken back on its own.
struct Copy {
    PaperCopy copy;
    QList<Loan> open;
};
// The book's paper copies so, in the order they were added. Refused for a book there isn't.
[[nodiscard]] std::expected<QList<Copy>, Failure> copies(const Library &library, qint64 book);
// Of those, the ones that are not lent out: those a lending can choose from.
[[nodiscard]] std::expected<QList<PaperCopy>, Failure> atHome(const Library &library, qint64 book);

// Lends the copy named, or the book's only copy at home. Refused, beside
// what Loans::lend refuses, for a book with no paper copy, one whose copies
// are all out, and one with more than one at home of which none was named.
[[nodiscard]] std::expected<Loan, Failure> lend(const Library &library, const Lending &lending);
// The loan called so, or by a start of its id that no other loan has.
[[nodiscard]] std::expected<Loan, Failure> find(const Library &library, const QString &loan);
// The copy came back on `day`.
[[nodiscard]] std::expected<Loan, Failure> takeBack(const Library &library, const QString &loan, QDate day);
// What writing a loan off does beside ending it (#419), by the library's
// rule of how a book is held (BookHeld, ADR 0021): its copy leaves, unless
// it was removed already; the book stays, and of its last copy it is held
// as its file, or with no file either, it is on the wishlist.
enum class AfterWriteOff : std::uint8_t {
    LoanOnly,    // the copy was removed before: only the loan ends
    KeepsCopies, // the copy leaves; the book has another paper copy
    KeepsFile,   // the copy leaves, the book's last; the book stays as its file
    Wishlist,    // the copy leaves, the book's last; with no file, the book is on the wishlist
};
// What writing the loan off would do now: what a front end says before
// asking. Refused as find refuses.
[[nodiscard]] std::expected<AfterWriteOff, Failure> afterWriteOff(const Library &library, const QString &loan);
// A loan written off, and what that did.
struct WrittenOff {
    Loan loan;
    AfterWriteOff after = AfterWriteOff::LoanOnly;
};
// The copy is not coming back, as of `day` (#408): its loan ends as written
// off and the copy leaves the library (CopyOps::remove, told to go ahead
// though it is lent out), with no other writer between; its card stays with
// the book. A loan whose copy was removed already is only ended. Refused,
// with nothing changed, as Loans::writeOff refuses. Once the loan has ended
// the copy is removed; should the library refuse that write, the failure is
// answered and the loan stays written off, its copy still here, lent to no one.
[[nodiscard]] std::expected<WrittenOff, Failure> writeOff(const Library &library, const QString &loan, QDate day);
[[nodiscard]] std::expected<Loan, Failure> correct(const Library &library, const QString &loan, const Loans::Correction &correction);
// A loan entered by mistake taken out of the history; what it was.
[[nodiscard]] std::expected<Loan, Failure> remove(const Library &library, const QString &loan);
// Every loan of `from` is one of `to`, which merges two names; how many were rewritten.
[[nodiscard]] std::expected<qsizetype, Failure> renameBorrower(const Library &library, const QString &from, const QString &to);

// Which loans a listing shows: those still out unless `ended` too, and of
// those a book's (of the copies it has and had) or a borrower's when given.
struct Listing {
    bool ended = false;
    qint64 book = 0;
    QString borrower;
};
// In the order they were lent.
[[nodiscard]] QList<Loan> listed(const Library &library, const Listing &listing);
// The names lent to, each once, in the order of the alphabet: what the borrower field completes from.
[[nodiscard]] QStringList borrowers(const Library &library);

} // namespace LoanOps
