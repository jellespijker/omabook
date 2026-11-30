#pragma once

#include <QList>
#include <QString>

#include <functional>

#include "library.h"

class QSqlQuery;

// The books table, with each book's reading, as Book values. A library is read
// by every command and every change of the shelf, so the columns of an answer
// are found once, by name, and every row of it is then read by their numbers.
namespace BookRows {

// Asks for every book with its reading; a condition or an order may follow.
[[nodiscard]] QString select();

// The books an answer of select() holds, from its next row on, each without
// its formats; `keep` says which of them are wanted.
[[nodiscard]] QList<Book> read(QSqlQuery answer, const std::function<bool(Book &book)> &keep);

} // namespace BookRows
