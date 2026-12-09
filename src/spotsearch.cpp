#include "spotsearch.h"

#include <QHash>
#include <QList>
#include <QSet>
#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

#include "library.h"
#include "papercopies.h"
#include "spots.h"

namespace {

// What a search reads of the spots, once, and what it has worked out of them.
struct Read {
    std::optional<SpotTree> tree;
    QList<std::pair<qint64, QString>> placed; // each copy that stands somewhere: its book, and the spot it stands in
    QHash<QString, QSet<qint64>> books;       // by the words asked: the books with a copy in what they name
};

[[nodiscard]] QSet<qint64> booksIn(const SpotTree &tree, const QList<std::pair<qint64, QString>> &placed, const QString &said) {
    const QList<Spot> named = tree.named(said);
    QSet<qint64> books;
    for (const auto &[book, spot] : placed)
        if (std::ranges::any_of(named, [&tree, &spot](const Spot &asked) { return tree.within(spot, asked.id); }))
            books.insert(book);
    return books;
}

} // namespace

SpotSearch::Within SpotSearch::within(const Library &library) {
    const auto read = std::make_shared<Read>();
    return [&library, read](const Book &book, const QString &said) {
        if (!read->tree) {
            const SpotTree &tree = read->tree.emplace(library);
            for (const PaperCopy &copy : PaperCopies::all(library))
                if (!copy.details.spot.isEmpty())
                    read->placed.append({copy.book, tree.standing(copy.details.spot)});
        }
        auto found = read->books.find(said);
        if (found == read->books.end() && read->tree)
            found = read->books.insert(said, booksIn(*read->tree, read->placed, said));
        return found != read->books.end() && found->contains(book.id);
    };
}
