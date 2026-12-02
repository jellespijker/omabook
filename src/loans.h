#pragma once

#include <QDate>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <cstdint>
#include <expected>
#include <optional>

#include "failure.h"
#include "papercopies.h"

class Library;

// A loan: one time a paper copy left the house (GLOSSARY). Who borrowed it,
// the day it was lent, where it was handed over and when it is due back when
// those were said, and how and when it ended. Days are calendar days.
struct Loan {
    enum class End : std::uint8_t { Open, Returned, WrittenOff };

    QString id;            // what it is called on every computer of the person
    QString copyId;        // the copy lent, as the computer that lent it calls it
    qint64 copy = 0;       // that copy's number here; 0 for one never here
    qint64 book = 0;       // the book here it is, or was, a copy of; 0 when this computer can't tell
    bool copyHere = false; // whether the copy is still in the library
    QString borrower;
    QDate lent;
    QString note; // where it was handed over, say
    QDate due;    // none when no day was said
    End end = End::Open;
    QDate ended;

    [[nodiscard]] bool open() const noexcept { return end == End::Open; }
    // Still out on `day`, and due back before it.
    [[nodiscard]] bool overdue(QDate day) const { return open() && due.isValid() && due < day; }
    // As the command line and the tools say it; `day` is the day asked about.
    [[nodiscard]] QJsonObject toJson(QDate day) const;
};

// How much of a book is lent out on a day: what the pill, the spine and
// `is:lent` say, worked out once (#373).
struct LoanSummary {
    qsizetype copies = 0; // the paper copies the book has
    qsizetype out = 0;    // those of them with a loan still open
    QDate since;          // the earliest day one of those was lent
    QDate overdue;        // the earliest day one of them was due, when that day is past

    enum class State : std::uint8_t { Home, SomeOut, AllOut, Overdue };
    // Overdue before anything else; all out when every copy is.
    [[nodiscard]] State state() const noexcept;
    [[nodiscard]] bool lentOut() const noexcept { return out > 0; }
    [[nodiscard]] QJsonObject toJson() const;
};

// The loans of one's paper copies (#374). A loan is of one copy, by the id
// the copy has on every computer (PaperCopies::globalId), which is never
// another copy's: a loan outlives the copy and a merge of its book, and is
// found again under the book. A borrower is a name on the loan, compared
// trimmed and without regard to case; the borrowers are the names in use.
//
// The loans are kept in the change log of the personal space and nowhere
// else (the entity `loan`, a field for each thing said of it, the latest
// winning; a deletion is a tombstone), as the year's reading goal is: there
// is no table of them. They are few, every question asked of them is asked of
// all of them at once, and so two computers that each lent the same copy
// while apart both keep their loan with nothing to refuse it when they meet.
// The copy a loan names is looked up when it is read, so a loan that arrives
// before its copy, or names a book's first copy by another id of that book
// (ADR 0021), finds it once it can. They are in no published or shared space.
//
// Nothing here reads the clock: a day is always given.
namespace Loans {

// What is said when a copy is lent.
struct Lending {
    qint64 copy = 0; // the copy's number here
    QString borrower;
    QDate lent;
    QString note;
    QDate due;
};

// What is put right of a loan afterwards; what is not given stays. A due day
// that is not a day takes the due day away, as an end that is not a day opens
// the loan again.
struct Correction {
    std::optional<QString> borrower;
    std::optional<QDate> lent;
    std::optional<QString> note;
    std::optional<QDate> due;
    std::optional<QDate> ended;
};

// Lends the copy. Refused for a copy that isn't here, a borrower with no
// name, a day that is none, and a copy that is out already: that last only
// here, never of a loan another computer made.
[[nodiscard]] std::expected<Loan, Failure> lend(const Library &library, const Lending &lending);
// The copy came back on `day`.
[[nodiscard]] std::expected<Loan, Failure> takeBack(const Library &library, const QString &loan, QDate day);
// It is not coming back, as of `day`: the loan's half of writing it off. The
// copy itself is removed by whoever asks (removeCopy).
[[nodiscard]] std::expected<Loan, Failure> writeOff(const Library &library, const QString &loan, QDate day);
[[nodiscard]] std::expected<Loan, Failure> correct(const Library &library, const QString &loan, const Correction &correction);
// Takes a loan entered by mistake out of the history; answers what it was.
[[nodiscard]] std::expected<Loan, Failure> remove(const Library &library, const QString &loan);
// Every loan of `from` is one of `to`, written as `to` is given; a `to`
// already in use is thereby the same borrower. The number of loans rewritten.
[[nodiscard]] std::expected<qsizetype, Failure> renameBorrower(const Library &library, const QString &from, const QString &to);

// Every loan, in the order they were lent.
[[nodiscard]] QList<Loan> all(const Library &library);
// Of those, the ones still out, a copy's, a book's (of the copies it has and
// had), and a borrower's.
[[nodiscard]] QList<Loan> out(const QList<Loan> &loans);
[[nodiscard]] QList<Loan> ofCopy(const QList<Loan> &loans, qint64 copy);
[[nodiscard]] QList<Loan> ofBook(const QList<Loan> &loans, qint64 book);
[[nodiscard]] QList<Loan> ofBorrower(const QList<Loan> &loans, const QString &borrower);
// The names in use, each once, in the order of the alphabet.
[[nodiscard]] QStringList borrowers(const QList<Loan> &loans);
// The loan called so, or by a start of its id that no other loan has.
[[nodiscard]] std::expected<Loan, Failure> find(const Library &library, const QString &loan);

// How much of a book is lent out on `day`, and of every book of which anything
// is. Only what is overdue depends on the day; `is:lent` asks these too.
[[nodiscard]] LoanSummary summary(const Library &library, qint64 book, QDate day);
[[nodiscard]] QHash<qint64, LoanSummary> summaries(const Library &library, QDate day);

// Removing a paper copy, which PaperCopies does whatever is known of it: one
// that is lent out is refused here, with the loan named, unless told to go
// ahead. Its loans stay either way, the open one open until it is ended.
// `at` stamps the removal as PaperCopies::remove does. Front ends remove a
// copy through CopyOps::remove, which comes here (#395).
enum class Lent : std::uint8_t { Refuse, RemoveAnyway };
[[nodiscard]] std::expected<PaperCopy, Failure> removeCopy(const Library &library, qint64 copy, Lent lent = Lent::Refuse,
                                                           std::optional<qint64> at = std::nullopt);
// Whether removeCopy would remove the copy, or why not (CopyLentOut): asked
// before anything is removed of a book whose copies all go at once.
[[nodiscard]] std::expected<void, Failure> mayRemoveCopy(const Library &library, qint64 copy, Lent lent = Lent::Refuse);

} // namespace Loans
