#pragma once

#include <QString>
#include <functional>

struct Book;
class Library;

// `spot:` in a search (#397): the books with a paper copy that stands in the
// spot the words name, or in any spot under it, so that `spot:Study` finds
// what is in the study's cabinets too. A book doesn't carry where its copies
// stand, so whoever searches hands it in, as it hands in which are lent out
// (BookHeld::lent); without it no book is found by a spot.
namespace SpotSearch {

// Whether a book has a copy in what the words name (SpotTree::named).
using Within = std::function<bool(const Book &book, const QString &said)>;
// What the library's spots and copies say of that: read when first asked,
// and each spot asked for worked out once. It must not outlive the library,
// and says what the spots were when it was first asked.
[[nodiscard]] Within within(const Library &library);

} // namespace SpotSearch
