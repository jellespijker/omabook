#include "booklog.h"

#include <QSet>
#include <QSqlQuery>

#include "changelog.h"

using namespace Qt::StringLiterals;

namespace {

// The books' operations, every book's or one's: the columns foldRow reads.
[[nodiscard]] QString bookOps(const QString &which) {
    return u"SELECT s.name, d.name, o.seq, o.hlc, a.name, o.entity, i.name, o.field, o.value "
           "FROM live_ops AS o JOIN log_ids AS s ON s.id = o.space JOIN log_ids AS d ON d.id = o.device "
           "JOIN log_ids AS a ON a.id = o.author JOIN log_ids AS i ON i.id = o.id WHERE o.entity = 'book'"_s
           + which;
}

void foldRow(ReducedBook &book, const QSqlQuery &row) {
    SpaceReducer::foldBook(book, {.space = row.value(0).toString(),
                                  .device = row.value(1).toString(),
                                  .seq = row.value(2).toLongLong(),
                                  .hlc = row.value(3).toLongLong(),
                                  .author = row.value(4).toString(),
                                  .entity = row.value(5).toString(),
                                  .id = row.value(6).toString(),
                                  .field = row.value(7).toString(),
                                  .value = row.value(8).toString()});
}

} // namespace

ReducedBook BookLog::reduced(const Library &library, const QString &globalId) {
    ReducedBook book;
    for (QSqlQuery row = ChangeLog::query(library, bookOps(u" AND o.id = (SELECT id FROM log_ids WHERE name = ?)"_s), {globalId});
         row.next();)
        foldRow(book, row);
    return book;
}

QHash<QString, qint64> BookLog::detailStamps(const ReducedBook &book) {
    QHash<QString, qint64> stamps;
    for (auto field = book.fields.cbegin(); field != book.fields.cend(); ++field) {
        if (field.key() == "details_at"_L1 || field.key() == "reading_at"_L1 || field.key() == "removed_at"_L1)
            continue;
        if (const qint64 stamp = SpaceReducer::fieldHlc(book, field.key()); stamp > 0)
            stamps.insert(field.key(), stamp);
    }
    return stamps;
}

QHash<QString, QHash<QString, qint64>> BookLog::allDetailStamps(const Library &library) {
    QHash<QString, QHash<QString, qint64>> stamps;
    ReducedBook book;
    QString of;
    // The same dozen field names for every book: kept once, shared by all.
    QSet<QString> names;
    const auto done = [&] {
        if (!of.isEmpty()) {
            QHash<QString, qint64> &kept = stamps[of];
            for (const auto &[field, stamp] : detailStamps(book).asKeyValueRange())
                kept.insert(*names.insert(field), stamp);
        }
        book = {};
    };
    // Each book's operations together, so only one book is held at a time.
    for (QSqlQuery row = ChangeLog::query(library, bookOps(u" ORDER BY o.id"_s)); row.next();) {
        if (const QString next = row.value(6).toString(); next != of) {
            done();
            of = next;
        }
        foldRow(book, row);
    }
    done();
    return stamps;
}
