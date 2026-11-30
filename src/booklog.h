#pragma once

#include <QHash>
#include <QString>

#include "spacereducer.h"

class Library;

// What the change log says of books, folded from their operations: of one book,
// or of every one in a single reading of the log (#355).
namespace BookLog {

// The book of this global id; empty when the log says nothing of it.
[[nodiscard]] ReducedBook reduced(const Library &library, const QString &globalId);

// When each detail of a book was last said, of those the log has a time for.
[[nodiscard]] QHash<QString, qint64> detailStamps(const ReducedBook &book);

// The same of every book, by its global id.
[[nodiscard]] QHash<QString, QHash<QString, qint64>> allDetailStamps(const Library &library);

} // namespace BookLog
