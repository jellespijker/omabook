// The library's books, or those a search finds (`omabook list`, the tool
// books_search). A search is given what the library knows beside the books
// themselves that a search here can ask: which are lent out (is:lent, #406),
// read from the loans only when the search asks it, and where the paper copies
// stand (spot:, #397), read from the spots likewise.

#include <QHash>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>

#include "bookheld.h"
#include "booklookups.h"
#include "bookrows.h"
#include "formats.h"
#include "library.h"
#include "spotsearch.h"

QList<Book> Library::books(const QString &query) const {
    QHash<qint64, QStringList> formats;
    for (QSqlQuery format = this->query("SELECT book_id, format FROM formats"); format.next();)
        formats[format.value(0).toLongLong()] << format.value(1).toString();

    const Book::Lookups lookups{.knows = {}, .noted = {}, .written = {}, .lent = BookHeld::lent(*this), .spots = SpotSearch::within(*this)};
    return BookRows::read(this->query(BookRows::select() + " ORDER BY books.id"), [&](Book &book) {
        book.formats = Formats::byPreference(formats.value(book.id));
        return query.isEmpty() || book.matches(query, lookups);
    });
}
