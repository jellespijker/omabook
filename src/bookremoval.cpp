#include "bookremoval.h"

#include <QList>
#include <algorithm>

#include "library.h"

std::optional<Failure> BookRemoval::refusal(const Library &library, qint64 book) {
    // Only a copy still here holds the book back: the loan of one removed
    // already was asked about when it went, and stays open as it is.
    QList<Loan> out = Loans::out(Loans::ofBook(Loans::all(library), book));
    out.removeIf([](const Loan &loan) { return !loan.copyHere; });
    if (out.isEmpty())
        return std::nullopt;
    // In the order they were lent (Loans::all): the first is named.
    const Loan &first = out.constFirst();
    const std::optional<Book> held = library.book(book);
    return Failure(
        Failure::Code::BookLentOut,
        {held ? held->meta.title : QString::number(book), QString::number(first.copy), first.borrower, first.lent.toString(Qt::ISODate)},
        out.size());
}

std::expected<void, Failure> BookRemoval::remove(Library &library, qint64 book, Loans::Lent lent) {
    // At once: that nothing of it is out is read before it is removed.
    const Library::Batch batch(library, Library::Batch::Lock::AtOnce);
    if (!batch.begun())
        return std::unexpected(Failure(Failure::Code::LibraryBusy));
    if (const auto refused = lent == Loans::Lent::Refuse ? refusal(library, book) : std::nullopt)
        return std::unexpected(*refused);
    return library.remove(book).transform_error([](const QString &why) { return Failure::said(why); });
}
