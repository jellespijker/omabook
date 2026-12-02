#pragma once

#include <QString>
#include <QStringList>
#include <expected>

#include "failure.h"
#include "isbnlookup.h"

class Library;

// A book taken as it was read or typed, with no catalog asked (#398): the
// rule that the reading is trusted (#369). What a person types of a finding,
// and what a reader reads off a spine (#385), is a book of the library's when
// it has one of that title, and else becomes a new book exactly as given.
namespace AsRead {

// The library's own book of that title by those authors, by the rules it
// finds a book by everywhere (BookMatch: its sure matches only), and 0 when
// it has none. With no author given, the book of that title when the library
// has exactly one.
[[nodiscard]] qint64 mine(const Library &library, const QString &title, const QStringList &authors);

// A new book as read: the title and the authors as given and nothing else, in
// no collection, with one paper copy. Refused without a title (BookNeedsTitle).
[[nodiscard]] std::expected<IsbnLookup::Added, Failure> add(Library &library, const QString &title, const QStringList &authors);

} // namespace AsRead
