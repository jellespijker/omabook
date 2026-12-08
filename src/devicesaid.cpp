#include "devicesaid.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <algorithm>

#include "kindleclippings.h"
#include "koboreader.h"
#include "koreaderdocument.h"
#include "koreadersidecar.h"

using namespace Qt::StringLiterals;

namespace {

// The book's file beside its sidecar: KOReader names `<name>.sdr` for `<name>.<format>`.
[[nodiscard]] QString bookBeside(const QString &sidecar, const QString &format) {
    const QString folder = QFileInfo(sidecar).absolutePath();
    const QString book = folder.chopped(4) + u'.' + format;
    return QFileInfo::exists(book) ? book : QString();
}

[[nodiscard]] DeviceSaid::Book fromSidecar(const KoreaderSidecar::Sidecar &sidecar, const QString &path, const QString &from) {
    DeviceSaid::Book book{.from = from,
                          .document = sidecar.document,
                          .file = bookBeside(path, sidecar.format),
                          .format = sidecar.format,
                          .title = sidecar.title,
                          .authors = sidecar.authors,
                          .progress = sidecar.progress,
                          .percentage = sidecar.percentage,
                          .finished = sidecar.finished,
                          .at = QFileInfo(path).lastModified().toSecsSinceEpoch(),
                          .marks = {}};
    // KOReader's hash names the book wherever the device is mounted; without one, its sidecar's place does.
    const QString source = u"koreader:"_s + (sidecar.document.isEmpty() ? from : sidecar.document) + u':';
    for (const KoreaderSidecar::Mark &mark : sidecar.marks)
        book.marks << DeviceSaid::Mark{.key = source + mark.id,
                                       .kind = mark.kind,
                                       .quote = mark.quote,
                                       .note = mark.note,
                                       .color = mark.color,
                                       .section = KoreaderDocument::placeOf(mark.page, 0, sidecar.format, {}).section,
                                       .created = mark.created};
    return book;
}

void sidecars(const QString &folder, DeviceSaid::All &all) {
    const QDir device(folder);
    for (const QString &path : KoreaderSidecar::findUnder(folder)) {
        const QString from = device.relativeFilePath(path);
        QFile file(path);
        const auto read = file.open(QIODevice::ReadOnly)
                              ? KoreaderSidecar::read(file.readAll(), KoreaderSidecar::formatOf(QFileInfo(path).fileName()))
                              : std::nullopt;
        if (read)
            all.books << fromSidecar(*read, path, from);
        else
            all.unread << DeviceSaid::Unread{.from = from, .why = Failure(Failure::Code::SidecarUnreadable, {from})};
    }
}

[[nodiscard]] DeviceSaid::Book fromKobo(const KoboReader::Book &kobo, const QDir &device) {
    const QString format = QFileInfo(kobo.file).suffix().toLower();
    // KOReader's terms are the ones the library's places are taken in (KoreaderBooks).
    const QString progress = kobo.file.isEmpty()
                                 ? QString()
                                 : KoreaderDocument::progressOf({.section = kobo.section, .fraction = 0}, format).value_or(QString());
    DeviceSaid::Book book{.from = kobo.file.isEmpty() ? kobo.title : device.relativeFilePath(kobo.file),
                          .document = kobo.file.isEmpty() ? QString() : KoreaderDocument::hash(kobo.file),
                          .file = kobo.file,
                          .format = format,
                          .title = kobo.title,
                          .authors = kobo.authors,
                          .progress = progress,
                          .percentage = kobo.percentage,
                          .finished = kobo.finished,
                          .at = kobo.readAt,
                          .marks = {}};
    for (const KoboReader::Mark &mark : kobo.marks)
        book.marks << DeviceSaid::Mark{.key = u"kobo:"_s + mark.id,
                                       .kind = mark.kind,
                                       .quote = mark.quote,
                                       .note = mark.note,
                                       .color = mark.color,
                                       .section = mark.section,
                                       .created = mark.created};
    return book;
}

void kobo(const QString &folder, DeviceSaid::All &all) {
    const auto read = KoboReader::read(folder);
    if (!read) {
        all.unread << DeviceSaid::Unread{.from = u".kobo/KoboReader.sqlite"_s, .why = read.error()};
        return;
    }
    const QDir device(folder);
    for (const KoboReader::Book &book : *read)
        all.books << fromKobo(book, device);
}

// The book a clipping is of, among those read so far: by its title and authors, as the Kindle names it.
[[nodiscard]] DeviceSaid::Book &bookOf(QList<DeviceSaid::Book> &books, const KindleClippings::Clipping &clipping, const QString &from) {
    const auto same = std::ranges::find_if(
        books, [&](const DeviceSaid::Book &book) { return book.title == clipping.title && book.authors == clipping.authors; });
    if (same != books.end())
        return *same;
    books << DeviceSaid::Book{.from = from,
                              .document = {},
                              .file = {},
                              .format = {},
                              .title = clipping.title,
                              .authors = clipping.authors,
                              .progress = {},
                              .percentage = 0,
                              .finished = false,
                              .at = 0,
                              .marks = {}};
    return books.last();
}

// A Kindle's clippings: its highlights and notes, by book. A bookmark there
// holds no words and a place only in the Kindle's own terms, so it stays.
void kindle(const QString &folder, DeviceSaid::All &all) {
    const QDir device(folder);
    QString path;
    for (const QString &name : {u"documents/My Clippings.txt"_s, u"Documents/My Clippings.txt"_s})
        if (QFileInfo::exists(device.filePath(name)))
            path = device.filePath(name);
    if (path.isEmpty())
        return;
    const QString from = device.relativeFilePath(path);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        all.unread << DeviceSaid::Unread{.from = from, .why = Failure(Failure::Code::FileUnreadable, {file.errorString()})};
        return;
    }
    QList<DeviceSaid::Book> books;
    for (const KindleClippings::Clipping &clipping : KindleClippings::read(QString::fromUtf8(file.readAll()))) {
        if (clipping.kind == u"bookmark")
            continue;
        bookOf(books, clipping, from).marks << DeviceSaid::Mark{.key = u"kindle:"_s + clipping.id,
                                                                .kind = clipping.kind,
                                                                .quote = clipping.quote,
                                                                .note = clipping.note,
                                                                .color = {},
                                                                .section = 0,
                                                                .created = clipping.created};
    }
    all.books << books;
}

} // namespace

DeviceSaid::All DeviceSaid::under(const QString &folder) {
    All all;
    sidecars(folder, all);
    kobo(folder, all);
    kindle(folder, all);
    return all;
}
