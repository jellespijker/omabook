#include "asread.h"

#include "bookmatch.h"
#include "booksetting.h"
#include "curation.h"
#include "library.h"

qint64 AsRead::mine(const Library &library, const QString &title, const QStringList &authors) {
    BookMeta read;
    read.title = title.simplified();
    read.authors = authors;
    if (!authors.isEmpty())
        return BookMatch::find(library, {BookMatch::Known{.gid = {}, .meta = read, .identifiers = {}}}).first().book;
    // No author to tell two books of one title apart by: only a title the library has once names a book.
    const QString key = Curation::titleKey(read.title);
    qint64 only = 0;
    for (const Book &book : library.books()) {
        if (key.isEmpty() || Curation::titleKey(book.meta.title) != key)
            continue;
        if (only > 0)
            return 0;
        only = book.id;
    }
    return only;
}

std::expected<IsbnLookup::Added, Failure> AsRead::add(Library &library, const QString &title, const QStringList &authors) {
    BookMeta read;
    read.title = title.simplified();
    read.authors = authors;
    if (read.title.isEmpty())
        return std::unexpected(Failure(Failure::Code::BookNeedsTitle));
    const auto book = BookSetting::addEntry(library, read, true, false);
    if (!book)
        return std::unexpected(book.error());
    const QList<PaperCopy> copies = PaperCopies::of(library, book->id);
    if (copies.isEmpty())
        return std::unexpected(Failure(Failure::Code::LibraryUnwritable, {QString()}));
    return IsbnLookup::Added{.isbn = {}, .book = book->id, .newBook = true, .copy = copies.first(), .title = book->meta.title};
}
