#include "loanops.h"

#include <QStringList>

#include "bookheld.h"
#include "copyops.h"
#include "library.h"

namespace {

[[nodiscard]] std::unexpected<Failure> failed(Failure::Code code, const QStringList &arguments) {
    return std::unexpected(Failure(code, arguments));
}

// What writing off a loan still open does, read before it is written.
[[nodiscard]] LoanOps::AfterWriteOff afterFor(const Library &library, const Loan &loan) {
    using enum LoanOps::AfterWriteOff;
    if (!loan.copyHere)
        return LoanOnly;
    const auto book = library.book(loan.book);
    if (!book || PaperCopies::of(library, loan.book).size() > 1)
        return KeepsCopies;
    // The book as it will be, without its last copy, asked as the shelf asks it.
    Book after = *book;
    after.paper = false;
    return BookHeld::passes(after, BookHeld::Way::Wishlist) ? Wishlist : KeepsFile;
}

} // namespace

std::expected<QList<LoanOps::Copy>, Failure> LoanOps::copies(const Library &library, qint64 book) {
    if (!library.book(book))
        return failed(Failure::Code::NoSuchBook, {QString::number(book)});
    const QList<Loan> open = Loans::out(Loans::ofBook(Loans::all(library), book));
    QList<Copy> copies;
    for (const PaperCopy &copy : PaperCopies::of(library, book)) {
        QList<Loan> its = Loans::ofCopy(open, copy.id);
        its.removeIf([](const Loan &loan) { return !loan.copyHere; });
        copies << Copy{.copy = copy, .open = its};
    }
    return copies;
}

std::expected<QList<PaperCopy>, Failure> LoanOps::atHome(const Library &library, qint64 book) {
    return copies(library, book).transform([](const QList<Copy> &all) {
        QList<PaperCopy> home;
        for (const Copy &one : all)
            if (one.open.isEmpty())
                home << one.copy;
        return home;
    });
}

std::expected<Loan, Failure> LoanOps::lend(const Library &library, const Lending &lending) {
    if (lending.loan.copy > 0)
        return Loans::lend(library, lending.loan);
    // At once: which copies are home is read before one of them is lent.
    const Library::Batch batch(library, Library::Batch::Lock::AtOnce);
    if (!batch.begun())
        return std::unexpected(Failure(Failure::Code::LibraryBusy));
    const auto home = atHome(library, lending.book);
    if (!home)
        return std::unexpected(home.error());
    const auto book = library.book(lending.book);
    if (!book)
        return failed(Failure::Code::NoSuchBook, {QString::number(lending.book)});
    // The book is named by its title, as one lent out is when it is removed (BookLentOut).
    const QString title = book->meta.title;
    if (home->isEmpty())
        return failed(PaperCopies::of(library, lending.book).isEmpty() ? Failure::Code::BookNotOnPaper : Failure::Code::AllCopiesLent,
                      {title});
    if (home->size() > 1) {
        QStringList copies;
        for (const PaperCopy &copy : *home)
            copies << QString::number(copy.id);
        return failed(Failure::Code::WhichCopyToLend, {title, copies.join(u", ")});
    }
    Loans::Lending loan = lending.loan;
    loan.copy = home->first().id;
    return Loans::lend(library, loan);
}

std::expected<Loan, Failure> LoanOps::find(const Library &library, const QString &loan) { return Loans::find(library, loan); }

std::expected<Loan, Failure> LoanOps::takeBack(const Library &library, const QString &loan, QDate day) {
    return Loans::takeBack(library, loan, day);
}

std::expected<LoanOps::AfterWriteOff, Failure> LoanOps::afterWriteOff(const Library &library, const QString &loan) {
    return find(library, loan).transform([&library](const Loan &found) { return afterFor(library, found); });
}

std::expected<LoanOps::WrittenOff, Failure> LoanOps::writeOff(const Library &library, const QString &loan, QDate day) {
    // At once: the loan is read, ended and its copy removed with no other writer between.
    const Library::Batch batch(library, Library::Batch::Lock::AtOnce);
    if (!batch.begun())
        return std::unexpected(Failure(Failure::Code::LibraryBusy));
    // The loan is ended first: what it refuses (no such loan, no day, one that
    // ended) it refuses before writing anything, so a refused write-off leaves
    // the copy too. A batch can't be undone: after it, only a library that
    // can't be written fails, and the copy is still here, lent to no one.
    const auto ended = Loans::writeOff(library, loan, day);
    if (!ended)
        return std::unexpected(ended.error());
    const AfterWriteOff after = afterFor(library, *ended);
    if (after == AfterWriteOff::LoanOnly)
        return WrittenOff{.loan = *ended, .after = after};
    if (const auto removed = CopyOps::remove(library, ended->copy, Loans::Lent::RemoveAnyway); !removed)
        return std::unexpected(removed.error());
    return Loans::find(library, ended->id).transform([after](const Loan &gone) { return WrittenOff{.loan = gone, .after = after}; });
}

std::expected<Loan, Failure> LoanOps::correct(const Library &library, const QString &loan, const Loans::Correction &correction) {
    return Loans::correct(library, loan, correction);
}

std::expected<Loan, Failure> LoanOps::remove(const Library &library, const QString &loan) { return Loans::remove(library, loan); }

std::expected<qsizetype, Failure> LoanOps::renameBorrower(const Library &library, const QString &from, const QString &to) {
    return Loans::renameBorrower(library, from, to);
}

QList<Loan> LoanOps::listed(const Library &library, const Listing &listing) {
    QList<Loan> loans = Loans::all(library);
    if (!listing.ended)
        loans = Loans::out(loans);
    if (listing.book > 0)
        loans = Loans::ofBook(loans, listing.book);
    if (!listing.borrower.trimmed().isEmpty())
        loans = Loans::ofBorrower(loans, listing.borrower);
    return loans;
}

QStringList LoanOps::borrowers(const Library &library) { return Loans::borrowers(Loans::all(library)); }
