#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QtTypes>
#include <expected>

#include "failure.h"

// What a Kobo's own reading software keeps of the books on it (#423), in
// `.kobo/KoboReader.sqlite`: for each book its highlights, notes and dog-ears,
// how far it was read and whether it was finished. Only read, never written:
// the Kobo may be reading it.
namespace KoboReader {

// A highlight (with or without a note) or a dog-ear, as the Kobo made it.
struct Mark {
    QString id;   // the Kobo's own (BookmarkID)
    QString kind; // "highlight", "margin-note" (a highlight with a note) or "bookmark" (a dog-ear)
    QString quote;
    QString note;
    QString color;      // one of Omabook's highlight colours (HighlightColors), "" for the first or one it lacks
    int section = 0;    // the chapter it is in, from 0, as the Kobo counts the book's spine
    qint64 created = 0; // seconds since the epoch
};

struct Book {
    QString file; // the book's file under the Kobo's folder; empty when it isn't there
    QString title;
    QStringList authors;
    double percentage = 0; // how far through, 0 to 1
    int section = 0;       // the chapter it was read to
    bool finished = false;
    qint64 readAt = 0; // when it was last read, seconds since the epoch; 0 when never
    QList<Mark> marks;
};

// The books of the Kobo mounted at `folder` that were opened or marked on it.
// None when it keeps no database (not a Kobo, or KOReader alone); a failure
// when it does and it can't be read.
[[nodiscard]] std::expected<QList<Book>, Failure> read(const QString &folder);

} // namespace KoboReader
