#pragma once

#include <QJsonObject>
#include <QMap>
#include <QString>

#include "graph.h"

class Library;

// A relation as another computer tells it, its ends here: its own note and
// where it was learned, and what was noted of it (EdgeNotes).
struct GraphTold {
    qint64 source = 0, target = 0;
    QString kind;
    QString note;
    GraphPlace learned;
    QString anchor;
    QMap<QString, QString> noted;
};

// Which of a relation's notes a reader is told (#109, #347). Each note a book
// said is kept with the place it was learned at, and none is told to a reader
// who isn't known to know that place. A note kept with no place (from before
// places were kept) waits until the reader knows its book to the end.
namespace RelationNotes {

// A relation as it is kept: its own note, where it was learned, and the rest
// (graph_edges.notes).
struct Kept {
    QString note;
    GraphPlace learned;
    QJsonObject notes;
};

// The note `graph`'s tenant is told by a reader who knows what `knows` says:
// the one written there by hand; else its own where it is of no book; else the
// latest known of its own book, when the tenant has it; else that of the first
// of the tenant's other books (by global id) that has one known.
[[nodiscard]] QString told(const Graph &graph, const Kept &kept, const GraphKnown &knows);

// `notes` with `said` kept at the place it was learned at, unless there is
// nothing said, or it is a note from before places were kept (UnplacedNotes),
// whose place can't be told from one it is said at again.
[[nodiscard]] QJsonObject placed(const Library &library, QJsonObject notes, const GraphPlace &at, const QString &said);

} // namespace RelationNotes
