#include "devicesaid.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>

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

} // namespace

DeviceSaid::All DeviceSaid::under(const QString &folder) {
    All all;
    sidecars(folder, all);
    kobo(folder, all);
    return all;
}
