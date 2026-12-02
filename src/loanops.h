#pragma once

#include <QDate>
#include <QList>
#include <QString>
#include <expected>

#include "failure.h"
#include "loans.h"
#include "papercopies.h"

class Library;

// What a person does with loans, written once for every front end (#375): the
// command line, the MCP tools that call it, and the window's lend form, card
// and Loans view. The rules of one loan are the loans module's (Loans); what
// is here is what a front end would otherwise work out itself: which copy of a
// book is lent when none is named, and which loans a listing shows. Nothing
// here reads the clock or words a failure: the day is given, and a refusal is
// a Failure for the front end to word.
namespace LoanOps {

// A copy lent: the one named, else the book's one copy at home.
struct Lending {
    qint64 book = 0; // the book, when no copy is named
    qint64 copy = 0; // the copy; 0 to let the book's copies at home decide
    QString borrower;
    QDate lent;
    QString note;
    QDate due;
};

// The book's paper copies that are not lent out, in the order they were
// added: those a lending can choose from. Refused for a book there isn't.
[[nodiscard]] std::expected<QList<PaperCopy>, Failure> atHome(const Library &library, qint64 book);

// Lends the copy named, or the book's only copy at home. Refused, beside
// what Loans::lend refuses, for a book with no paper copy, one whose copies
// are all out, and one with more than one at home of which none was named.
[[nodiscard]] std::expected<Loan, Failure> lend(const Library &library, const Lending &lending);
// The copy came back on `day`.
[[nodiscard]] std::expected<Loan, Failure> takeBack(const Library &library, const QString &loan, QDate day);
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
