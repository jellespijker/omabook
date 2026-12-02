#pragma once

#include <QString>
#include <QVariantList>
#include <QtTypes>
#include <expected>
#include <optional>

struct Progress;
class Library;
class Person;
class QSqlQuery;
class Statements;

// The transactional outbox (ADR 0001): every write to a table that travels
// goes through ChangeLog inside a transaction, which updates the row, appends
// the operation(s) to `ops` and records the resulting `library_state`
// counters. On opening, writes that bypassed the log are caught by those
// counters and turned into operations.
class ChangeLog {
public:
    // Re-entrancy guard while ChangeLog or SpaceReplay is writing the tables.
    class Scope {
    public:
        Scope() noexcept;
        ~Scope();
        Scope(const Scope &) = delete;
        Scope &operator=(const Scope &) = delete;
        Scope(Scope &&) = delete;
        Scope &operator=(Scope &&) = delete;
    };

    struct Entry {
        QString space;
        QString entity;
        QString id;
        QString field;
        QString value;
        std::optional<qint64> hlc;
    };

    // Writes the initial baseline when the library has no personal space yet,
    // or reconciles any writes that bypassed the log since the last open. The
    // baseline is written as a snapshot (Compaction::holdInSnapshot, #54):
    // the same operations, values and times, without a signature each.
    static void open(const Library &library);
    static void writeBaseline(const Library &library);
    static void reconcile(const Library &library);

    // Called at the end of a write or batch transaction to append operations
    // for any travelling rows that changed in that transaction.
    static void afterWrite(const Library &library);

    // Appends one operation in `entry` (ticking the library's HLC when
    // `entry.hlc` is not given) and updates `seen`.
    static void append(const Library &library, const Entry &entry);
    // The same, signed by `signer` in place of the library's person: a
    // person this computer was before pairing made it another, handing its
    // membership of a shared space over (#50).
    static void append(const Library &library, const Entry &entry, const Person &signer);
    [[nodiscard]] static qint64 internId(const Library &library, const QString &name);

    // Records the current `library_state` counters as seen by the log.
    static void markLogged(const Library &library);

    // Single write path for rows that travel: each mutates the row and
    // records its operation(s) in the same transaction.
    static void syncCollectionAt(const Library &library, qint64 collectionId, qint64 hlc);
    static bool setProgress(Library &library, qint64 bookId, const Progress &progress);
    static bool setDetailsAt(Library &library, qint64 bookId, qint64 at);
    // Stamps what is said of the book's reading with this time, in seconds, and
    // changes nothing else of the row: what is said itself is not a column of
    // it (a paper copy, PaperCopies). The write is logged as any of the row is.
    static bool setReadingAt(const Library &library, qint64 bookId, qint64 seconds);
    static void recordRemoval(const Library &library, const QString &key, qint64 removedAt, bool baseline = false);

    // Narrow SQL access for ChangeLog, SpaceReplay and Replication.
    [[nodiscard]] static QSqlQuery query(const Library &library, const QString &sql, const QVariantList &values = {});
    static bool exec(const Library &library, const QString &sql, const QVariantList &values = {});
    [[nodiscard]] static std::expected<qint64, QString> insert(const Library &library, const QString &sql, const QVariantList &values = {});
    // The same, for what runs for every row of a library: each statement prepared once (#104).
    [[nodiscard]] static Statements &statements(const Library &library);

private:
    // Signed by `person`; unsigned, its author this computer, without one.
    static void appendAs(const Library &library, const Entry &entry, const Person *person);
};
