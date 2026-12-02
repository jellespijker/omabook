#pragma once

#include <QLatin1StringView>
#include <QStringView>
#include <array>
#include <cstdint>
#include <optional>

struct Book;

// How a book is held (Book::held): as a file, on paper, both, or neither when
// it is only known of; and the filter over it, which the shelf's "held" and a
// search's "is:" both ask.
namespace BookHeld {

// The ways a book can be asked for by how it is held, in the order they are
// thought of. Outside this module each goes by its name; the names stand in
// the order of the ways they name. A book held both ways passes two of them.
enum class Way : std::uint8_t { Digital, Paper, Wishlist };
inline constexpr std::array names{QLatin1StringView("digital"), QLatin1StringView("paper"), QLatin1StringView("wishlist")};

// The way a name stands for, as it is written here, or nothing when it names none.
[[nodiscard]] std::optional<Way> named(QStringView name);

// Whether a book is held this way: it has a file, there is a copy on a real
// shelf, or it is only known of.
[[nodiscard]] bool passes(const Book &book, Way way);

} // namespace BookHeld
