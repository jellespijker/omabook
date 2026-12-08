#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QtTypes>
#include <expected>

#include "failure.h"

class Library;

// Taking back from an e-reader what was read on it (#422): the highlights,
// notes and bookmarks made there, the place it was read to and whether it was
// finished, from what KOReader keeps beside each book and what a Kobo keeps
// in its own database (DeviceSaid). Written once for the
// command line, the MCP server and the window.
namespace DeviceTake {

// What was taken of one book.
struct Taken {
    qint64 book = 0;
    QString title;
    QString from; // the file it was read from, under the device's folder
    int highlights = 0;
    int notes = 0;
    int bookmarks = 0;
    bool place = false;    // the place it was read to became the book's
    bool finished = false; // it became read
};

// What wasn't, and why: a book the library doesn't have, a file that can't be read.
struct Left {
    QString from;
    Failure why;
};

struct Summary {
    QString device; // "Kobo", "Kindle", "PocketBook", or "" for another
    bool dryRun = false;
    QList<Taken> taken; // only books something was (or would be) taken of
    QList<Left> left;

    // {device, dry_run, books: [{book, title, from, highlights, notes, bookmarks, place, finished}],
    //  not_taken: [{from, code, error}]}
    [[nodiscard]] QJsonObject toJson() const;
};

// Takes everything from the e-reader mounted at `folder` that wasn't taken
// before. Each book is matched to the library's by KOReader's hash of its
// file, then by its own file's, then by its title and authors. A highlight
// already in the book (of its kind, words and moment) isn't taken again, nor
// is one taken before, even when it was removed since; a place only when it
// is later than the book's. With `dryRun` nothing changes, and the summary
// says what would be taken. Waits on the device's files: not for the window's thread.
[[nodiscard]] std::expected<Summary, Failure> take(Library &library, const QString &folder, bool dryRun = false);

} // namespace DeviceTake
