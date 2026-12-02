#include "loanops.h"

#include <QStringList>
#include <algorithm>

#include "library.h"

namespace {

[[nodiscard]] std::unexpected<Failure> failed(Failure::Code code, const QStringList &arguments) {
    return std::unexpected(Failure(code, arguments));
}

} // namespace

std::expected<QList<PaperCopy>, Failure> LoanOps::atHome(const Library &library, qint64 book) {
    if (!library.book(book))
        return failed(Failure::Code::NoSuchBook, {QString::number(book)});
    const QList<Loan> open = Loans::out(Loans::all(library));
    QList<PaperCopy> home = PaperCopies::of(library, book);
    home.removeIf([&open](const PaperCopy &copy) {
        return std::ranges::any_of(open, [&copy](const Loan &loan) { return loan.copyHere && loan.copy == copy.id; });
    });
    return home;
}

std::expected<Loan, Failure> LoanOps::lend(const Library &library, const Lending &lending) {
    if (lending.copy > 0)
        return Loans::lend(
            library, {.copy = lending.copy, .borrower = lending.borrower, .lent = lending.lent, .note = lending.note, .due = lending.due});
    // At once: which copies are home is read before one of them is lent.
    const Library::Batch batch(library, Library::Batch::Lock::AtOnce);
    if (!batch.begun())
        return std::unexpected(Failure(Failure::Code::LibraryBusy));
    const auto home = atHome(library, lending.book);
    if (!home)
        return std::unexpected(home.error());
    const QString book = QString::number(lending.book);
    if (home->isEmpty())
        return failed(PaperCopies::of(library, lending.book).isEmpty() ? Failure::Code::BookNotOnPaper : Failure::Code::AllCopiesLent,
                      {book});
    if (home->size() > 1) {
        QStringList copies;
        for (const PaperCopy &copy : *home)
            copies << QString::number(copy.id);
        return failed(Failure::Code::WhichCopyToLend, {book, copies.join(u", ")});
    }
    return Loans::lend(
        library, {.copy = home->first().id, .borrower = lending.borrower, .lent = lending.lent, .note = lending.note, .due = lending.due});
}

std::expected<Loan, Failure> LoanOps::takeBack(const Library &library, const QString &loan, QDate day) {
    return Loans::takeBack(library, loan, day);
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
