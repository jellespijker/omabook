#include "bookrows.h"

#include <QJsonDocument>
#include <QSqlQuery>
#include <QSqlRecord>

#include <array>
#include <utility>

#include "bookmeta.h"

using namespace Qt::StringLiterals;

namespace {

// The columns a book is made of, in the order of the names below.
enum class Column : std::size_t {
    Id,
    Title,
    Authors,
    Series,
    SeriesIndex,
    Publisher,
    Language,
    Isbn,
    Published,
    Description,
    Tags,
    Path,
    Added,
    HasCover,
    Percent,
    Updated,
    Paper,
    Shelf,
    Rating,
    Finished,
    Identifiers,
    DetailsAt,
    ReadingAt,
    Count
};

constexpr std::array names{"id"_L1,       "title"_L1,     "authors"_L1,     "series"_L1,      "series_index"_L1, "publisher"_L1,
                           "language"_L1, "isbn"_L1,      "published"_L1,   "description"_L1, "tags"_L1,         "path"_L1,
                           "added"_L1,    "has_cover"_L1, "percent"_L1,     "updated"_L1,     "paper"_L1,        "shelf"_L1,
                           "rating"_L1,   "finished"_L1,  "identifiers"_L1, "details_at"_L1,  "reading_at"_L1};
static_assert(names.size() == std::to_underlying(Column::Count));

// Where each column is in an answer; -1 for one an older format doesn't have,
// which then reads as empty.
class Columns {
public:
    explicit Columns(const QSqlRecord &record) {
        for (std::size_t at = 0; at < names.size(); ++at)
            m_places.at(at) = record.indexOf(names.at(at));
    }

    [[nodiscard]] QVariant of(const QSqlQuery &row, Column column) const {
        const int place = m_places.at(std::to_underlying(column));
        return place < 0 ? QVariant() : row.value(place);
    }

private:
    std::array<int, names.size()> m_places{};
};

[[nodiscard]] Book bookFrom(const QSqlQuery &row, const Columns &columns) {
    const auto text = [&](Column column) { return columns.of(row, column).toString(); };
    const auto number = [&](Column column) { return columns.of(row, column).toLongLong(); };
    Book book;
    book.id = number(Column::Id);
    book.meta.title = text(Column::Title);
    book.meta.authors = BookMeta::splitAuthors(text(Column::Authors));
    book.meta.series = text(Column::Series);
    book.meta.seriesIndex = columns.of(row, Column::SeriesIndex).toDouble();
    book.meta.publisher = text(Column::Publisher);
    book.meta.language = text(Column::Language);
    book.meta.isbn = text(Column::Isbn);
    book.meta.published = text(Column::Published);
    book.meta.description = text(Column::Description);
    book.meta.tags = BookMeta::splitTags(text(Column::Tags));
    book.path = text(Column::Path);
    book.added = number(Column::Added);
    book.hasCover = columns.of(row, Column::HasCover).toBool();
    book.percent = columns.of(row, Column::Percent).toDouble();
    book.lastRead = number(Column::Updated);
    book.paper = columns.of(row, Column::Paper).toBool();
    book.shelf = text(Column::Shelf);
    book.rating = columns.of(row, Column::Rating).toInt();
    book.finished = text(Column::Finished);
    if (const QString identifiers = text(Column::Identifiers); !identifiers.isEmpty())
        book.identifiers = QJsonDocument::fromJson(identifiers.toUtf8()).object();
    book.detailsAt = number(Column::DetailsAt);
    book.readingAt = number(Column::ReadingAt);
    return book;
}

} // namespace

QString BookRows::select() {
    // Whether a book is paper is not a column of it: it has a paper copy (PaperCopies, ADR 0021).
    return u"SELECT books.*, progress.percent, progress.updated, "
           "EXISTS (SELECT 1 FROM paper_copies WHERE paper_copies.book_id = books.id) AS paper FROM books "
           "LEFT JOIN progress ON progress.book_id = books.id"_s;
}

QList<Book> BookRows::read(QSqlQuery answer, const std::function<bool(Book &book)> &keep) {
    const Columns columns(answer.record());
    QList<Book> books;
    while (answer.next()) {
        Book book = bookFrom(answer, columns);
        if (keep(book))
            books.append(std::move(book));
    }
    return books;
}
