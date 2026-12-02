#pragma once

#include <QLatin1StringView>
#include <QString>
#include <QVariant>
#include <array>
#include <cstdint>
#include <span>

#include "bookheld.h"
#include "library.h"

// What the shelf can be narrowed by, and whether a book passes it (BookListModel).
namespace ShelfFilter {

// Outside the shelf's model each goes by its name, in the settings and in the
// views; the names stand in the order of the kinds they name.
enum class Kind : std::uint8_t { Status, Held, Rating, Format, Language, Tag, Author, Series };
inline constexpr std::array names{QLatin1StringView("status"), QLatin1StringView("held"),     QLatin1StringView("rating"),
                                  QLatin1StringView("format"), QLatin1StringView("language"), QLatin1StringView("tag"),
                                  QLatin1StringView("author"), QLatin1StringView("series")};

// The value a filter has for the books that have none: no status, no series.
inline constexpr QLatin1StringView none{"-"};

// The language a book is filtered and counted under: one under either of its codes (#237).
[[nodiscard]] QString language(const Book &book);

// Whether a book passes one filter; which books are lent out is given for
// "held" to be "lent" (BookHeld::lent), and without it none is.
[[nodiscard]] bool passes(const Book &book, Kind kind, const QVariant &value, const BookHeld::LentOut &lent = {});

// The short, fixed list a filter of this kind can be set to, in the order it is
// thought of; empty for a kind whose values are those the books have.
[[nodiscard]] std::span<const QLatin1StringView> choices(Kind kind);

// A launcher is no book, so it is only ever found by the words on its
// cover: nothing that asks after a book's format, status or rating finds it.
[[nodiscard]] bool launcherMatches(const Book &launcher, const QString &query);

} // namespace ShelfFilter
