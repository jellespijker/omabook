#include "loans.h"

#include <QMap>
#include <QSet>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>
#include <algorithm>
#include <array>
#include <tuple>
#include <utility>

#include "booklinks.h"
#include "changelog.h"
#include "changelogfields.h"
#include "library.h"
#include "replication.h"
#include "spacereducer.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

// What a loan is in the change log, and the fields said of one. How it ended
// and on which day are one field, so the two always change as one.
constexpr auto entity = "loan"_L1;
constexpr auto copyField = "copy"_L1;
constexpr auto borrowerField = "borrower"_L1;
constexpr auto lentField = "lent"_L1;
constexpr auto noteField = "note"_L1;
constexpr auto dueField = "due"_L1;
constexpr auto endedField = "ended"_L1;
constexpr auto removedField = "removed"_L1;
constexpr auto returned = "returned"_L1;
constexpr auto writtenOff = "written_off"_L1;

// The latest word of one field, and what it is later than.
struct Word {
    qint64 hlc = -1;
    QString device;
    QString value;
};
using Fields = QHash<QString, Word>;

// Of every loan the log has, the latest word of each field: of two at one
// time the larger device's, as of any field (SpaceReducer).
[[nodiscard]] QMap<QString, Fields> said(const Library &library) {
    QMap<QString, Fields> loans;
    for (QSqlQuery query = ChangeLog::query(library,
                                            u"SELECT i.name, o.field, o.value, o.hlc, d.name FROM live_ops AS o "
                                            "JOIN log_ids AS d ON d.id = o.device JOIN log_ids AS i ON i.id = o.id "
                                            "WHERE o.entity = ? ORDER BY o.hlc, d.name, o.value"_s,
                                            {QString(entity)});
         query.next();)
        loans[query.value(0).toString()].insert(
            query.value(1).toString(),
            {.hlc = query.value(3).toLongLong(), .device = query.value(4).toString(), .value = query.value(2).toString()});
    return loans;
}

// Whether the log says it was deleted: a removal later than anything else said of it (SpaceReducer::isRemoved).
[[nodiscard]] bool isRemoved(const Fields &fields) {
    const auto removed = fields.constFind(QString(removedField));
    if (removed == fields.cend() || removed->value != "1"_L1)
        return false;
    return std::ranges::all_of(
        fields, [&removed](const Word &word) { return std::tie(word.hlc, word.device) <= std::tie(removed->hlc, removed->device); });
}

[[nodiscard]] QDate dayOf(const QString &said) { return QDate::fromString(said, Qt::ISODate); }
[[nodiscard]] QString saidOf(QDate day) { return day.isValid() ? day.toString(Qt::ISODate) : QString(); }

// A borrower's name as it is kept, and as two are compared.
[[nodiscard]] QString named(const QString &borrower) { return borrower.simplified(); }
[[nodiscard]] QString keyOf(const QString &borrower) { return named(borrower).toCaseFolded(); }

// What is said of a field, or nothing.
[[nodiscard]] QString valueOf(const Fields &fields, QLatin1StringView field) { return fields.value(QString(field)).value; }

// Where the copy a loan names is on this computer.
struct Place {
    qint64 copy = 0;
    qint64 book = 0;
    bool here = false;
};

// Finds the copies loans name, for one reading of them. The books that are
// one (ADR 0009) are read from the log only when a copy is named that this
// computer doesn't have under that name.
class CopiesHere {
public:
    explicit CopiesHere(const Library &library) : m_library(&library) {}

    [[nodiscard]] Place of(const QString &copyId) {
        if (const auto known = m_places.constFind(copyId); known != m_places.cend())
            return *known;
        const Place place = find(copyId);
        m_places.insert(copyId, place);
        return place;
    }

private:
    [[nodiscard]] Place find(const QString &copyId) {
        // The book a first copy is called after, when that is what the name is.
        const auto firstOf = [this, &copyId] { return copyId.startsWith("p:"_L1) ? bookCalled(copyId.mid(2)) : 0; };
        qint64 number = PaperCopies::numberOf(*m_library, copyId);
        // A book's first copy as another computer called it, by an id of the book this one doesn't know the book
        // by, is this computer's own first copy of that book (SyncTakeCopies).
        if (number == 0)
            if (const qint64 book = firstOf(); book > 0)
                number = PaperCopies::numberOf(*m_library, PaperCopies::firstId(*m_library, book));
        if (const auto copy = number > 0 ? PaperCopies::copy(*m_library, number) : std::nullopt)
            return {.copy = number, .book = copy->book, .here = true};
        // Gone, or not here yet: the book the log last said it was a copy of, else the one its name is derived from.
        const QString ofBook = ChangeLogFields::logged(*m_library, u"copy"_s, copyId).value(u"book"_s).value;
        const qint64 book = ofBook.isEmpty() ? 0 : bookCalled(ofBook);
        return {.copy = number, .book = book > 0 ? book : firstOf(), .here = false};
    }

    // The book here that an id names, also an id another computer knows it by.
    [[nodiscard]] qint64 bookCalled(const QString &bookId) {
        if (!m_books) {
            m_books.emplace();
            for (QSqlQuery row = ChangeLog::query(*m_library, u"SELECT g.global_id, g.local_id FROM global_ids AS g "
                                                              "JOIN books AS b ON b.id = g.local_id WHERE g.entity = 'book'"_s);
                 row.next();)
                m_books->insert(row.value(0).toString(), row.value(1).toLongLong());
        }
        if (const qint64 book = m_books->value(bookId); book > 0)
            return book;
        if (!m_same) {
            m_same = SpaceReducer::sameAs(BookLinks::trusted(Replication::operations(*m_library, Replication::Part::Links)));
            for (auto book = m_books->cbegin(); book != m_books->cend(); ++book)
                m_standing.insert(m_same->value(book.key(), book.key()), book.value());
        }
        return m_standing.value(m_same->value(bookId, bookId));
    }

    const Library *m_library;
    QHash<QString, Place> m_places;
    std::optional<QHash<QString, qint64>> m_books; // the books here, by the id each has
    std::optional<QHash<QString, QString>> m_same; // the id each id stands for
    QHash<QString, qint64> m_standing;             // the books here, by the id theirs stands for
};

[[nodiscard]] Loan loanFrom(const QString &id, const Fields &fields, CopiesHere &copies) {
    Loan loan{.id = id,
              .copyId = valueOf(fields, copyField),
              .borrower = valueOf(fields, borrowerField),
              .lent = dayOf(valueOf(fields, lentField)),
              .note = valueOf(fields, noteField),
              .due = dayOf(valueOf(fields, dueField)),
              .end = Loan::End::Open,
              .ended = {}};
    const Place place = copies.of(loan.copyId);
    loan.copy = place.copy;
    loan.book = place.book;
    loan.copyHere = place.here;
    const QString ended = valueOf(fields, endedField);
    const qsizetype colon = ended.indexOf(u':');
    const QDate day = dayOf(ended.mid(colon + 1));
    if (colon > 0 && day.isValid()) {
        loan.end = ended.first(colon) == writtenOff ? Loan::End::WrittenOff : Loan::End::Returned;
        loan.ended = day;
    }
    return loan;
}

[[nodiscard]] QString endName(Loan::End end) {
    switch (end) {
    case Loan::End::Returned:
        return {returned};
    case Loan::End::WrittenOff:
        return {writtenOff};
    case Loan::End::Open:
        break;
    }
    return u"open"_s;
}

// How and when a loan ended, as the log has it; nothing of one that is open.
[[nodiscard]] QString endSaid(Loan::End end, QDate day) {
    return end == Loan::End::Open || !day.isValid() ? QString() : endName(end) + u':' + saidOf(day);
}

// One loan being written: each field said goes into the log of the personal space.
class Writing {
public:
    Writing(const Library &library, QString id) : m_library(&library), m_id(std::move(id)) {}

    void say(QLatin1StringView field, const QString &value) const {
        ChangeLog::append(*m_library, {Spaces::personalSpace(*m_library), QString(entity), m_id, QString(field), value, std::nullopt});
    }

private:
    const Library *m_library;
    QString m_id;
};

[[nodiscard]] std::unexpected<Failure> failed(Failure::Code code, const QStringList &arguments = {}) {
    return std::unexpected(Failure(code, arguments));
}

// The open loan of a copy here, when it has one: the earliest.
[[nodiscard]] std::optional<Loan> openOf(const QList<Loan> &loans, qint64 copy) {
    const auto found = std::ranges::find_if(loans, [copy](const Loan &loan) { return loan.open() && loan.copy == copy; });
    return found == loans.cend() ? std::nullopt : std::optional(*found);
}

// Ends a loan that is open, as returned or written off.
[[nodiscard]] std::expected<Loan, Failure> endLoan(const Library &library, const QString &word, Loan::End how, QDate day) {
    // At once: the log is read before it is written (ReadingGoal::set says why).
    const Library::Batch batch(library, Library::Batch::Lock::AtOnce);
    if (!batch.begun())
        return failed(Failure::Code::LibraryBusy);
    const auto loan = Loans::find(library, word);
    if (!loan)
        return loan;
    if (!day.isValid())
        return failed(Failure::Code::LoanNeedsDay);
    if (!loan->open())
        return failed(Failure::Code::LoanEnded, {loan->id, loan->borrower, saidOf(loan->ended)});
    Writing(library, loan->id).say(endedField, endSaid(how, day));
    return Loans::find(library, loan->id);
}

[[nodiscard]] LoanSummary summaryOf(const Library &library, qint64 book, const QList<Loan> &open, QDate day) {
    LoanSummary summary;
    const QList<PaperCopy> copies = PaperCopies::of(library, book);
    summary.copies = copies.size();
    for (const PaperCopy &copy : copies) {
        bool out = false;
        for (const Loan &loan : open) {
            if (loan.copy != copy.id || !loan.copyHere)
                continue;
            out = true;
            if (!summary.since.isValid() || loan.lent < summary.since)
                summary.since = loan.lent;
            if (loan.overdue(day) && (!summary.overdue.isValid() || loan.due < summary.overdue))
                summary.overdue = loan.due;
        }
        summary.out += out ? 1 : 0;
    }
    return summary;
}

// The books of which a copy in the library is out on one of these loans.
[[nodiscard]] QSet<qint64> booksOf(const QList<Loan> &open) {
    QSet<qint64> books;
    for (const Loan &loan : open)
        if (loan.open() && loan.copyHere)
            books.insert(loan.book);
    return books;
}

} // namespace

QJsonObject Loan::toJson(QDate day) const {
    return {{"id", id},
            {"copy", copy},
            {"book", book},
            {"copy_here", copyHere},
            {"borrower", borrower},
            {"lent", saidOf(lent)},
            {"note", note},
            {"due", saidOf(due)},
            {"end", endName(end)},
            {"ended", saidOf(ended)},
            {"overdue", overdue(day)}};
}

LoanSummary::State LoanSummary::state() const noexcept {
    if (overdue.isValid())
        return State::Overdue;
    if (out == 0)
        return State::Home;
    return out < copies ? State::SomeOut : State::AllOut;
}

QJsonObject LoanSummary::toJson() const {
    static constexpr std::array names{"home"_L1, "some_out"_L1, "all_out"_L1, "overdue"_L1};
    return {{"state", QString(names.at(std::to_underlying(state())))},
            {"copies", static_cast<qint64>(copies)},
            {"out", static_cast<qint64>(out)},
            {"since", saidOf(since)},
            {"overdue", saidOf(overdue)}};
}

std::expected<Loan, Failure> Loans::lend(const Library &library, const Lending &lending) {
    // At once: whether the copy is out is read before the loan is written.
    const Library::Batch batch(library, Library::Batch::Lock::AtOnce);
    if (!batch.begun())
        return failed(Failure::Code::LibraryBusy);
    if (!PaperCopies::copy(library, lending.copy))
        return failed(Failure::Code::NoSuchCopy, {QString::number(lending.copy)});
    QString borrower = named(lending.borrower);
    if (borrower.isEmpty())
        return failed(Failure::Code::LoanNeedsBorrower);
    if (!lending.lent.isValid())
        return failed(Failure::Code::LoanNeedsDay);
    const QList<Loan> loans = all(library);
    if (const auto open = openOf(loans, lending.copy))
        return failed(Failure::Code::CopyAlreadyLent, {QString::number(lending.copy), open->borrower, saidOf(open->lent)});
    // The same person is written the same way each time.
    for (const QString &known : borrowers(loans))
        if (keyOf(known) == keyOf(borrower))
            borrower = known;
    const QString id = u"l:"_s + QUuid::createUuid().toString(QUuid::WithoutBraces);
    const Writing writing(library, id);
    writing.say(copyField, PaperCopies::globalId(library, lending.copy));
    writing.say(borrowerField, borrower);
    writing.say(lentField, saidOf(lending.lent));
    if (!lending.note.trimmed().isEmpty())
        writing.say(noteField, lending.note.trimmed());
    if (lending.due.isValid())
        writing.say(dueField, saidOf(lending.due));
    return find(library, id);
}

std::expected<Loan, Failure> Loans::takeBack(const Library &library, const QString &loan, QDate day) {
    return endLoan(library, loan, Loan::End::Returned, day);
}

std::expected<Loan, Failure> Loans::writeOff(const Library &library, const QString &loan, QDate day) {
    return endLoan(library, loan, Loan::End::WrittenOff, day);
}

std::expected<Loan, Failure> Loans::correct(const Library &library, const QString &loan, const Correction &correction) {
    const Library::Batch batch(library, Library::Batch::Lock::AtOnce);
    if (!batch.begun())
        return failed(Failure::Code::LibraryBusy);
    const auto found = find(library, loan);
    if (!found)
        return found;
    if (correction.borrower && named(*correction.borrower).isEmpty())
        return failed(Failure::Code::LoanNeedsBorrower);
    if (correction.lent && !correction.lent->isValid())
        return failed(Failure::Code::LoanNeedsDay);
    // Each thing given that is not what the loan says already.
    const auto put = [writing = Writing(library, found->id)](QLatin1StringView field, const std::optional<QString> &wanted,
                                                             const QString &now) {
        if (wanted && *wanted != now)
            writing.say(field, *wanted);
    };
    put(borrowerField, correction.borrower.transform(named), found->borrower);
    put(lentField, correction.lent.transform(saidOf), saidOf(found->lent));
    put(noteField, correction.note.transform([](const QString &note) { return note.trimmed(); }), found->note);
    put(dueField, correction.due.transform(saidOf), saidOf(found->due));
    // The day it ended, of a loan that ended as it did; of one still out, the day it came back.
    const Loan::End how = found->open() ? Loan::End::Returned : found->end;
    put(endedField, correction.ended.transform([how](QDate day) { return endSaid(how, day); }), endSaid(found->end, found->ended));
    return find(library, found->id);
}

std::expected<Loan, Failure> Loans::remove(const Library &library, const QString &loan) {
    const Library::Batch batch(library, Library::Batch::Lock::AtOnce);
    if (!batch.begun())
        return failed(Failure::Code::LibraryBusy);
    const auto found = find(library, loan);
    if (found)
        Writing(library, found->id).say(removedField, u"1"_s);
    return found;
}

std::expected<qsizetype, Failure> Loans::renameBorrower(const Library &library, const QString &from, const QString &to) {
    const Library::Batch batch(library, Library::Batch::Lock::AtOnce);
    if (!batch.begun())
        return failed(Failure::Code::LibraryBusy);
    const QString name = named(to);
    if (name.isEmpty())
        return failed(Failure::Code::LoanNeedsBorrower);
    const QList<Loan> loans = all(library);
    if (ofBorrower(loans, from).isEmpty())
        return failed(Failure::Code::NoSuchBorrower, {named(from)});
    // Those of the name it becomes too, where they write it another way: one borrower is written one way.
    qsizetype rewritten = 0;
    for (const Loan &loan : loans) {
        if ((keyOf(loan.borrower) != keyOf(from) && keyOf(loan.borrower) != keyOf(name)) || loan.borrower == name)
            continue;
        Writing(library, loan.id).say(borrowerField, name);
        ++rewritten;
    }
    return rewritten;
}

QList<Loan> Loans::all(const Library &library) {
    QList<Loan> loans;
    CopiesHere copies(library);
    const QMap<QString, Fields> logged = said(library);
    for (auto loan = logged.cbegin(); loan != logged.cend(); ++loan)
        if (!isRemoved(*loan))
            loans << loanFrom(loan.key(), *loan, copies);
    std::ranges::stable_sort(loans, {}, &Loan::lent);
    return loans;
}

QList<Loan> Loans::out(const QList<Loan> &loans) {
    QList<Loan> open = loans;
    open.removeIf([](const Loan &loan) { return !loan.open(); });
    return open;
}

QList<Loan> Loans::ofCopy(const QList<Loan> &loans, qint64 copy) {
    QList<Loan> its = loans;
    its.removeIf([copy](const Loan &loan) { return loan.copy != copy; });
    return its;
}

QList<Loan> Loans::ofBook(const QList<Loan> &loans, qint64 book) {
    QList<Loan> its = loans;
    its.removeIf([book](const Loan &loan) { return loan.book != book; });
    return its;
}

QList<Loan> Loans::ofBorrower(const QList<Loan> &loans, const QString &borrower) {
    QList<Loan> theirs = loans;
    theirs.removeIf([key = keyOf(borrower)](const Loan &loan) { return keyOf(loan.borrower) != key; });
    return theirs;
}

QStringList Loans::borrowers(const QList<Loan> &loans) {
    QMap<QString, QString> names;
    for (const Loan &loan : loans)
        if (!names.contains(keyOf(loan.borrower)))
            names.insert(keyOf(loan.borrower), loan.borrower);
    return names.values();
}

std::expected<Loan, Failure> Loans::find(const Library &library, const QString &loan) {
    const QString word = loan.trimmed();
    QList<Loan> starting;
    for (const Loan &one : all(library)) {
        if (one.id == word)
            return one;
        if (!word.isEmpty() && (one.id.startsWith(word) || one.id.mid(2).startsWith(word)))
            starting << one;
    }
    if (starting.size() != 1)
        return failed(Failure::Code::NoSuchLoan, {word});
    return starting.first();
}

LoanSummary Loans::summary(const Library &library, qint64 book, QDate day) {
    return summaryOf(library, book, ofBook(out(all(library)), book), day);
}

QHash<qint64, LoanSummary> Loans::summaries(const Library &library, QDate day) {
    const QList<Loan> open = out(all(library));
    QHash<qint64, LoanSummary> summaries;
    for (const qint64 book : booksOf(open))
        summaries.insert(book, summaryOf(library, book, open, day));
    return summaries;
}

std::expected<void, Failure> Loans::mayRemoveCopy(const Library &library, qint64 copy, Lent lent) {
    if (const auto open = lent == Lent::Refuse ? openOf(all(library), copy) : std::nullopt)
        return failed(Failure::Code::CopyLentOut, {QString::number(copy), open->borrower, saidOf(open->lent)});
    return {};
}

std::expected<PaperCopy, Failure> Loans::removeCopy(const Library &library, qint64 copy, Lent lent, std::optional<qint64> at) {
    // At once: that the copy is not out is read before it is removed.
    const Library::Batch batch(library, Library::Batch::Lock::AtOnce);
    if (!batch.begun())
        return failed(Failure::Code::LibraryBusy);
    if (const auto may = mayRemoveCopy(library, copy, lent); !may)
        return std::unexpected(may.error());
    return PaperCopies::remove(library, copy, at);
}
