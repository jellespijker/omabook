#pragma once

#include <QAbstractListModel>
#include <QDate>
#include <QList>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <array>
#include <cstdint>

#include "loans.h"

class Backend;

// The Loans view's rows (#378): every loan of the library, one a row, with
// the book's title and which of its copies it is when the book has (or had)
// more than one. Opens on the loans still out; `ended` adds the ones that
// ended. Sorted by a column, and narrowed to one borrower. Every rule (which
// loans are out, which are a borrower's, what overdue is, renaming) is the
// loans module's; this only asks it, on the day it is given, which the view
// takes from the window's lending desk (LendingDesk::today).
class LoansView : public QAbstractListModel {
    Q_OBJECT
    // The Backend whose library it is. Not called `backend`, so a view can
    // bind it to the window's `backend` without meaning this property.
    Q_PROPERTY(QObject *source READ backend WRITE setBackend NOTIFY backendChanged)
    // The day asked about, as 2026-03-10: what is overdue on it.
    Q_PROPERTY(QString day READ dayText WRITE setDay NOTIFY askedChanged)
    // The ended loans too, not only those still out.
    Q_PROPERTY(bool ended READ ended WRITE setEnded NOTIFY askedChanged)
    // Only this borrower's loans; everyone's when empty.
    Q_PROPERTY(QString borrower READ borrower WRITE setBorrower NOTIFY askedChanged)
    // The column sorted by: "book", "copy", "borrower", "lent", "where", "due" or "returned".
    Q_PROPERTY(QString sort READ sort NOTIFY askedChanged)
    // Whether a loan shown is of a book with more than one copy: only then is
    // there a copy to say, and a column for it.
    Q_PROPERTY(bool copies READ copies NOTIFY changed)
    Q_PROPERTY(bool descending READ descending NOTIFY askedChanged)
    Q_PROPERTY(int count READ count NOTIFY changed)
    // The names lent to, each once, in the order of the alphabet.
    Q_PROPERTY(QStringList borrowers READ borrowers NOTIFY changed)

public:
    // Qt's roles are ints, handed to data() and roleNames() as such.
    enum Role : std::uint16_t { // NOLINT(cppcoreguidelines-use-enum-class): see above
        LoanIdRole = Qt::UserRole + 1,
        BookIdRole,
        TitleRole,
        CopyRole,
        CopyNameRole,
        BorrowerRole,
        LentRole,
        NoteRole,
        DueRole,
        OverdueRole,
        EndRole,
        EndedRole,
    };

    explicit LoansView(QObject *parent = nullptr);
    ~LoansView() override = default;
    LoansView(const LoansView &) = delete;
    LoansView &operator=(const LoansView &) = delete;
    LoansView(LoansView &&) = delete;
    LoansView &operator=(LoansView &&) = delete;

    [[nodiscard]] QObject *backend() const;
    void setBackend(QObject *backend);
    [[nodiscard]] QString dayText() const { return m_day.toString(Qt::ISODate); }
    void setDay(const QString &day);
    [[nodiscard]] bool ended() const noexcept { return m_ended; }
    void setEnded(bool ended);
    [[nodiscard]] QString borrower() const { return m_borrower; }
    void setBorrower(const QString &borrower);
    [[nodiscard]] QString sort() const;
    [[nodiscard]] bool descending() const noexcept { return m_descending; }
    [[nodiscard]] int count() const { return static_cast<int>(m_rows.size()); }
    [[nodiscard]] bool copies() const noexcept { return m_copies; }
    [[nodiscard]] QStringList borrowers() const { return Loans::borrowers(m_loans); }

    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    // Sorts by the column; by the one sorted by already, the other way round.
    Q_INVOKABLE void sortBy(const QString &column);
    // Every loan of `from` becomes one of `to`, and a `to` in use is thereby
    // the same borrower. The view then shows `to` where it showed `from`. Why
    // not, in the window's words, or nothing when it was done.
    Q_INVOKABLE QString renameBorrower(const QString &from, const QString &to);
    // The loans read again, as after a change.
    Q_INVOKABLE void refresh();

signals:
    void backendChanged();
    void askedChanged();
    void changed();

private:
    // The columns sorted by, in the order the view shows them, and each one's name there.
    enum class Sort : std::uint8_t { Book, Copy, Borrower, Lent, Where, Due, Returned };
    static constexpr std::array<QLatin1StringView, 7> sortNames{QLatin1StringView("book"),  QLatin1StringView("copy"),
                                                                QLatin1StringView("borrower"), QLatin1StringView("lent"),
                                                                QLatin1StringView("where"), QLatin1StringView("due"),
                                                                QLatin1StringView("returned")};

    struct Row {
        Loan loan;
        QString title;
        int copy = 0; // its place among the book's copies, from 1; 0 when the book has one, -1 for one no longer here
        QString copyName; // what that copy is called, of one here
    };
    // The rows of the loans read, as asked for.
    void arrange();
    [[nodiscard]] QList<Row> rowsOf(const QList<Loan> &loans) const;

    QPointer<Backend> m_backend;
    QDate m_day;
    bool m_ended = false;
    QString m_borrower;
    Sort m_sort = Sort::Lent;
    bool m_descending = false;
    QList<Loan> m_loans;
    QList<Row> m_rows;
    bool m_copies = false;
};
