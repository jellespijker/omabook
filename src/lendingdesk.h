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
// taking a copy back from it (#376), or writing it off (#407): where a book
// is shown, how much of it is lent out (the one LoanSummary the pill, the spine and the carousel word),
// its copies with the loans each has open, and the names lent to before; and
// putting a loan right or taking it out of the history (#411). Every rule is
// the loans module's; this only asks it, on the day it is today.
//
// It is where "today" enters loans in the window: the clock's day unless one
// is set; and where a day typed in a form is read, in the desktop's way of
// writing one or as 2026-03-10. Every write goes through LoanOps, as the
// command line's do. The summaries of all books are read once and kept until
// the library changes or a loan is written here; a write asks the shelf to
// look again (lent), as a loan changes no row of the library (ADR 0022).
class LendingDesk : public QObject {
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(LendingDesk)
    // Goes up whenever what is lent out may read otherwise, for what shows it.
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    // The day lending and taking back default to, as 2026-03-10 (written() writes it for a form).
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
    // A book's paper copies in the order they were added (LoanOps::copies):
    // {"copy" (its number), "home" (whether it is in the house), "loans" (the
    // loans it has open, as Loan::toJson today, in the order lent: more than
    // one when two computers each lent it while apart)}.
    Q_INVOKABLE QVariantList copies(qint64 book) const;
    // Of those, the ones at home, which a lending chooses from (LoanOps::atHome): {"copy"}.
    Q_INVOKABLE QVariantList atHome(qint64 book) const;
    // A book's library cards (#377): one per paper copy it has, in the order
    // they were added, then one per copy it had that is gone but has loans.
    // Each is {"copy" (its number, 0 for one never here), "here", "home"
    // (here and not out), "open" (the ids of the loans it has open, in the
    // order lent), "loans" (every loan of it, in the order lent, as
    // Loan::toJson today)}.
    Q_INVOKABLE QVariantList cards(qint64 book) const;
    // The names lent to, each once, in the order of the alphabet.
    Q_INVOKABLE QStringList borrowers() const;
    // The loan called so, as Loan::toJson today; nothing when there is none.
    Q_INVOKABLE QVariantMap loan(const QString &loan) const;
    // Whether text is a day as these take it: in the desktop's short way of
    // writing one, with the year in full (10-03-2026 in Dutch), or as 2026-03-10.
    Q_INVOKABLE bool isDay(const QString &text) const;
    // A day kept as 2026-03-10, written so: what the forms start with.
    Q_INVOKABLE QString written(const QString &day) const;

    // Lends the copy; a due day may be empty. Why not, in the window's words,
    // or nothing when it was lent.
    Q_INVOKABLE QString lend(qint64 copy, const QString &borrower, const QString &on, const QString &note, const QString &due);
    // The loan's copy came back on the day; why not, or nothing.
    Q_INVOKABLE QString takeBack(const QString &loan, const QString &day);
    // The loan's copy is not coming back, as of the day (#407): the loan ends
    // as written off and the copy leaves the library, as one operation
    // (LoanOps::writeOff). Why not, or nothing.
    Q_INVOKABLE QString writeOff(const QString &loan, const QString &day);
    // What writing the loan off will do, said before it is done (#419;
    // LoanOps::afterWriteOff): the copy leaves, and of the book's last copy
    // whether the book stays as an ebook or goes on the wishlist. Nothing for
    // a loan there isn't.
    Q_INVOKABLE QString afterWriteOff(const QString &loan) const;
    // What was recorded of a loan, put right: who, the day it was lent, where,
    // and the day it is due back (none when empty). Why not, or nothing.
    Q_INVOKABLE QString correct(const QString &loan, const QString &borrower, const QString &lent, const QString &note, const QString &due);
    // A loan entered by mistake taken out of the history; why not, or nothing.
    Q_INVOKABLE QString remove(const QString &loan);

    // Why nothing is lent, taken back or put right while no library is open:
    // the window's own words, as it is the window that has none (#411).
    [[nodiscard]] static QString noLibrary();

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
