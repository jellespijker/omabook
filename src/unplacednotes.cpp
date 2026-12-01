#include "unplacednotes.h"

#include <QSqlQuery>
#include <limits>

#include "changelog.h"
#include "library.h"

using namespace Qt::StringLiterals;

QStringList UnplacedNotes::step() {
    // A note several relations have waits for the furthest of their books: a
    // book whose graph says no such thing (NULL) goes last, and so stays.
    return {u"CREATE TABLE IF NOT EXISTS unplaced_notes (note TEXT PRIMARY KEY, section INTEGER, fraction REAL) WITHOUT ROWID"_s,
            u"INSERT OR REPLACE INTO unplaced_notes (note, section, fraction) SELECT e.note, b.section, b.fraction FROM graph_edges AS e "
            "LEFT JOIN notes AS b ON b.book_id = e.book_id AND b.kind = 'graph' AND b.text = 'built' "
            "WHERE e.book_id > 0 AND e.note <> '' ORDER BY b.section IS NULL, b.section, b.fraction"_s};
}

std::optional<GraphPlace> UnplacedNotes::waitsFor(const Library &library, qint64 bookId, const QString &note) {
    if (bookId <= 0 || note.isEmpty())
        return std::nullopt;
    QSqlQuery listed = ChangeLog::query(library, u"SELECT section, fraction FROM unplaced_notes WHERE note = ?"_s, {note});
    if (!listed.next())
        return std::nullopt;
    return listed.value(0).isNull() ? GraphPlace{bookId, std::numeric_limits<int>::max(), 1.0}
                                    : GraphPlace{bookId, listed.value(0).toInt(), listed.value(1).toDouble()};
}
