#include "bookheld.h"

#include <QString>
#include <algorithm>
#include <utility>

#include "library.h"

using namespace Qt::StringLiterals;

QString Book::held() const {
    if (formats.isEmpty())
        return paper ? "paper" : "none";
    return paper ? "both" : "digital";
}

std::optional<BookHeld::Way> BookHeld::named(QStringView name) {
    const auto *const found = std::ranges::find_if(names, [name](QLatin1StringView candidate) { return candidate == name; });
    return found == names.end() ? std::nullopt : std::optional(static_cast<Way>(found - names.begin()));
}

bool BookHeld::passes(const Book &book, Way way) {
    switch (way) {
        using enum Way;
    case Digital:
        return !book.formats.isEmpty();
    case Paper:
        return book.paper;
    case Wishlist:
        return book.held() == "none"_L1;
    }
    std::unreachable();
}
