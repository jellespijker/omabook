#include "isbnlookup.h"

#include <QRegularExpression>
#include <algorithm>

#include "bookidentity.h"
#include "booksetting.h"
#include "copyops.h"
#include "library.h"

namespace {

// Of what the catalogs answered, the one to take: the first that names the
// ISBN asked for itself, so an answer for that edition goes before one for
// the work, or for whatever a catalog that looked at no ISBN came up with;
// else the first, in the order the catalogs are listed.
[[nodiscard]] MetaCandidate taken(const QList<MetaCandidate> &candidates, const QString &isbn) {
    const auto named = std::ranges::find_if(
        candidates, [&isbn](const MetaCandidate &candidate) { return BookIdentity::isbn13(candidate.meta.isbn) == isbn; });
    return named == candidates.end() ? candidates.first() : *named;
}

// What the copy made of what was found carries: the ISBN asked for, and the
// year and the publisher the catalog gave, which are the edition's.
[[nodiscard]] CopyDetails editionOf(const IsbnLookup::Found &found) {
    static const QRegularExpression year(QStringLiteral("\\b(\\d{4})\\b"));
    return {.isbn = found.isbn,
            .edition = {},
            .year = year.match(found.candidate.meta.published).captured(1).toInt(),
            .publisher = found.candidate.meta.publisher,
            .note = {}};
}

} // namespace

std::expected<QString, Failure> IsbnLookup::isbn13(const QString &typed) {
    if (const auto isbn = BookIdentity::isbn13(typed))
        return *isbn;
    return std::unexpected(Failure(Failure::Code::NotAnIsbn, {typed.simplified()}));
}

QJsonObject IsbnLookup::Found::toJson() const {
    QJsonObject object{{"isbn", isbn}, {"candidate", candidate.toJson()}, {"new_book", mine.book == 0}};
    if (mine.book > 0) {
        object.insert("book", mine.book);
        object.insert("matched_by", BookMatch::describe(mine.how));
    }
    if (copy > 0)
        object.insert("copy", copy);
    return object;
}

std::expected<IsbnLookup::Found, Failure> IsbnLookup::find(const Library &library, const QString &isbn, const Catalogs &catalogs) {
    const auto asked = isbn13(isbn);
    if (!asked)
        return std::unexpected(asked.error());
    BookMeta details;
    details.isbn = *asked;
    BookOps::LookUp answer = catalogs ? catalogs(details) : BookOps::lookUp(library, Book{.meta = details}, false);
    if (!answer.error.isEmpty())
        return std::unexpected(Failure::said(answer.error));
    // A book needs a title, so an answer without one is none.
    answer.candidates.removeIf([](const MetaCandidate &candidate) { return candidate.meta.title.trimmed().isEmpty(); });
    if (answer.candidates.isEmpty())
        return std::unexpected(answer.problems.isEmpty() ? Failure(Failure::Code::IsbnUnknown, {*asked})
                                                         : Failure(Failure::Code::IsbnNotLookedUp, {*asked, answer.problems.join(' ')}));
    Found found{.isbn = *asked, .candidate = taken(answer.candidates, *asked), .mine = {}, .problems = answer.problems};
    // The library's own book is found by the ISBN asked for, then by the title and authors the catalog gave.
    BookMeta known = found.candidate.meta;
    known.isbn = *asked;
    found.mine = BookMatch::find(library, {BookMatch::Known{.gid = {}, .meta = known, .identifiers = {}}}).first();
    for (const PaperCopy &copy : PaperCopies::of(library, found.mine.book))
        if (found.copy == 0 && copy.details.isbn == *asked)
            found.copy = copy.id;
    return found;
}

QJsonObject IsbnLookup::Added::toJson() const {
    return {{"isbn", isbn}, {"book", book}, {"new_book", newBook}, {"copy", copy.toJson()}, {"title", title}};
}

std::expected<IsbnLookup::Added, Failure> IsbnLookup::add(Library &library, const Found &found, Again again) {
    if (found.copy > 0 && again == Again::No)
        return std::unexpected(
            Failure(Failure::Code::IsbnCopyThere, {found.isbn, QString::number(found.mine.book), QString::number(found.copy)}));
    const CopyDetails edition = editionOf(found);
    if (found.mine.book > 0) {
        const auto copy = CopyOps::add(library, found.mine.book, CopyOps::Said::of(edition));
        if (!copy)
            return std::unexpected(copy.error());
        const auto book = library.book(found.mine.book);
        return Added{.isbn = found.isbn, .book = copy->book, .newBook = false, .copy = *copy, .title = book ? book->meta.title : QString()};
    }
    // The ISBN, the catalog's or the one asked for, is not the new book's own, nor are the edition's year and publisher.
    BookMeta meta = found.candidate.meta;
    meta.isbn.clear();
    meta.published.clear();
    meta.publisher.clear();
    const auto book = BookSetting::addEntry(library, meta, true, false);
    if (!book)
        return std::unexpected(book.error());
    QList<PaperCopy> copies = PaperCopies::of(library, book->id);
    if (copies.isEmpty())
        return std::unexpected(Failure(Failure::Code::LibraryUnwritable, {QString()}));
    const auto copy = CopyOps::change(library, copies.first().id, CopyOps::Said::of(edition));
    if (!copy)
        return std::unexpected(copy.error());
    copies.first() = *copy;
    if (found.candidate.coverUrl.isValid()) {
        // Only the picture is taken: a candidate that says nothing else changes nothing else. A cover that
        // can't be had is no reason to say the book was not added.
        MetaCandidate cover;
        cover.coverUrl = found.candidate.coverUrl;
        QString unsaid;
        std::ignore = BookOps::applyCandidate(library, book->id, cover, &unsaid);
    }
    return Added{.isbn = found.isbn, .book = book->id, .newBook = true, .copy = copies.first(), .title = book->meta.title};
}
