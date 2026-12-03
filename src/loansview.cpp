#include "loansview.h"

#include <QCollator>
#include <QHash>
#include <QSet>
#include <algorithm>
#include <compare>
#include <limits>
#include <utility>

#include "backend.h"
#include "lendingdesk.h"
#include "library.h"
#include "loanops.h"
#include "papercopies.h"

using namespace Qt::StringLiterals;

namespace {

// A day that was said before one that wasn't, whichever way round the rest goes.
[[nodiscard]] std::strong_ordering byDay(QDate a, QDate b) {
    if (a.isValid() != b.isValid())
        return a.isValid() ? std::strong_ordering::less : std::strong_ordering::greater;
    return a.toJulianDay() <=> b.toJulianDay();
}

[[nodiscard]] std::strong_ordering byText(const QCollator &collator, const QString &a, const QString &b) {
    if (a.isEmpty() != b.isEmpty())
        return a.isEmpty() ? std::strong_ordering::greater : std::strong_ordering::less;
    return collator.compare(a, b) <=> 0;
}

// A copy no longer here after those that are.
[[nodiscard]] int place(int copy) { return copy < 0 ? std::numeric_limits<int>::max() : copy; }

} // namespace

LoansView::LoansView(QObject *parent) : QAbstractListModel(parent), m_day(QDate::currentDate()) {}

QObject *LoansView::backend() const { return m_backend; }

void LoansView::setBackend(QObject *backend) {
    auto *given = qobject_cast<Backend *>(backend);
    if (given == m_backend)
        return;
    if (m_backend)
        m_backend->lending()->disconnect(this);
    m_backend = given;
    // The lending desk says when what is lent may read otherwise: a loan
    // written, the books changed, another library.
    if (m_backend)
        connect(m_backend->lending(), &LendingDesk::changed, this, &LoansView::refresh);
    emit backendChanged();
    refresh();
}

void LoansView::setDay(const QString &day) {
    const QDate given = QDate::fromString(day, Qt::ISODate);
    if (!given.isValid() || given == m_day)
        return;
    m_day = given;
    emit askedChanged();
    arrange();
}

void LoansView::setEnded(bool ended) {
    if (ended == m_ended)
        return;
    m_ended = ended;
    emit askedChanged();
    arrange();
}

void LoansView::setBorrower(const QString &borrower) {
    if (borrower == m_borrower)
        return;
    m_borrower = borrower;
    emit askedChanged();
    arrange();
}

QString LoansView::sort() const { return sortNames.at(std::to_underlying(m_sort)); }

void LoansView::sortBy(const QString &column) {
    const auto *const found = std::ranges::find(sortNames, column);
    if (found == sortNames.end())
        return;
    const auto by = static_cast<Sort>(found - sortNames.begin());
    m_descending = by == m_sort && !m_descending;
    m_sort = by;
    emit askedChanged();
    arrange();
}

QString LoansView::renameBorrower(const QString &from, const QString &to) {
    const Library *library = m_backend ? m_backend->library() : nullptr;
    if (!library)
        return LendingDesk::noLibrary();
    const auto renamed = LoanOps::renameBorrower(*library, from, to);
    if (!renamed)
        return renamed.error().text();
    // Shown as the loans now write the name, which a merge may write otherwise than it was typed.
    const QList<Loan> theirs = LoanOps::listed(*library, {.ended = true, .book = 0, .borrower = to});
    if (!m_borrower.isEmpty() && !theirs.isEmpty()) {
        m_borrower = theirs.first().borrower;
        emit askedChanged();
    }
    m_backend->lending()->forget();
    return {};
}

void LoansView::refresh() {
    const Library *library = m_backend ? m_backend->library() : nullptr;
    m_loans = library ? LoanOps::listed(*library, {.ended = true, .book = 0, .borrower = {}}) : QList<Loan>();
    arrange();
}

QList<LoansView::Row> LoansView::rowsOf(const QList<Loan> &loans) const {
    const Library *library = m_backend ? m_backend->library() : nullptr;
    if (!library)
        return {};
    // Of each book: its title, its copies here, and the copies its loans name that are gone.
    struct Known {
        QString title;
        QList<PaperCopy> copies;
        QSet<QString> gone;
    };
    QHash<qint64, Known> books;
    for (const Loan &loan : m_loans) {
        if (!books.contains(loan.book)) {
            const auto book = loan.book > 0 ? library->book(loan.book) : std::nullopt;
            books.insert(loan.book,
                         Known{.title = book ? book->meta.title : QString(), .copies = PaperCopies::of(*library, loan.book), .gone = {}});
        }
        if (!loan.copyHere)
            books[loan.book].gone.insert(loan.copyId);
    }
    QList<Row> rows;
    for (const Loan &loan : loans) {
        const Known &known = books.value(loan.book);
        int copy = 0;
        QString name;
        if (known.copies.size() + known.gone.size() > 1) {
            const auto here = std::ranges::find(known.copies, loan.copy, &PaperCopy::id);
            copy = loan.copyHere && here != known.copies.cend() ? static_cast<int>(here - known.copies.cbegin()) + 1 : -1;
            name = copy > 0 ? LendingDesk::nameOf(*library, *here) : QString();
        }
        rows << Row{.loan = loan, .title = known.title, .copy = copy, .copyName = name};
    }
    return rows;
}

void LoansView::arrange() {
    QList<Loan> loans = m_ended ? m_loans : Loans::out(m_loans);
    if (!m_borrower.isEmpty())
        loans = Loans::ofBorrower(loans, m_borrower);
    QList<Row> rows = rowsOf(loans);

    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);
    const auto byColumn = [this, &collator](const Row &a, const Row &b) {
        switch (m_sort) {
            using enum Sort;
        case Book:
            return byText(collator, a.title, b.title);
        case Copy:
            return place(a.copy) <=> place(b.copy);
        case Borrower:
            return byText(collator, a.loan.borrower, b.loan.borrower);
        case Lent:
            return byDay(a.loan.lent, b.loan.lent);
        case Where:
            return byText(collator, a.loan.note, b.loan.note);
        case Due:
            return byDay(a.loan.due, b.loan.due);
        case Returned:
            return byDay(a.loan.ended, b.loan.ended);
        }
        std::unreachable();
    };
    std::ranges::stable_sort(rows, [&](const Row &a, const Row &b) {
        const auto order = byColumn(a, b);
        if (std::is_neq(order))
            return m_descending ? std::is_gt(order) : std::is_lt(order);
        // The same in the column: the oldest loan first, then by its book.
        if (const auto lent = byDay(a.loan.lent, b.loan.lent); std::is_neq(lent))
            return std::is_lt(lent);
        return std::is_lt(byText(collator, a.title, b.title));
    });

    beginResetModel();
    m_rows = std::move(rows);
    m_copies = std::ranges::any_of(m_rows, [](const Row &row) { return row.copy != 0; });
    endResetModel();
    emit changed();
}

int LoansView::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : count(); }

QVariant LoansView::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const Row &row = m_rows.at(index.row());
    const QJsonObject loan = row.loan.toJson(m_day);
    switch (role) {
    case LoanIdRole:
        return row.loan.id;
    case BookIdRole:
        return row.loan.book;
    case TitleRole:
        return row.title;
    case CopyRole:
        return row.copy;
    case CopyNameRole:
        return row.copyName;
    case BorrowerRole:
        return row.loan.borrower;
    case LentRole:
        return loan.value("lent"_L1).toString();
    case NoteRole:
        return row.loan.note;
    case DueRole:
        return loan.value("due"_L1).toString();
    case OverdueRole:
        return loan.value("overdue"_L1).toBool();
    case EndRole:
        return loan.value("end"_L1).toString();
    case EndedRole:
        return loan.value("ended"_L1).toString();
    default:
        return {};
    }
}

QHash<int, QByteArray> LoansView::roleNames() const {
    return {{LoanIdRole, "loanId"},     {BookIdRole, "bookId"},     {TitleRole, "title"}, {CopyRole, "copy"},
            {CopyNameRole, "copyName"}, {BorrowerRole, "borrower"}, {LentRole, "lent"},   {NoteRole, "note"},
            {DueRole, "due"},           {OverdueRole, "overdue"},   {EndRole, "end"},     {EndedRole, "ended"}};
}
