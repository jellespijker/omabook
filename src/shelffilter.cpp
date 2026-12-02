#include "shelffilter.h"

#include <QStringList>
#include <algorithm>
#include <array>
#include <utility>

#include "bookheld.h"
#include "languagecode.h"
#include "searchfold.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] bool hasStatus(const Book &book, const QString &wanted) {
    if (wanted == "unread"_L1)
        return book.status() != "read"_L1 && book.status() != "reading"_L1;
    if (wanted == ShelfFilter::none)
        return book.status().isEmpty();
    return book.status() == wanted;
}

// A filter that names no way a book is held asks for the wishlist, as it did before the rule was the library's (#392).
[[nodiscard]] bool isHeld(const Book &book, const QString &wanted, const BookHeld::LentOut &lent) {
    return BookHeld::passes(book, BookHeld::named(wanted).value_or(BookHeld::Way::Wishlist), lent);
}

// The short, fixed lists a filter can be set to, in the order they are thought of.
constexpr std::array statusChoices{"reading"_L1, "to-read"_L1, "read"_L1, "unread"_L1};
constexpr std::array ratingChoices{"5"_L1, "4"_L1, "3"_L1, "2"_L1, "1"_L1};

// Whether `wanted` is among a book's values of a kind, or asks for none and it has none.
[[nodiscard]] bool among(const QStringList &values, const QString &wanted) {
    return wanted == ShelfFilter::none ? values.isEmpty() : values.contains(wanted, Qt::CaseInsensitive);
}

[[nodiscard]] QStringList only(const QString &value) { return value.isEmpty() ? QStringList() : QStringList{value}; }

// A filter kept from before may name a language by its other code (#237).
[[nodiscard]] bool written(const Book &book, const QString &wanted) {
    if (wanted == ShelfFilter::none)
        return book.meta.language.isEmpty();
    return ShelfFilter::language(book).compare(LanguageCode::twoLetter(wanted), Qt::CaseInsensitive) == 0;
}

} // namespace

QString ShelfFilter::language(const Book &book) { return LanguageCode::twoLetter(book.meta.language); }

bool ShelfFilter::passes(const Book &book, Kind kind, const QVariant &value, const BookHeld::LentOut &lent) {
    const QString wanted = value.toString();
    switch (kind) {
        using enum Kind;
    case Status:
        return hasStatus(book, wanted);
    case Held:
        return isHeld(book, wanted, lent);
    case Rating:
        return book.rating >= value.toInt();
    case Format:
        return book.formats.contains(wanted, Qt::CaseInsensitive);
    case Language:
        return written(book, wanted);
    case Tag:
        return among(book.meta.tags, wanted);
    case Author:
        return among(book.meta.authors, wanted);
    case Series:
        return among(only(book.meta.series), wanted);
    }
    std::unreachable();
}

std::span<const QLatin1StringView> ShelfFilter::choices(Kind kind) {
    switch (kind) {
        using enum Kind;
    case Status:
        return statusChoices;
    case Held:
        return BookHeld::names;
    case Rating:
        return ratingChoices;
    default:
        return {};
    }
}

bool ShelfFilter::launcherMatches(const Book &launcher, const QString &query) {
    const QString words = launcher.meta.title + "\n" + launcher.meta.authorText();
    return std::ranges::all_of(query.split(' ', Qt::SkipEmptyParts),
                               [&words](const QString &word) { return !word.contains(':') && SearchFold::contains(words, word); });
}
