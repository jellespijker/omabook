#include "manifestfacts.h"

#include <QFileInfo>
#include <QSqlQuery>

#include "booklog.h"
#include "changelog.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

ManifestFacts::ManifestFacts(const Library &library) : m_library(library), m_hashes(FileHashes::ofLibrary(library.root())) {
    for (QSqlQuery found = ChangeLog::query(library, u"SELECT book_id, format, file, hash, size, original FROM formats"_s); found.next();)
        m_files[found.value(0).toLongLong()].append({.format = found.value(1).toString(),
                                                     .path = found.value(2).toString(),
                                                     .hash = found.value(3).toString(),
                                                     .size = found.value(4).toLongLong(),
                                                     .original = found.value(5).toString()});
    for (QSqlQuery found = ChangeLog::query(library, u"SELECT local_id, global_id FROM global_ids WHERE entity = 'book'"_s); found.next();)
        m_ids.insert(found.value(0).toLongLong(), found.value(1).toString());
}

QString ManifestFacts::folder(const Book &book) const { return m_library.root() + u'/' + book.path; }

QList<FormatFile> ManifestFacts::files(const Book &book) const {
    QList<FormatFile> files = m_files.value(book.id);
    const QString in = folder(book) + u'/';
    for (FormatFile &file : files)
        file.path.prepend(in);
    return files;
}

QString ManifestFacts::globalId(const Book &book) const {
    const QString known = m_ids.value(book.id);
    return known.isEmpty() ? Spaces::bookId(m_library, book.id) : known;
}

ManifestFacts::Cover ManifestFacts::cover(const Book &book) {
    const QString path = folder(book) + u"/cover.jpg"_s;
    if (!QFileInfo::exists(path))
        return {};
    return {.path = path, .hash = m_hashes.of(path)};
}

OlderPeerFacts::OlderPeerFacts(const Library &library) : m_stamps(BookLog::allDetailStamps(library)) {
    for (QSqlQuery found = ChangeLog::query(library, u"SELECT book_id, section, fraction, percent, updated FROM progress"_s); found.next();)
        m_places.insert(found.value(0).toLongLong(), {.place = {.section = found.value(1).toInt(), .fraction = found.value(2).toDouble()},
                                                      .percent = found.value(3).toDouble(),
                                                      .updated = found.value(4).toLongLong()});
}
