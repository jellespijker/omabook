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

#include "koreaderbooks.h"
#include "koreaderdocument.h"
#include "koreadersidecar.h"
#include "library.h"
#include "sendbook.h"

using namespace Qt::StringLiterals;

namespace {

using KoreaderSidecar::Mark;
using KoreaderSidecar::Sidecar;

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

// The book a sidecar is of, and the file of it KOReader read, when that is the library's.
struct Match {
    qint64 book = 0;
    std::optional<KoreaderBooks::File> file;
};

// The book's file beside its sidecar: KOReader names `<name>.sdr` for `<name>.<format>`.
[[nodiscard]] QString bookBeside(const QString &sidecar, const QString &format) {
    const QString folder = QFileInfo(sidecar).absolutePath();
    return folder.chopped(4) + u'.' + format;
}

[[nodiscard]] Match match(const Library &library, KoreaderBooks &books, const Sidecar &sidecar, const QString &path) {
    if (!sidecar.document.isEmpty())
        if (const auto file = books.find(sidecar.document))
            return {.book = file->book, .file = file};
    const QString beside = bookBeside(path, sidecar.format);
    if (QFileInfo::exists(beside))
        if (const qint64 book = library.bookWithHash(Library::hashFile(beside)); book > 0)
            return {.book = book, .file = KoreaderBooks::File{.book = book, .format = sidecar.format, .path = beside}};
    if (sidecar.title.isEmpty())
        return {};
    const QStringList keys = Library::entryKeys({}, {}, sidecar.title, sidecar.authors);
    const QList<Book> all = library.books();
    const auto same = std::ranges::find_if(all, [&](const Book &book) {
        return std::ranges::any_of(Library::entryKeys(book), [&](const QString &key) { return keys.contains(key); });
    });
    return same == all.end() ? Match{} : Match{.book = same->id, .file = std::nullopt};
}

[[nodiscard]] Annotation annotationOf(const Mark &mark, const QString &format) {
    const BookPlace place = KoreaderDocument::placeOf(mark.page, 0, format, {});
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
[[nodiscard]] bool takePlace(KoreaderBooks &books, const Library &library, const Match &found, const Sidecar &sidecar, qint64 at,
                             bool dryRun) {
    if (sidecar.percentage <= 0 || at <= library.progress(found.book).updated)
        return false;
    if (dryRun)
        return true;
    const KoreaderBooks::File file = found.file.value_or(
        KoreaderBooks::File{.book = found.book, .format = sidecar.format, .path = library.formatPath(found.book, sidecar.format)});
    return books.take(file, {.document = sidecar.document,
                             .progress = found.file ? sidecar.progress : QString(),
                             .percentage = sidecar.percentage,
                             .device = u"KOReader"_s,
                             .deviceId = {},
                             .timestamp = at});
}

// Read, when it was finished on the device and isn't here; on the day the device last wrote of it.
[[nodiscard]] bool takeFinished(Library &library, const Book &book, const Sidecar &sidecar, qint64 at, bool dryRun) {
    if (!sidecar.finished || book.status() == "read")
        return false;
    const QString day = book.finished.isEmpty() ? QDateTime::fromSecsSinceEpoch(at).date().toString(Qt::ISODate) : book.finished;
    return dryRun || library.setReading(book.id, u"read"_s, book.rating, day);
}

class Taker {
public:
    Taker(Library &library, const QString &folder, bool dryRun)
        : m_library(&library), m_books(library), m_before(library), m_folder(QDir(folder)), m_dryRun(dryRun) {}

    void sidecar(const QString &path, DeviceTake::Summary &summary) {
        const QString from = m_folder.relativeFilePath(path);
        QFile file(path);
        const auto read = file.open(QIODevice::ReadOnly)
                              ? KoreaderSidecar::read(file.readAll(), KoreaderSidecar::formatOf(QFileInfo(path).fileName()))
                              : std::nullopt;
        if (!read) {
            summary.left << DeviceTake::Left{.from = from, .why = Failure(Failure::Code::SidecarUnreadable, {from})};
            return;
        }
        const Match found = match(*m_library, m_books, *read, path);
        const auto book = found.book > 0 ? m_library->book(found.book) : std::nullopt;
        if (!book) {
            const QString named = read->title.isEmpty() ? QFileInfo(bookBeside(path, read->format)).fileName() : read->title;
            summary.left << DeviceTake::Left{.from = from, .why = Failure(Failure::Code::NotInLibrary, {named})};
            return;
        }
        DeviceTake::Taken taken{.book = book->id,
                                .title = book->meta.title,
                                .from = from,
                                .highlights = 0,
                                .notes = 0,
                                .bookmarks = 0,
                                .place = false,
                                .finished = false};
        takeMarks(*read, from, taken);
        const qint64 at = QFileInfo(path).lastModified().toSecsSinceEpoch();
        taken.place = takePlace(m_books, *m_library, found, *read, at, m_dryRun);
        taken.finished = takeFinished(*m_library, *book, *read, at, m_dryRun);
        if (taken.highlights + taken.notes + taken.bookmarks > 0 || taken.place || taken.finished)
            summary.taken << taken;
    }

    void finish() const {
        if (!m_dryRun)
            m_before.keep();
    }

private:
    void takeMarks(const Sidecar &sidecar, const QString &from, DeviceTake::Taken &taken) {
        const QList<Annotation> here = m_library->annotations(taken.book);
        // KOReader's hash names the book wherever the device is mounted; without one, its sidecar's place does.
        const QString document = u"koreader:"_s + (sidecar.document.isEmpty() ? from : sidecar.document) + u':';
        for (const Mark &mark : sidecar.marks) {
            const QString key = document + mark.id;
            if (m_before.has(key))
                continue;
            const Annotation made = annotationOf(mark, sidecar.format);
            if (hasAlready(here, made)) {
                m_before.add(key);
                continue;
            }
            if (!m_dryRun && m_library->storeAnnotation(taken.book, made).value_or(0) <= 0)
                continue;
            m_before.add(key);
            count(taken, mark.kind);
        }
    }

    Library *m_library; // never null: what it was made with
    KoreaderBooks m_books;
    TakenBefore m_before;
    QDir m_folder;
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
    Taker taker(library, folder, dryRun);
    for (const QString &path : KoreaderSidecar::findUnder(folder))
        taker.sidecar(path, summary);
    taker.finish();
    return summary;
}
