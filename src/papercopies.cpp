#include "papercopies.h"

#include <QLocale>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>
#include <array>
#include <tuple>
#include <utility>

#include "bookidentity.h"
#include "changelog.h"
#include "changelogcopies.h"
#include "hlc.h"
#include "library.h"
#include "spaces.h"
#include "spots.h"

using namespace Qt::StringLiterals;

namespace {

// What a copy is in `global_ids`, and in the change log.
[[nodiscard]] QString entity() { return u"copy"_s; }

// A copy's columns, in the order copyFrom reads them.
constexpr auto columns = "id, book_id, added, isbn, edition, year, publisher, note, spot"_L1;
// What sets a copy apart, each a column of its own, with what a column says when nothing was said.
constexpr std::array detailColumns{
    std::pair{"isbn"_L1, "TEXT NOT NULL DEFAULT ''"_L1}, std::pair{"edition"_L1, "TEXT NOT NULL DEFAULT ''"_L1},
    std::pair{"year"_L1, "INTEGER NOT NULL DEFAULT 0"_L1}, std::pair{"publisher"_L1, "TEXT NOT NULL DEFAULT ''"_L1},
    std::pair{"note"_L1, "TEXT NOT NULL DEFAULT ''"_L1}, std::pair{"spot"_L1, "TEXT NOT NULL DEFAULT ''"_L1}};
constexpr int latestYear = 9999;

[[nodiscard]] PaperCopy copyFrom(const QSqlQuery &row) {
    return {.id = row.value(0).toLongLong(),
            .book = row.value(1).toLongLong(),
            .added = row.value(2).toLongLong(),
            .details = {.isbn = row.value(3).toString(),
                        .edition = row.value(4).toString(),
                        .year = row.value(5).toInt(),
                        .publisher = row.value(6).toString(),
                        .note = row.value(7).toString(),
                        .spot = row.value(8).toString()}};
}

// The details as they are kept: the ISBN as its 13 digits, the words without
// the blanks around them. Refused when the ISBN or the year is none.
[[nodiscard]] std::expected<CopyDetails, Failure> kept(const CopyDetails &details) {
    CopyDetails tidy{.isbn = details.isbn.simplified(),
                     .edition = details.edition.simplified(),
                     .year = details.year,
                     .publisher = details.publisher.simplified(),
                     .note = details.note.simplified(),
                     .spot = details.spot.trimmed()};
    if (!tidy.isbn.isEmpty()) {
        const auto isbn = BookIdentity::isbn13(tidy.isbn);
        if (!isbn)
            return std::unexpected(Failure(Failure::Code::NotAnIsbn, {tidy.isbn}));
        tidy.isbn = *isbn;
    }
    if (tidy.year < 0 || tidy.year > latestYear)
        return std::unexpected(Failure(Failure::Code::NotAYear, {QString::number(tidy.year)}));
    return tidy;
}

// The values of a copy's columns after its number: its book, when it was added, and its details.
[[nodiscard]] QVariantList valuesOf(qint64 book, qint64 added, const CopyDetails &details) {
    return {book, added, details.isbn, details.edition, details.year, details.publisher, details.note, details.spot};
}

[[nodiscard]] bool isPaper(const Library &library, qint64 book) {
    return ChangeLog::query(library, u"SELECT 1 FROM paper_copies WHERE book_id = ? LIMIT 1"_s, {book}).next();
}

// Names a copy just made: `derived`, the name a book's first copy takes,
// when it has one to take and that was never a copy's here, else a name of
// its own.
void name(const Library &library, const PaperCopy &copy, const QString &derived) {
    const bool free = !derived.isEmpty() && Spaces::localId(library, entity(), derived) == 0;
    Spaces::setGlobalId(library, entity(), copy.id, free ? derived : u"p:"_s + QUuid::createUuid().toString(QUuid::WithoutBraces));
}

// The name a copy added to a book takes when it is the book's first: none
// when the log has a copy by it from another computer, which this is not.
[[nodiscard]] QString firstFree(const Library &library, qint64 book) {
    const QString derived = PaperCopies::firstId(library, book);
    return ChangeLogCopies::knows(library, derived) ? QString() : derived;
}

// A book that became paper, or stopped being it, says something new of its
// reading: stamped, so the change log writes the book's `paper` as it always did.
void stamp(const Library &library, qint64 book, std::optional<qint64> at) {
    ChangeLog::setReadingAt(library, book, at ? Hlc::seconds(*at) : Spaces::wallSeconds(library));
}

// A copy of the book, written and named; `first` when the book had none.
[[nodiscard]] std::expected<PaperCopy, Failure> made(const Library &library, qint64 book, bool first, const CopyDetails &details = {}) {
    PaperCopy copy{.book = book, .added = Spaces::wallSeconds(library), .details = details};
    const auto id = ChangeLog::insert(
        library, u"INSERT INTO paper_copies (book_id, added, isbn, edition, year, publisher, note, spot) VALUES (?, ?, ?, ?, ?, ?, ?, ?)"_s,
        valuesOf(book, copy.added, details));
    if (!id)
        return std::unexpected(Failure(Failure::Code::LibraryUnwritable, {id.error()}));
    copy.id = *id;
    name(library, copy, first ? firstFree(library, book) : QString());
    return copy;
}

// One removed on purpose: marked, for the log to say so to one's other
// computers (ChangeLogCopies). A copy that goes with its book is not: the
// book's own removal says that, and a computer that kept the book keeps them.
void sayRemoved(const Library &library, qint64 id) {
    ChangeLog::exec(library, u"INSERT OR IGNORE INTO log_dirty VALUES ('copy_removed', ?)"_s, {id});
}

} // namespace

QJsonObject PaperCopy::toJson() const {
    return {{"id", id},
            {"book", book},
            {"added", added},
            {"isbn", details.isbn},
            {"edition", details.edition},
            {"year", details.year},
            {"publisher", details.publisher},
            {"note", details.note},
            {"spot", details.spot}};
}

QStringList PaperCopies::step() {
    // What can be taken again by a library that has it, as every step: the
    // mark itself is seen to by fromMarks, which looks whether it is still there.
    return {u"CREATE TABLE IF NOT EXISTS paper_copies (id INTEGER PRIMARY KEY AUTOINCREMENT, "
            "book_id INTEGER NOT NULL REFERENCES books(id) ON DELETE CASCADE, added INTEGER NOT NULL DEFAULT 0)"_s,
            u"CREATE INDEX IF NOT EXISTS paper_copies_book ON paper_copies(book_id)"_s,
            u"INSERT OR REPLACE INTO library_state (key, value) VALUES ('name_paper_copies', 1)"_s};
}

QStringList PaperCopies::loggedStep() {
    constexpr auto counted = "UPDATE library_state SET value = value + 1 WHERE key = 'books'"_L1;
    QStringList statements = step();
    for (const auto &[when, row] : {std::pair{u"INSERT"_s, u"NEW"_s}, std::pair{u"UPDATE"_s, u"NEW"_s}, std::pair{u"DELETE"_s, u"OLD"_s}}) {
        const QString on = u"CREATE TRIGGER IF NOT EXISTS paper_copies_%1_%2 AFTER %3 ON paper_copies BEGIN "_s;
        statements << on.arg(when.toLower(), u"dirty"_s, when) + u"INSERT OR IGNORE INTO log_dirty VALUES ('copy', %1.id); END"_s.arg(row)
                   << on.arg(when.toLower(), u"counted"_s, when) + counted + u"; END"_s;
    }
    // The copies there are already are no write the triggers saw: counted here, so the log takes them in on opening.
    return statements << QString(counted);
}

QStringList PaperCopies::detailsStep() { return {}; }

void PaperCopies::withDetails(const Library &library) {
    QStringList there;
    for (QSqlQuery column = ChangeLog::query(library, u"SELECT name FROM pragma_table_info('paper_copies')"_s); column.next();)
        there << column.value(0).toString();
    for (const auto &[name, kind] : detailColumns)
        if (!there.isEmpty() && !there.contains(name))
            ChangeLog::exec(library, u"ALTER TABLE paper_copies ADD COLUMN %1 %2"_s.arg(name, kind));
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
                                          u"SELECT %1 FROM paper_copies WHERE id NOT IN "
                                          "(SELECT local_id FROM global_ids WHERE entity = ?) ORDER BY id"_s.arg(columns),
                                          {entity()});
         row.next();)
        unnamed << copyFrom(row);
    // Each is the one copy its book was marked for, whatever the log has of it from another computer.
    for (const PaperCopy &copy : std::as_const(unnamed))
        name(library, copy, firstId(library, copy.book));
}

QList<PaperCopy> PaperCopies::of(const Library &library, qint64 book) {
    QList<PaperCopy> copies;
    for (QSqlQuery row = ChangeLog::query(library, u"SELECT %1 FROM paper_copies WHERE book_id = ? ORDER BY id"_s.arg(columns), {book});
         row.next();)
        copies << copyFrom(row);
    return copies;
}

QList<PaperCopy> PaperCopies::all(const Library &library) {
    QList<PaperCopy> copies;
    for (QSqlQuery row = ChangeLog::query(library, u"SELECT %1 FROM paper_copies ORDER BY id"_s.arg(columns)); row.next();)
        copies << copyFrom(row);
    return copies;
}

std::optional<PaperCopy> PaperCopies::copy(const Library &library, qint64 id) {
    QSqlQuery row = ChangeLog::query(library, u"SELECT %1 FROM paper_copies WHERE id = ?"_s.arg(columns), {id});
    return row.next() ? std::optional(copyFrom(row)) : std::nullopt;
}

QString PaperCopies::globalId(const Library &library, qint64 id) { return Spaces::globalId(library, entity(), id); }

QString PaperCopies::firstId(const Library &library, qint64 book) {
    const QString ofBook = Spaces::bookId(library, book);
    return ofBook.isEmpty() ? QString() : u"p:"_s + ofBook;
}

qint64 PaperCopies::numberOf(const Library &library, const QString &globalId) { return Spaces::localId(library, entity(), globalId); }

QString PaperCopies::nameOf(const Library &library, const PaperCopy &copy) {
    if (!copy.details.edition.isEmpty())
        return copy.details.edition;
    if (!copy.details.note.isEmpty())
        return copy.details.note;
    // Where it stands, by the name of its spot (#396).
    if (const auto spot = copy.details.spot.isEmpty() ? std::nullopt : SpotTree(library).spot(copy.details.spot))
        return spot->name;
    QSqlQuery before = ChangeLog::query(library, u"SELECT COUNT(*) FROM paper_copies WHERE book_id = ? AND id < ?"_s, {copy.book, copy.id});
    // "Copy 2", in the desktop's digits where the window has set them (#419).
    return PaperCopy::tr("Copy %1").arg(QLocale().toString(before.next() ? before.value(0).toLongLong() + 1 : 1));
}

std::expected<PaperCopy, Failure> PaperCopies::add(const Library &library, qint64 book, std::optional<qint64> at,
                                                   const CopyDetails &details) {
    const auto said = kept(details);
    if (!said)
        return std::unexpected(said.error());
    // The book's first copy or not is read before it is written: at once.
    const Library::Batch batch(library);
    if (!batch.begun())
        return std::unexpected(Failure(Failure::Code::LibraryBusy));
    if (!library.book(book))
        return std::unexpected(Failure(Failure::Code::NoSuchBook, {QString::number(book)}));
    const bool first = !isPaper(library, book);
    auto copy = made(library, book, first, *said);
    if (copy && first)
        stamp(library, book, at);
    return copy;
}

std::expected<PaperCopy, Failure> PaperCopies::change(const Library &library, qint64 id, const CopyDetails &details) {
    const auto said = kept(details);
    if (!said)
        return std::unexpected(said.error());
    const Library::Batch batch(library);
    if (!batch.begun())
        return std::unexpected(Failure(Failure::Code::LibraryBusy));
    auto found = copy(library, id);
    if (!found)
        return std::unexpected(Failure(Failure::Code::NoSuchCopy, {QString::number(id)}));
    if (found->details == *said)
        return *found;
    if (!ChangeLog::exec(library, u"UPDATE paper_copies SET isbn = ?, edition = ?, year = ?, publisher = ?, note = ?, spot = ? WHERE id = ?"_s,
                         {said->isbn, said->edition, said->year, said->publisher, said->note, said->spot, id}))
        return std::unexpected(Failure(Failure::Code::LibraryUnwritable, {QString()}));
    found->details = *said;
    return *found;
}

std::expected<PaperCopy, Failure> PaperCopies::remove(const Library &library, qint64 id, std::optional<qint64> at) {
    const Library::Batch batch(library);
    if (!batch.begun())
        return std::unexpected(Failure(Failure::Code::LibraryBusy));
    const auto found = copy(library, id);
    if (!found)
        return std::unexpected(Failure(Failure::Code::NoSuchCopy, {QString::number(id)}));
    if (!ChangeLog::exec(library, u"DELETE FROM paper_copies WHERE id = ?"_s, {id}))
        return std::unexpected(Failure(Failure::Code::LibraryUnwritable, {QString()}));
    sayRemoved(library, id);
    if (!isPaper(library, found->book))
        stamp(library, found->book, at);
    return *found;
}

void PaperCopies::asSaid(const Library &library, qint64 book, bool paper) {
    if (!paper || isPaper(library, book))
        return;
    // A book the log has copies of (one's other computer's, or this one's from before it was removed here)
    // has those again, each as it is called; of any other, the yes makes its first.
    const QList<Said> logged = ChangeLogCopies::of(library, book).copies;
    for (const Said &said : logged)
        take(library, said);
    if (logged.isEmpty())
        std::ignore = made(library, book, true); // a library that can't be written says so at the writes around this one
}

bool PaperCopies::hears(const Library &library, qint64 book) {
    if (isPaper(library, book))
        return false;
    const ChangeLogCopies::Of logged = ChangeLogCopies::of(library, book);
    return !logged.copies.isEmpty() || (!logged.any && numberOf(library, firstId(library, book)) == 0);
}

bool PaperCopies::heard(const Library &library, qint64 book) {
    const bool hears = PaperCopies::hears(library, book);
    asSaid(library, book, hears);
    return hears && isPaper(library, book);
}

void PaperCopies::carry(const Library &library, qint64 keep, qint64 other) {
    ChangeLog::exec(library, u"UPDATE paper_copies SET book_id = ? WHERE book_id = ?"_s, {keep, other});
}

bool PaperCopies::take(const Library &library, const Said &said) {
    const qint64 number = numberOf(library, said.id);
    const QVariantList values = valuesOf(said.book, said.added, said.details);
    if (const auto here = number > 0 ? copy(library, number) : std::nullopt)
        return (here->book != said.book || here->added != said.added || here->details != said.details)
               && ChangeLog::exec(library,
                                  u"UPDATE paper_copies SET book_id = ?, added = ?, isbn = ?, edition = ?, year = ?, publisher = ?, "
                                  "note = ?, spot = ? WHERE id = ?"_s,
                                  values + QVariantList{number});
    // One that was here before (its book was removed here, say) lives again as the copy it was.
    if (number > 0)
        return ChangeLog::exec(
            library,
            u"INSERT INTO paper_copies (id, book_id, added, isbn, edition, year, publisher, note, spot) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"_s,
            QVariantList{number} + values);
    const auto id = ChangeLog::insert(
        library, u"INSERT INTO paper_copies (book_id, added, isbn, edition, year, publisher, note, spot) VALUES (?, ?, ?, ?, ?, ?, ?, ?)"_s,
        values);
    if (id)
        Spaces::setGlobalId(library, entity(), *id, said.id);
    return id.has_value();
}

bool PaperCopies::drop(const Library &library, const QString &globalId) {
    const qint64 number = numberOf(library, globalId);
    return number > 0 && copy(library, number) && ChangeLog::exec(library, u"DELETE FROM paper_copies WHERE id = ?"_s, {number});
}

// The yes or no of a book, as `omabook set --paper`, the window's tick and a
// sync with a computer that knows no copies say it: yes of a book with no copy
// makes one, no removes those it has.
bool Library::setPaper(qint64 id, bool paper, std::optional<qint64> at) {
    const Batch batch(*this);
    if (paper == isPaper(*this, id))
        return true;
    stamp(*this, id, at);
    // Yes: the copies the log has of it (it just came from one's other computer, or was removed here), else its first.
    if (paper) {
        PaperCopies::asSaid(*this, id, true);
        return isPaper(*this, id);
    }
    for (const PaperCopy &copy : PaperCopies::of(*this, id))
        sayRemoved(*this, copy.id);
    return ChangeLog::exec(*this, u"DELETE FROM paper_copies WHERE book_id = ?"_s, {id});
}
