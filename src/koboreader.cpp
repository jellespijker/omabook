#include "koboreader.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QTimeZone>
#include <QUuid>
#include <QVariant>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

// Closes and unregisters the connection when the reading is done, however it ends.
class Connection {
public:
    explicit Connection(const QString &file) : m_name(u"kobo-"_s + QUuid::createUuid().toString(QUuid::Id128)) {
        QSqlDatabase database = QSqlDatabase::addDatabase(u"QSQLITE"_s, m_name);
        database.setDatabaseName(file);
        // The Kobo may be writing it still; reading never gets in its way.
        database.setConnectOptions(u"QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=5000"_s);
        m_open = database.open();
        if (!m_open)
            m_error = database.lastError().text();
    }
    ~Connection() {
        QSqlDatabase::database(m_name, false).close();
        QSqlDatabase::removeDatabase(m_name);
    }
    Connection(const Connection &) = delete;
    Connection &operator=(const Connection &) = delete;
    Connection(Connection &&) = delete;
    Connection &operator=(Connection &&) = delete;

    [[nodiscard]] bool isOpen() const noexcept { return m_open; }
    [[nodiscard]] QString error() const { return m_error; }
    [[nodiscard]] QSqlQuery query(const QString &sql) const {
        QSqlQuery query(QSqlDatabase::database(m_name));
        query.setForwardOnly(true);
        query.exec(sql);
        return query;
    }

private:
    QString m_name, m_error;
    bool m_open = false;
};

// A column's value, or nothing when this firmware's table has no such column.
[[nodiscard]] QVariant column(const QSqlQuery &row, const QString &name) {
    const int at = row.record().indexOf(name);
    return at < 0 ? QVariant() : row.value(at);
}

// "2026-11-03T07:30:00Z", "2026-11-03T07:30:00.000": the Kobo's moments, in UTC.
[[nodiscard]] qint64 momentOf(const QVariant &stamp) {
    QDateTime moment = QDateTime::fromString(stamp.toString().trimmed(), Qt::ISODateWithMs);
    if (!moment.isValid())
        return 0;
    if (moment.timeSpec() == Qt::LocalTime)
        moment.setTimeZone(QTimeZone::UTC);
    return moment.toSecsSinceEpoch();
}

// The Kobo's colours by number (firmware 4.38 and later): yellow, pink, blue, green; yellow is Omabook's first.
[[nodiscard]] QString colorOf(const QVariant &color) {
    switch (color.toInt()) {
    case 2:
        return u"blue"_s;
    case 3:
        return u"green"_s;
    default:
        return {};
    }
}

// Where on the mounted Kobo a book's ContentID ("file:///mnt/onboard/Books/x.epub") is.
[[nodiscard]] QString fileOf(const QString &folder, const QString &content) {
    static const QString onboard = u"file:///mnt/onboard/"_s;
    if (!content.startsWith(onboard))
        return {};
    const QString path = QDir(folder).filePath(content.sliced(onboard.size()));
    return QFileInfo::exists(path) ? path : QString();
}

// The chapters of each book by their ContentID, each with its place in the spine.
class Chapters {
public:
    explicit Chapters(const Connection &kobo) {
        QSqlQuery rows = kobo.query(u"SELECT ContentID, BookID, VolumeIndex FROM content WHERE ContentType = 9"_s);
        while (rows.next())
            m_of[rows.value(1).toString()].append({rows.value(0).toString(), rows.value(2).toInt()});
    }

    // The chapter of a book a ContentID names: the same one, or one that ends
    // as it does (a dog-ear's names only the file inside the EPUB); 0 when none.
    [[nodiscard]] int sectionOf(const QString &book, const QString &chapter) const {
        const QString href = chapter.section(u'#', 0, 0);
        for (const auto &[content, index] : m_of.value(book))
            if (content == chapter || (!href.isEmpty() && (content.endsWith(href) || href.endsWith(content.section(u')', -1)))))
                return std::max(index, 0);
        return 0;
    }

private:
    QHash<QString, QList<std::pair<QString, int>>> m_of;
};

// A dog-ear is a bookmark; a highlight with words of the reader's own is a margin note.
[[nodiscard]] QString kindOf(const QString &type, const QString &note) {
    if (type == u"dogear"_s)
        return u"bookmark"_s;
    return note.isEmpty() ? u"highlight"_s : u"margin-note"_s;
}

[[nodiscard]] KoboReader::Mark markOf(const QSqlQuery &row, const Chapters &chapters) {
    const QString note = column(row, u"Annotation"_s).toString().trimmed();
    return {.id = column(row, u"BookmarkID"_s).toString(),
            .kind = kindOf(column(row, u"Type"_s).toString(), note),
            .quote = column(row, u"Text"_s).toString().trimmed(),
            .note = note,
            .color = colorOf(column(row, u"Color"_s)),
            .section = chapters.sectionOf(column(row, u"VolumeID"_s).toString(), column(row, u"ContentID"_s).toString()),
            .created = momentOf(column(row, u"DateCreated"_s))};
}

} // namespace

std::expected<QList<KoboReader::Book>, Failure> KoboReader::read(const QString &folder) {
    const QString file = QDir(folder).filePath(u".kobo/KoboReader.sqlite"_s);
    if (!QFileInfo::exists(file))
        return QList<Book>{};
    const Connection kobo(file);
    if (!kobo.isOpen())
        return std::unexpected(Failure(Failure::Code::KoboUnreadable, {file, kobo.error()}));
    const Chapters chapters(kobo);
    QHash<QString, Book> books;
    QStringList order;
    QSqlQuery rows = kobo.query(u"SELECT * FROM content WHERE ContentType = 6"_s);
    while (rows.next()) {
        const QString id = column(rows, u"ContentID"_s).toString();
        const int status = column(rows, u"ReadStatus"_s).toInt();
        books.insert(id, Book{.file = fileOf(folder, id),
                              .title = column(rows, u"Title"_s).toString().trimmed(),
                              .authors = column(rows, u"Attribution"_s).toString().split(u" & "_s, Qt::SkipEmptyParts),
                              .percentage = std::clamp(column(rows, u"___PercentRead"_s).toDouble() / 100, 0.0, 1.0),
                              .section = chapters.sectionOf(id, column(rows, u"ChapterIDBookmarked"_s).toString()),
                              .finished = status == 2,
                              .readAt = momentOf(column(rows, u"DateLastRead"_s)),
                              .marks = {}});
        order << id;
    }
    if (rows.lastError().isValid())
        return std::unexpected(Failure(Failure::Code::KoboUnreadable, {file, rows.lastError().text()}));
    QSqlQuery marks = kobo.query(u"SELECT * FROM Bookmark"_s);
    while (marks.next()) {
        const auto book = books.find(column(marks, u"VolumeID"_s).toString());
        if (book != books.end() && column(marks, u"Hidden"_s).toString() != u"true"_s)
            book->marks << markOf(marks, chapters);
    }
    QList<Book> read;
    for (const QString &id : std::as_const(order))
        if (const Book &book = books.value(id); book.readAt > 0 || !book.marks.isEmpty() || book.finished)
            read << book;
    return read;
}
