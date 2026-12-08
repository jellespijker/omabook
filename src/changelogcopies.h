#pragma once

#include <QList>
#include <QString>
#include <QtTypes>
#include <utility>

#include "papercopies.h"

// Takes a book's paper copies (PaperCopies, the table `paper_copies`) into
// the personal space's log (#394): one entity, "copy", by the global id each
// has. What a copy is, is a field each of the log, the latest winning: the
// book it is of, by that book's global id (`book`), and when it was added
// (`added`, said once, by the computer that first says anything of it), and
// what sets it apart (#395): `isbn`, `edition`, `year`, `publisher` and
// `note`, and where it stands (#396): `spot`, its spot's id. Each is said
// from the first time it is not empty, an empty one after that being how it
// is taken away. What a later release keeps of a copy is another field of the
// same entity, added to what is written here and to the fields OpKinds knows of it.
//
// One removed on purpose is a tombstone (`removed`, "1"), and stays removed:
// nothing here says it is back. One that went with its book has none: the
// book's own removal says that, and a computer that kept the book keeps its
// copies.
namespace ChangeLogCopies {

// What sets a copy apart as the log says it, a field each by its name there, in a fixed order.
[[nodiscard]] QList<std::pair<QString, QString>> detailFields(const CopyDetails &details);
// One of those fields, as the log says it, put into `details`.
void setDetail(CopyDetails &details, const QString &field, const QString &value);

// Every one of them: the baseline's, or on opening what bypassed the log.
void syncToLog(const Library &library, bool baseline);
// The rows a write touched, by their numbers, and a tombstone for each of `removed`.
void syncRowsToLog(const Library &library, const QList<qint64> &ids, const QList<qint64> &removed);

// Whether the log has anything of a copy called so, removed or not.
[[nodiscard]] bool knows(const Library &library, const QString &globalId);
// What the log says of the copies of a book here, by the id the book has
// here: the ones it has (what another computer made of it, or this one before
// the book was removed here), and whether it says anything of a copy of it at
// all, a removed one too.
struct Of {
    QList<PaperCopies::Said> copies;
    bool any = false;
};
[[nodiscard]] Of of(const Library &library, qint64 book);

} // namespace ChangeLogCopies
