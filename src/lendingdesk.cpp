#include "lendingdesk.h"

#include <QJsonObject>
#include <QLocale>
#include <utility>

#include "library.h"
#include "loanops.h"
#include "papercopies.h"

using namespace Qt::StringLiterals;

namespace {

// The desktop's short way of writing a day, with the year in full, so that a
// day written so reads back as the same day.
[[nodiscard]] QString dayFormat() {
    QString format = QLocale().dateFormat(QLocale::ShortFormat);
    if (!format.contains("yyyy"_L1))
        format.replace("yy"_L1, "yyyy"_L1);
    return format;
}

// A day as a person types it in a form: written so, or as 2026-03-10.
[[nodiscard]] QDate dayOf(const QString &text) {
    const QString given = text.trimmed();
    if (const QDate iso = QDate::fromString(given, Qt::ISODate); iso.isValid())
        return iso;
    return QLocale().toDate(given, dayFormat());
}

} // namespace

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
    const auto copies = LoanOps::copies(*library, book);
    if (!copies)
        return {};
    const QDate day = today();
    QVariantList said;
    for (const LoanOps::Copy &copy : *copies) {
        QVariantList loans;
        for (const Loan &loan : copy.open)
            loans << loan.toJson(day).toVariantMap();
        said << QVariantMap{
            {"copy", copy.copy.id}, {"name", PaperCopies::nameOf(*library, copy.copy)}, {"home", loans.isEmpty()}, {"loans", loans}};
    }
    return said;
}

QVariantList LendingDesk::atHome(qint64 book) const {
    const Library *library = m_library();
    if (!library || book <= 0)
        return {};
    QVariantList said;
    for (const PaperCopy &copy : LoanOps::atHome(*library, book).value_or(QList<PaperCopy>()))
        said << QVariantMap{{"copy", copy.id}, {"name", PaperCopies::nameOf(*library, copy)}};
    return said;
}

QStringList LendingDesk::borrowers() const {
    const Library *library = m_library();
    return library ? LoanOps::borrowers(*library) : QStringList();
}

QVariantMap LendingDesk::loan(const QString &loan) const {
    const Library *library = m_library();
    if (!library)
        return {};
    const auto found = LoanOps::find(*library, loan);
    return found ? found->toJson(today()).toVariantMap() : QVariantMap();
}

bool LendingDesk::isDay(const QString &text) const { return dayOf(text).isValid(); }

QString LendingDesk::written(const QString &day) const { return QLocale().toString(QDate::fromString(day, Qt::ISODate), dayFormat()); }

QString LendingDesk::lend(qint64 copy, const QString &borrower, const QString &on, const QString &note, const QString &due) {
    const Library *library = m_library();
    if (!library)
        return noLibrary();
    return wrote(LoanOps::lend(
        *library, {.book = 0, .loan = {.copy = copy, .borrower = borrower, .lent = dayOf(on), .note = note.trimmed(), .due = dayOf(due)}}));
}

QString LendingDesk::takeBack(const QString &loan, const QString &day) {
    const Library *library = m_library();
    if (!library)
        return noLibrary();
    return wrote(LoanOps::takeBack(*library, loan, dayOf(day)));
}

QString LendingDesk::writeOff(const QString &loan, const QString &day) {
    const Library *library = m_library();
    if (!library)
        return noLibrary();
    return wrote(LoanOps::writeOff(*library, loan, dayOf(day)).transform([](const LoanOps::WrittenOff &written) { return written.loan; }));
}

QString LendingDesk::afterWriteOff(const QString &loan) const {
    const Library *library = m_library();
    if (!library)
        return {};
    const auto after = LoanOps::afterWriteOff(*library, loan);
    if (!after)
        return {};
    switch (*after) {
        using enum LoanOps::AfterWriteOff;
    case LoanOnly:
        return tr("The copy was removed from your library before: only its loan ends.");
    case KeepsCopies:
        return tr("The copy leaves your library; its library card stays with the book.");
    case KeepsFile:
        return tr("It is the book's only paper copy: the book stays in your library as an ebook.");
    case Wishlist:
        return tr("It is the book's only paper copy: the book stays in your library, on the wishlist.");
    }
    std::unreachable();
}

QString LendingDesk::correct(const QString &loan, const QString &borrower, const QString &lent, const QString &note, const QString &due) {
    const Library *library = m_library();
    if (!library)
        return noLibrary();
    return wrote(
        LoanOps::correct(*library, loan, {.borrower = borrower, .lent = dayOf(lent), .note = note, .due = dayOf(due), .ended = {}}));
}

QString LendingDesk::remove(const QString &loan) {
    const Library *library = m_library();
    if (!library)
        return noLibrary();
    return wrote(LoanOps::remove(*library, loan));
}

QString LendingDesk::noLibrary() { return tr("No library is open."); }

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
    const auto card = [&](const QString &key, qint64 copy, const QString &name, bool here) {
        QVariantList history;
        QStringList open;
        for (const Loan &loan : loans)
            if (keyOf(loan) == key && loan.copyHere == here) {
                history << loan.toJson(day).toVariantMap();
                if (loan.open())
                    open << loan.id;
            }
        return QVariantMap{{"copy", copy}, {"name", name},    {"here", here}, {"home", here && open.isEmpty()},
                           {"open", open}, {"loans", history}};
    };
    QVariantList cards;
    for (const PaperCopy &copy : PaperCopies::of(*library, book))
        cards << card(QString::number(copy.id), copy.id, PaperCopies::nameOf(*library, copy), true);
    QStringList gone;
    for (const Loan &loan : loans)
        if (!loan.copyHere && !gone.contains(keyOf(loan))) {
            gone << keyOf(loan);
            cards << card(keyOf(loan), loan.copy, {}, false);
        }
    return cards;
}
