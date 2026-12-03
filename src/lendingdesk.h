#pragma once

#include <QDate>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <functional>
#include <optional>

#include "loans.h"

class Library;

// The loans of one's paper copies as the window shows them, and lending and
// taking a copy back from it (#376): where a book is shown, how much of it is
// lent out (the one LoanSummary the pill, the spine and the carousel word),
// its copies with the loan each has open, and the names lent to before. Every
// rule is the loans module's; this only asks it, on the day it is today.
//
// It is where "today" enters loans in the window: the clock's day unless one
// is set. The summaries of all books are read once and kept until the library
// changes or a loan is written here; a write asks the shelf to look again
// (lent), as a loan changes no row of the library (ADR 0022).
class LendingDesk : public QObject {
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(LendingDesk)
    // Goes up whenever what is lent out may read otherwise, for what shows it.
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    // The day lending and taking back default to, as 2026-03-10.
    Q_PROPERTY(QString today READ todayText NOTIFY changed)

public:
    using LibraryOf = std::function<Library *()>;
    explicit LendingDesk(LibraryOf library, QObject *parent = nullptr);
    ~LendingDesk() override = default;

    [[nodiscard]] int revision() const noexcept { return m_revision; }
    // The day asked about: the one set, else the clock's.
    [[nodiscard]] QDate today() const;
    [[nodiscard]] QString todayText() const { return today().toString(Qt::ISODate); }
    // A day of one's own in place of the clock's; an invalid one gives the clock back.
    void setToday(QDate day);

    // How much of a book is lent out today (LoanSummary::toJson): "state" is
    // "home", "some_out", "all_out" or "overdue", with "copies", "out",
    // "since" and "overdue" (days as 2026-03-10). Never a borrower's name.
    Q_INVOKABLE QVariantMap summary(qint64 book);
    // A book's paper copies in the order they were added: {"copy" (its
    // number), "home" (whether it is in the house), "loan" (the loan it has
    // open, as Loan::toJson today, when it is out)}.
    Q_INVOKABLE QVariantList copies(qint64 book) const;
    // A book's library cards (#377): one per paper copy it has, in the order
    // they were added, then one per copy it had that is gone but has loans.
    // Each is {"copy" (its number, 0 for one never here), "here", "home"
    // (here and not out), "open" (the id of the loan it has open, or
    // nothing), "loans" (every loan of it, in the order lent, as
    // Loan::toJson today)}.
    Q_INVOKABLE QVariantList cards(qint64 book) const;
    // The names lent to, each once, in the order of the alphabet.
    Q_INVOKABLE QStringList borrowers() const;
    // Whether text is a day as these take it: 2026-03-10.
    Q_INVOKABLE bool isDay(const QString &text) const;

    // Lends the copy; a due day may be empty. Why not, in the window's words,
    // or nothing when it was lent.
    Q_INVOKABLE QString lend(qint64 copy, const QString &borrower, const QString &on, const QString &note, const QString &due);
    // The loan's copy came back on the day; why not, or nothing.
    Q_INVOKABLE QString takeBack(const QString &loan, const QString &day);

    // The library changed, or another one is open: read again when asked.
    void forget();

signals:
    void changed();
    // A loan was written here: the shelf looks again.
    void lent();

private:
    [[nodiscard]] const QHash<qint64, LoanSummary> &summaries();
    // After a write: what it says, and everyone told.
    [[nodiscard]] QString wrote(const std::expected<Loan, Failure> &written);

    LibraryOf m_library;
    std::optional<QDate> m_today;
    std::optional<QHash<qint64, LoanSummary>> m_summaries;
    int m_revision = 0;
};
