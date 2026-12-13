#include "bookheld.h"

#include <QDate>
#include <QHash>
#include <QString>
#include <algorithm>
#include <memory>
#include <utility>

#include "library.h"
#include "loans.h"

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

BookHeld::LentOut BookHeld::lent(const Library &library) {
    const auto out = std::make_shared<std::optional<QHash<qint64, LoanSummary>>>();
    return [&library, out](const Book &book) {
        // Lent out goes by no day: any will do, as only overdue does (#411).
        if (!*out)
            *out = Loans::summaries(library, QDate());
        return (*out)->value(book.id).lentOut();
    };
}

bool BookHeld::passes(const Book &book, Way way, const LentOut &lent) {
    switch (way) {
        using enum Way;
    case Digital:
        return !book.formats.isEmpty();
    case Paper:
        return book.paper;
    case Both:
        return !book.formats.isEmpty() && book.paper;
    case Wishlist:
        return book.held() == "none"_L1;
    case Lent:
        return lent && lent(book);
    }
    std::unreachable();
}
