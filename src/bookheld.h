#pragma once

#include <QLatin1StringView>
#include <QStringView>
#include <array>
#include <cstdint>
#include <functional>
#include <optional>

struct Book;
class Library;

// How a book is held (Book::held): as a file, on paper, both, or neither when
// it is only known of; and the filter over it, which the shelf's "held" and a
// search's "is:" both ask. Lent out is one more way (#376): a book of which a
// paper copy is out, which the book itself doesn't say, so whoever asks hands
// in what the loans say (lent()).
namespace BookHeld {

// The ways a book can be asked for by how it is held, in the order they are
// thought of. Outside this module each goes by its name; the names stand in
// the order of the ways they name. A book held both ways passes Digital and
// Paper, and Both, which asks for the two at once as held() names it (#402).
enum class Way : std::uint8_t { Digital, Paper, Both, Wishlist, Lent };
inline constexpr std::array names{QLatin1StringView("digital"), QLatin1StringView("paper"), QLatin1StringView("both"),
                                  QLatin1StringView("wishlist"), QLatin1StringView("lent")};

// The way a name stands for, as it is written here, or nothing when it names none.
[[nodiscard]] std::optional<Way> named(QStringView name);

// Whether a book is lent out (LoanSummary::lentOut).
using LentOut = std::function<bool(const Book &book)>;
// What the library's loans say of that, read once, when first asked. It must
// not outlive the library, and says what the loans were when it was first asked.
[[nodiscard]] LentOut lent(const Library &library);

// Whether a book is held this way: it has a file, there is a copy on a real
// shelf, it has both, it is only known of, or a copy is lent out. Without `lent` no book is.
[[nodiscard]] bool passes(const Book &book, Way way, const LentOut &lent = {});

} // namespace BookHeld
