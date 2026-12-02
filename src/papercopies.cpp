#include "papercopies.h"

#include <QSqlQuery>
#include <QUuid>
#include <QVariant>
#include <tuple>
#include <utility>

#include "changelog.h"
#include "hlc.h"
#include "library.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

// What a copy is in `global_ids`, and will be in the change log.
[[nodiscard]] QString entity() { return u"copy"_s; }

[[nodiscard]] PaperCopy copyFrom(const QSqlQuery &row) {
    return {.id = row.value(0).toLongLong(), .book = row.value(1).toLongLong(), .added = row.value(2).toLongLong()};
}

[[nodiscard]] bool isPaper(const Library &library, qint64 book) {
    return ChangeLog::query(library, u"SELECT 1 FROM paper_copies WHERE book_id = ? LIMIT 1"_s, {book}).next();
}

// The id a book's first copy takes on every computer.
[[nodiscard]] QString firstId(const Library &library, qint64 book) {
    const QString ofBook = Spaces::bookId(library, book);
    return ofBook.isEmpty() ? QString() : u"p:"_s + ofBook;
}

// Names a copy just made: by its book when it is the book's first and that
// name was never a copy's here, else by a name of its own.
void name(const Library &library, const PaperCopy &copy, bool first) {
    const QString derived = first ? firstId(library, copy.book) : QString();
    const bool free = !derived.isEmpty() && Spaces::localId(library, entity(), derived) == 0;
    Spaces::setGlobalId(library, entity(), copy.id, free ? derived : u"p:"_s + QUuid::createUuid().toString(QUuid::WithoutBraces));
}

// A book that became paper, or stopped being it, says something new of its
// reading: stamped, so the change log writes the book's `paper` as it always did.
void stamp(const Library &library, qint64 book, std::optional<qint64> at) {
    ChangeLog::setReadingAt(library, book, at ? Hlc::seconds(*at) : Spaces::wallSeconds(library));
}

// A copy of the book, written and named; `first` when the book had none.
[[nodiscard]] std::expected<PaperCopy, Failure> made(const Library &library, qint64 book, bool first) {
    PaperCopy copy{.book = book, .added = Spaces::wallSeconds(library)};
    const auto id = ChangeLog::insert(library, u"INSERT INTO paper_copies (book_id, added) VALUES (?, ?)"_s, {book, copy.added});
    if (!id)
        return std::unexpected(Failure(Failure::Code::LibraryUnwritable, {id.error()}));
    copy.id = *id;
    name(library, copy, first);
    return copy;
}

} // namespace

QJsonObject PaperCopy::toJson() const { return {{"id", id}, {"book", book}, {"added", added}}; }

QStringList PaperCopies::step() {
    // What can be taken again by a library that has it, as every step: the
    // mark itself is seen to by fromMarks, which looks whether it is still there.
    return {u"CREATE TABLE IF NOT EXISTS paper_copies (id INTEGER PRIMARY KEY AUTOINCREMENT, "
            "book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE, added INTEGER NOT NULL DEFAULT 0)"_s,
            u"CREATE INDEX IF NOT EXISTS paper_copies_book ON paper_copies(book_id)"_s,
            u"INSERT OR REPLACE INTO library_state (key, value) VALUES ('name_paper_copies', 1)"_s};
}

void PaperCopies::fromMarks(const Library &library) {
    if (!ChangeLog::query(library, u"SELECT 1 FROM pragma_table_info('books') WHERE name = 'paper'"_s).next())
        return;
    ChangeLog::exec(library, u"INSERT INTO paper_copies (book_id, added) SELECT id, added FROM books WHERE paper <> 0 "
                             "AND id NOT IN (SELECT book_id FROM paper_copies) ORDER BY id"_s);
    ChangeLog::exec(library, u"ALTER TABLE books DROP COLUMN paper"_s);
}

void PaperCopies::nameMigrated(const Library &library) {
    QList<PaperCopy> unnamed;
    for (QSqlQuery row = ChangeLog::query(library,
                                          u"SELECT id, book_id, added FROM paper_copies WHERE id NOT IN "
                                          "(SELECT local_id FROM global_ids WHERE entity = ?) ORDER BY id"_s,
                                          {entity()});
         row.next();)
        unnamed << copyFrom(row);
    for (const PaperCopy &copy : std::as_const(unnamed))
        name(library, copy, true);
}

QList<PaperCopy> PaperCopies::of(const Library &library, qint64 book) {
    QList<PaperCopy> copies;
    for (QSqlQuery row = ChangeLog::query(library, u"SELECT id, book_id, added FROM paper_copies WHERE book_id = ? ORDER BY id"_s, {book});
         row.next();)
        copies << copyFrom(row);
    return copies;
}

std::optional<PaperCopy> PaperCopies::copy(const Library &library, qint64 id) {
    QSqlQuery row = ChangeLog::query(library, u"SELECT id, book_id, added FROM paper_copies WHERE id = ?"_s, {id});
    return row.next() ? std::optional(copyFrom(row)) : std::nullopt;
}

QString PaperCopies::globalId(const Library &library, qint64 id) { return Spaces::globalId(library, entity(), id); }

std::expected<PaperCopy, Failure> PaperCopies::add(const Library &library, qint64 book, std::optional<qint64> at) {
    // The book's first copy or not is read before it is written: at once.
    const Library::Batch batch(library);
    if (!batch.begun())
        return std::unexpected(Failure(Failure::Code::LibraryBusy));
    if (!library.book(book))
        return std::unexpected(Failure(Failure::Code::NoSuchBook, {QString::number(book)}));
    const bool first = !isPaper(library, book);
    auto copy = made(library, book, first);
    if (copy && first)
        stamp(library, book, at);
    return copy;
}

std::expected<PaperCopy, Failure> PaperCopies::remove(const Library &library, qint64 id) {
    const Library::Batch batch(library);
    if (!batch.begun())
        return std::unexpected(Failure(Failure::Code::LibraryBusy));
    const auto found = copy(library, id);
    if (!found)
        return std::unexpected(Failure(Failure::Code::NoSuchCopy, {QString::number(id)}));
    if (!ChangeLog::exec(library, u"DELETE FROM paper_copies WHERE id = ?"_s, {id}))
        return std::unexpected(Failure(Failure::Code::LibraryUnwritable, {QString()}));
    if (!isPaper(library, found->book))
        stamp(library, found->book, std::nullopt);
    return *found;
}

void PaperCopies::asSaid(const Library &library, qint64 book, bool paper) {
    if (paper && !isPaper(library, book))
        std::ignore = made(library, book, true); // a library that can't be written says so at the writes around this one
}

void PaperCopies::carry(const Library &library, qint64 keep, qint64 other) {
    ChangeLog::exec(library, u"UPDATE paper_copies SET book_id = ? WHERE book_id = ?"_s, {keep, other});
}

// The yes or no of a book, as `omabook set --paper`, the window's tick and a
// sync with a computer that knows no copies say it: yes of a book with no copy
// makes one, no removes those it has.
bool Library::setPaper(qint64 id, bool paper, std::optional<qint64> at) {
    const Batch batch(*this);
    if (paper == isPaper(*this, id))
        return true;
    if (paper)
        return PaperCopies::add(*this, id, at).has_value();
    stamp(*this, id, at);
    return ChangeLog::exec(*this, u"DELETE FROM paper_copies WHERE book_id = ?"_s, {id});
}
