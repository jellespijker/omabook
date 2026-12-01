#include "shelfbooks.h"

#include <QFileInfo>
#include <QUrl>

#include <optional>
#include <utility>

#include "formats.h"

namespace {

// One value of a book's map as a number: bookToMap holds texts, lists of
// texts, an address and numbers, and nothing else.
[[nodiscard]] std::size_t printOf(const QVariant &value, std::size_t seed) {
    switch (value.typeId()) {
    case QMetaType::QString:
        return qHash(value.toString(), seed);
    case QMetaType::QStringList: {
        const QStringList list = value.toStringList();
        return qHashRange(list.cbegin(), list.cend(), seed);
    }
    case QMetaType::QUrl:
        return qHash(value.toUrl(), seed);
    // Every number a book has fits a double exactly.
    default:
        return qHash(value.toDouble(), seed);
    }
}

// A map as one number, by everything in it.
[[nodiscard]] std::size_t printOf(const QVariantMap &map) {
    std::size_t print = 0;
    for (const auto &[key, value] : map.asKeyValueRange())
        print = printOf(value, qHash(key, print));
    return print;
}

} // namespace

QVariantMap bookToMap(const Book &book, const QString &libraryRoot) {
    const QString folder = libraryRoot + "/" + book.path;
    QUrl cover;
    if (book.hasCover) {
        // The cover's time in the address makes a replaced cover a new picture
        // to the image cache.
        const QFileInfo file(folder + "/cover.jpg");
        if (file.exists()) {
            cover = QUrl::fromLocalFile(file.filePath());
            cover.setQuery(QString::number(file.lastModified().toSecsSinceEpoch()));
        }
    }
    const std::optional<PluginFormat> needed = Formats::neededPlugin(book.formats);
    return {
        {"bookId", book.id},
        {"title", book.meta.title},
        {"authors", book.meta.authorText()},
        {"series", book.meta.series},
        {"seriesIndex", book.meta.seriesIndex},
        {"publisher", book.meta.publisher},
        {"language", book.meta.language},
        {"isbn", book.meta.isbn},
        {"published", book.meta.published},
        {"description", book.meta.description},
        {"tags", book.meta.tags.join(", ")},
        {"formats", book.formats},
        {"formatNames", Formats::names(book.formats)},
        // The plugin it needs here: its title, and where it is installed from; none when it is installed and isn't running.
        {"needsPlugin", needed ? needed->title : QString()},
        {"pluginAddress", needed && !needed->installed ? needed->address : QString()},
        {"cover", cover},
        {"percent", book.percent},
        {"folder", folder},
        // Whether there is a copy on a real shelf, and what is held of it
        // at all: "digital", "paper", "both" or "none" (a wish).
        {"paper", book.paper},
        {"held", book.held()},
        // "to-read", "reading", "read" or empty; `shelf` is only what was
        // said of it, without how far it was read here.
        {"status", book.status()},
        {"shelf", book.shelf},
        {"rating", book.rating},
        {"finished", book.finished},
        // Seconds since the epoch, 0 when never.
        {"added", book.added},
        {"lastRead", book.lastRead},
        {"launcher", false},
        {"plugin", QString()},
    };
}

Book launcherBook(const QVariantMap &launcher) {
    Book book;
    book.id = launcher.value("bookId").toLongLong();
    book.meta.title = launcher.value("title").toString();
    book.meta.authors = QStringList{launcher.value("authors").toString()};
    book.meta.authors.removeAll(QString());
    book.meta.description = launcher.value("description").toString();
    return book;
}

QVariantMap launcherToMap(const QVariantMap &launcher) {
    QVariantMap map = bookToMap(launcherBook(launcher), {});
    map.insert("cover", launcher.value("cover").toUrl());
    map.insert("folder", QString());
    // Not a file, not paper, not a wish: something to start.
    map.insert("held", QStringLiteral("launcher"));
    map.insert("launcher", true);
    map.insert("plugin", launcher.value("plugin"));
    map.insert("pluginName", launcher.value("pluginName"));
    return map;
}

ShelfBooks::ShelfBooks(QList<Book> library, QList<QVariantMap> launchers, QString libraryRoot)
    : m_library(std::move(library)), m_launchers(std::move(launchers)), m_root(std::move(libraryRoot)),
      m_kept(std::make_unique<QCache<qsizetype, QVariantMap>>(keptAtMost)) {
    for (const QVariantMap &launcher : std::as_const(m_launchers))
        m_launcherBooks << launcherBook(launcher);
    m_prints.reserve(size());
    for (qsizetype index = 0; index < size(); ++index)
        m_prints << printOf(made(index));
}

const Book &ShelfBooks::at(qsizetype index) const {
    return index < m_library.size() ? m_library.at(index) : m_launcherBooks.at(index - m_library.size());
}

QVariantMap ShelfBooks::made(qsizetype index) const {
    return index < m_library.size() ? bookToMap(m_library.at(index), m_root) : launcherToMap(m_launchers.at(index - m_library.size()));
}

QVariantMap ShelfBooks::shown(qsizetype index) const {
    if (!m_kept)
        return {};
    if (const QVariantMap *kept = m_kept->object(index))
        return *kept;
    QVariantMap map = made(index);
    // The cache owns what it is given, and deletes it.
    m_kept->insert(index, std::make_unique<QVariantMap>(map).release());
    return map;
}
