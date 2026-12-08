#include "devicetake.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <algorithm>

#include "devicesaid.h"
#include "koreaderbooks.h"
#include "library.h"
#include "sendbook.h"

using namespace Qt::StringLiterals;

namespace {

// What was taken from devices before, by the device's own name for each
// mark, kept beside the library's database (device-taken.json) so one
// removed here isn't brought back by the next take.
class TakenBefore {
public:
    explicit TakenBefore(const Library &library) : m_file(QFileInfo(library.databasePath()).dir().filePath(u"device-taken.json"_s)) {
        QFile file(m_file);
        if (file.open(QIODevice::ReadOnly))
            m_taken = QJsonDocument::fromJson(file.readAll()).object();
    }

    [[nodiscard]] bool has(const QString &key) const { return m_taken.contains(key); }
    void add(const QString &key) { m_taken.insert(key, QDateTime::currentSecsSinceEpoch()); }

    void keep() const {
        QSaveFile file(m_file);
        if (file.open(QIODevice::WriteOnly)) {
            file.write(QJsonDocument(m_taken).toJson(QJsonDocument::Compact));
            std::ignore = file.commit(); // Not kept, a mark taken is found in the book and claimed the next time.
        }
    }

private:
    QString m_file;
    QJsonObject m_taken;
};

// The book the device read, and its file there when that is one of the library's.
struct Match {
    qint64 book = 0;
    std::optional<KoreaderBooks::File> file;
};

[[nodiscard]] Match match(const Library &library, KoreaderBooks &books, const DeviceSaid::Book &said) {
    if (!said.document.isEmpty())
        if (const auto file = books.find(said.document))
            return {.book = file->book, .file = file};
    if (!said.file.isEmpty())
        if (const qint64 book = library.bookWithHash(Library::hashFile(said.file)); book > 0)
            return {.book = book, .file = KoreaderBooks::File{.book = book, .format = said.format, .path = said.file}};
    if (said.title.isEmpty())
        return {};
    const QStringList keys = Library::entryKeys({}, {}, said.title, said.authors);
    const QList<Book> all = library.books();
    const auto same = std::ranges::find_if(all, [&](const Book &book) {
        return std::ranges::any_of(Library::entryKeys(book), [&](const QString &key) { return keys.contains(key); });
    });
    return same == all.end() ? Match{} : Match{.book = same->id, .file = std::nullopt};
}

[[nodiscard]] Annotation annotationOf(const DeviceSaid::Mark &mark) {
    const BookPlace place{.section = mark.section, .fraction = 0};
    Annotation annotation;
    annotation.kind = mark.kind;
    annotation.place = place;
    annotation.note = mark.note;
    annotation.created = mark.created;
    if (mark.kind == "bookmark") {
        annotation.text = mark.quote;
        return annotation;
    }
    annotation.setPassage({.from = place, .to = place, .quote = mark.quote, .before = {}, .after = {}});
    annotation.color = mark.color;
    // A margin note is listed by the start of its words, as one made in the reader is.
    if (mark.kind == "margin-note")
        annotation.text = mark.quote.simplified().left(200);
    return annotation;
}

// Whether the book has this one already: of its kind and moment, on the same words.
[[nodiscard]] bool hasAlready(const QList<Annotation> &here, const Annotation &made) {
    return std::ranges::any_of(here, [&](const Annotation &other) {
        const bool sameWords =
            made.kind == "bookmark" ? other.place.section == made.place.section : other.quote.simplified() == made.quote.simplified();
        return other.kind == made.kind && other.created == made.created && sameWords;
    });
}

void count(DeviceTake::Taken &taken, const QString &kind) {
    if (kind == "bookmark")
        ++taken.bookmarks;
    else if (kind == "margin-note")
        ++taken.notes;
    else
        ++taken.highlights;
}

// The place the device read to, when later than the book's. Of another file
// than the library's, the place is known only by how far through it is.
[[nodiscard]] bool takePlace(KoreaderBooks &books, const Library &library, const Match &found, const DeviceSaid::Book &said, bool dryRun) {
    if (said.percentage <= 0 || said.at <= library.progress(found.book).updated)
        return false;
    if (dryRun)
        return true;
    const KoreaderBooks::File file = found.file.value_or(
        KoreaderBooks::File{.book = found.book, .format = said.format, .path = library.formatPath(found.book, said.format)});
    return books.take(file, {.document = said.document,
                             .progress = found.file ? said.progress : QString(),
                             .percentage = said.percentage,
                             .device = u"e-reader"_s,
                             .deviceId = {},
                             .timestamp = said.at});
}

// Read, when it was finished on the device and isn't here; on the day the device last wrote of it.
[[nodiscard]] bool takeFinished(Library &library, const Book &book, const DeviceSaid::Book &said, bool dryRun) {
    if (!said.finished || book.status() == "read")
        return false;
    const QString day =
        book.finished.isEmpty() && said.at > 0 ? QDateTime::fromSecsSinceEpoch(said.at).date().toString(Qt::ISODate) : book.finished;
    return dryRun || library.setReading(book.id, u"read"_s, book.rating, day);
}

// What a book the library lacks is called: its title, else its file's name, else where it was read from.
[[nodiscard]] QString nameOf(const DeviceSaid::Book &said) {
    if (!said.title.isEmpty())
        return said.title;
    return said.file.isEmpty() ? said.from : QFileInfo(said.file).fileName();
}

class Taker {
public:
    Taker(Library &library, bool dryRun) : m_library(&library), m_books(library), m_before(library), m_dryRun(dryRun) {}

    void book(const DeviceSaid::Book &said, DeviceTake::Summary &summary) {
        const Match found = match(*m_library, m_books, said);
        const auto book = found.book > 0 ? m_library->book(found.book) : std::nullopt;
        if (!book) {
            summary.left << DeviceTake::Left{.from = said.from, .why = Failure(Failure::Code::NotInLibrary, {nameOf(said)})};
            return;
        }
        DeviceTake::Taken taken{.book = book->id,
                                .title = book->meta.title,
                                .from = said.from,
                                .highlights = 0,
                                .notes = 0,
                                .bookmarks = 0,
                                .place = false,
                                .finished = false};
        takeMarks(said, taken);
        taken.place = takePlace(m_books, *m_library, found, said, m_dryRun);
        taken.finished = takeFinished(*m_library, *book, said, m_dryRun);
        if (taken.highlights + taken.notes + taken.bookmarks > 0 || taken.place || taken.finished)
            summary.taken << taken;
    }

    void finish() const {
        if (!m_dryRun)
            m_before.keep();
    }

private:
    void takeMarks(const DeviceSaid::Book &said, DeviceTake::Taken &taken) {
        const QList<Annotation> here = m_library->annotations(taken.book);
        for (const DeviceSaid::Mark &mark : said.marks) {
            if (m_before.has(mark.key))
                continue;
            const Annotation made = annotationOf(mark);
            if (hasAlready(here, made)) {
                m_before.add(mark.key);
                continue;
            }
            if (!m_dryRun && m_library->storeAnnotation(taken.book, made).value_or(0) <= 0)
                continue;
            m_before.add(mark.key);
            count(taken, mark.kind);
        }
    }

    Library *m_library; // never null: what it was made with
    KoreaderBooks m_books;
    TakenBefore m_before;
    bool m_dryRun = false;
};

} // namespace

QJsonObject DeviceTake::Summary::toJson() const {
    QJsonArray books;
    for (const Taken &each : taken)
        books << QJsonObject{{"book", each.book},   {"title", each.title},         {"from", each.from},   {"highlights", each.highlights},
                             {"notes", each.notes}, {"bookmarks", each.bookmarks}, {"place", each.place}, {"finished", each.finished}};
    QJsonArray notTaken;
    for (const Left &each : left)
        notTaken << QJsonObject{{"from", each.from}, {"code", each.why.codeName()}, {"error", each.why.text()}};
    return {{"device", device}, {"dry_run", dryRun}, {"books", books}, {"not_taken", notTaken}};
}

std::expected<DeviceTake::Summary, Failure> DeviceTake::take(Library &library, const QString &folder, bool dryRun) {
    if (folder.isEmpty() || !QFileInfo(folder).isDir())
        return std::unexpected(Failure(Failure::Code::NoDeviceFolder, {folder}));
    Summary summary{.device = SendBook::deviceName(SendBook::deviceAt(folder)), .dryRun = dryRun, .taken = {}, .left = {}};
    const DeviceSaid::All said = DeviceSaid::under(folder);
    for (const DeviceSaid::Unread &each : said.unread)
        summary.left << Left{.from = each.from, .why = each.why};
    Taker taker(library, dryRun);
    for (const DeviceSaid::Book &book : said.books)
        taker.book(book, summary);
    taker.finish();
    return summary;
}
