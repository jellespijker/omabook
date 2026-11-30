#pragma once

#include <QList>
#include <QString>
#include <QVariantList>
#include <functional>

#include "spacereplay.h"

class Library;

// Reading many operations of the change log, in as little memory as they take
// (#349). A log has some tens of operations to a book, so what one holds is
// what a sync holds:
//
// - each row is read once, as the database steps to it (a plain query keeps
//   every row of its answer beside what is made of them);
// - a name that many operations have (a space, a device, an author, a thing,
//   a field, a signer) is held once, and shared by all of them.
namespace LogRows {

// Calls `row` with each operation `sql` answers, in its order, each row by
// its parts in the order of SpaceOperation: space, device, seq, hlc, author,
// entity, id, field, value, signer, signature. For what folds the log as it
// reads it, and never holds it.
void each(const Library &library, const QString &sql, const QVariantList &values, const std::function<void(const SpaceOperation &)> &row);

// The same, all of them held.
[[nodiscard]] QList<SpaceOperation> read(const Library &library, const QString &sql, const QVariantList &values = {});

// The log as it is now, for as long as this lives: what is read of it in
// several goes is read of one log, whatever is written meanwhile. Nothing is
// to be written to the library while it does.
class Unchanging {
public:
    explicit Unchanging(const Library &library);
    ~Unchanging();
    Unchanging(const Unchanging &) = delete;
    Unchanging &operator=(const Unchanging &) = delete;
    Unchanging(Unchanging &&) = delete;
    Unchanging &operator=(Unchanging &&) = delete;

private:
    const Library &m_library; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived
};

} // namespace LogRows
