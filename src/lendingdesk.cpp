#include "lendingdesk.h"

#include <QJsonObject>
#include <algorithm>
#include <utility>

#include "library.h"
#include "papercopies.h"

LendingDesk::LendingDesk(LibraryOf library, QObject *parent) : QObject(parent), m_library(std::move(library)) {}

QDate LendingDesk::today() const {
    return m_today.value_or(QDate::currentDate()); // the window is where a loan's "today" is read from the clock
}

void LendingDesk::setToday(QDate day) {
    m_today = day.isValid() ? std::optional(day) : std::nullopt;
    forget();
}

void LendingDesk::forget() {
    m_summaries.reset();
    ++m_revision;
    emit changed();
}

const QHash<qint64, LoanSummary> &LendingDesk::summaries() {
    if (!m_summaries) {
        const Library *library = m_library();
        m_summaries = library ? Loans::summaries(*library, today()) : QHash<qint64, LoanSummary>();
    }
    return *m_summaries;
}

QVariantMap LendingDesk::summary(qint64 book) { return summaries().value(book).toJson().toVariantMap(); }

QVariantList LendingDesk::copies(qint64 book) const {
    const Library *library = m_library();
    if (!library || book <= 0)
        return {};
    const QDate day = today();
    const QList<Loan> open = Loans::out(Loans::ofBook(Loans::all(*library), book));
    QVariantList copies;
    for (const PaperCopy &copy : PaperCopies::of(*library, book)) {
        QVariantMap one{{"copy", copy.id}, {"home", true}};
        // The earliest, when two computers each lent it while apart.
        const auto loan = std::ranges::find_if(open, [&copy](const Loan &loan) { return loan.copyHere && loan.copy == copy.id; });
        if (loan != open.cend()) {
            one.insert("home", false);
            one.insert("loan", loan->toJson(day).toVariantMap());
        }
        copies << one;
    }
    return copies;
}

QStringList LendingDesk::borrowers() const {
    const Library *library = m_library();
    return library ? Loans::borrowers(Loans::all(*library)) : QStringList();
}

bool LendingDesk::isDay(const QString &text) const { return QDate::fromString(text.trimmed(), Qt::ISODate).isValid(); }

QString LendingDesk::lend(qint64 copy, const QString &borrower, const QString &on, const QString &note, const QString &due) {
    const Library *library = m_library();
    if (!library)
        return Failure(Failure::Code::NoSuchCopy, {QString::number(copy)}).text();
    return wrote(Loans::lend(*library, {.copy = copy,
                                        .borrower = borrower,
                                        .lent = QDate::fromString(on.trimmed(), Qt::ISODate),
                                        .note = note.trimmed(),
                                        .due = QDate::fromString(due.trimmed(), Qt::ISODate)}));
}

QString LendingDesk::takeBack(const QString &loan, const QString &day) {
    const Library *library = m_library();
    if (!library)
        return Failure(Failure::Code::NoSuchLoan, {loan}).text();
    return wrote(Loans::takeBack(*library, loan, QDate::fromString(day.trimmed(), Qt::ISODate)));
}

QString LendingDesk::wrote(const std::expected<Loan, Failure> &written) {
    if (!written)
        return written.error().text();
    forget();
    emit lent();
    return {};
}

QVariantList LendingDesk::cards(qint64 book) const {
    const Library *library = m_library();
    if (!library || book <= 0)
        return {};
    const QDate day = today();
    const QList<Loan> loans = Loans::ofBook(Loans::all(*library), book);
    // A copy's loans go on its card: by its number when it is or was here,
    // else by what it is called everywhere.
    const auto keyOf = [](const Loan &loan) { return loan.copy > 0 ? QString::number(loan.copy) : loan.copyId; };
    const auto card = [&](const QString &key, qint64 copy, bool here) {
        QVariantList history;
        QString open;
        for (const Loan &loan : loans)
            if (keyOf(loan) == key && loan.copyHere == here) {
                history << loan.toJson(day).toVariantMap();
                if (loan.open() && open.isEmpty())
                    open = loan.id;
            }
        return QVariantMap{{"copy", copy}, {"here", here}, {"home", here && open.isEmpty()}, {"open", open}, {"loans", history}};
    };
    QVariantList cards;
    for (const PaperCopy &copy : PaperCopies::of(*library, book))
        cards << card(QString::number(copy.id), copy.id, true);
    QStringList gone;
    for (const Loan &loan : loans)
        if (!loan.copyHere && !gone.contains(keyOf(loan))) {
            gone << keyOf(loan);
            cards << card(keyOf(loan), loan.copy, false);
        }
    return cards;
}
