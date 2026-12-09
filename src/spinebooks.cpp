#include "spinebooks.h"

#include <optional>
#include <utility>

#include "asread.h"
#include "bookops.h"
#include "copyops.h"
#include "library.h"
#include "papercopies.h"

using namespace Qt::StringLiterals;

namespace {

using Scans::Finding;

// The author as printed is one name, or none.
[[nodiscard]] QStringList authorsOf(const Scans::SpineRead &spine) {
    const QString author = spine.author.simplified();
    return author.isEmpty() ? QStringList() : QStringList{author};
}

// What a catalog adds to a book made from a spine: only what it says of the
// work as a whole and that nothing on the spine said otherwise.
[[nodiscard]] MetaCandidate addedOf(const MetaCandidate &taken) {
    MetaCandidate added;
    added.source = taken.source;
    added.meta.description = taken.meta.description;
    added.meta.language = taken.meta.language;
    added.coverUrl = taken.coverUrl;
    return added;
}

// Asks the catalogs for the book by its title and author, and gives the new
// book the one work's description, cover and language when exactly one
// agrees with both. Whether it gave any; the catalogs that could not answer.
[[nodiscard]] std::pair<bool, QStringList> catalogued(Library &library, qint64 book, const Scans::SpineRead &spine,
                                                      const IsbnLookup::Catalogs &catalogs) {
    // A title alone is not enough to be sure of (#370): a catalog is asked only with an author read.
    const QStringList authors = authorsOf(spine);
    if (authors.isEmpty())
        return {false, {}};
    BookMeta details;
    details.title = spine.title.simplified();
    details.authors = authors;
    const BookOps::LookUp answer = catalogs ? catalogs(details) : BookOps::lookUp(library, Book{.meta = details}, false);
    if (!answer.error.isEmpty())
        return {false, {answer.error}};
    QList<BookMeta> answers;
    for (const MetaCandidate &candidate : answer.candidates)
        answers << candidate.meta;
    const auto agreed = ScanDecision::agreeing({.title = details.title, .authors = authors}, answers, answer.problems.isEmpty());
    if (!agreed)
        return {false, answer.problems};
    const MetaCandidate added = addedOf(answer.candidates.at(*agreed));
    if (added.meta.description.isEmpty() && added.meta.language.isEmpty() && !added.coverUrl.isValid())
        return {false, answer.problems};
    // A cover that can't be had is no reason to say the book was not added.
    QString unsaid;
    const bool given = BookOps::applyCandidate(library, book, added, &unsaid);
    return {given, answer.problems};
}

} // namespace

std::expected<ScanDecision::Known, Finding::Why> SpineBooks::known(const Library &library, const Scans::SpineRead &spine) {
    const QString title = spine.title.simplified();
    if (title.isEmpty())
        return std::unexpected(Finding::Why::Unread);
    if (spine.partly)
        return std::unexpected(Finding::Why::Partly);
    const QStringList authors = authorsOf(spine);
    // Which new book it is, among those the library has not: by its title and author, as two computers tell a book without a file.
    return ScanDecision::Known{.book = AsRead::mine(library, title, authors),
                               .work = Library::entryKeys({}, {}, title, authors).value(0, u"spine:"_s + title)};
}

std::expected<SpineBooks::Made, Failure> SpineBooks::add(Library &library, const Scans::SpineRead &spine, qint64 book, const QString &spot,
                                                         const IsbnLookup::Catalogs &catalogs) {
    const CopyOps::Said there{
        .isbn = {}, .edition = {}, .publisher = {}, .note = {}, .year = {}, .spot = spot.isEmpty() ? std::nullopt : std::optional(spot)};
    if (book > 0) {
        const auto copy = CopyOps::add(library, book, there);
        if (!copy)
            return std::unexpected(copy.error());
        const auto mine = library.book(book);
        return Made{.added = {.isbn = {}, .book = book, .newBook = false, .copy = *copy, .title = mine ? mine->meta.title : QString()},
                    .catalog = false,
                    .problems = {}};
    }
    auto made = AsRead::add(library, spine.title, authorsOf(spine));
    if (!made)
        return std::unexpected(made.error());
    if (!spot.isEmpty()) {
        const auto placed = CopyOps::change(library, made->copy.id, there);
        if (!placed)
            return std::unexpected(placed.error());
        made->copy = *placed;
    }
    const auto [catalog, problems] = catalogued(library, made->book, spine, catalogs);
    return Made{.added = *std::move(made), .catalog = catalog, .problems = problems};
}
