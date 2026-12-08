#pragma once

#include <QByteArrayView>
#include <QList>
#include <QString>
#include <QStringList>
#include <QtTypes>
#include <optional>

// What KOReader keeps of a book beside it on an e-reader (#422): a folder
// `<book>.sdr` holding `metadata.<format>.lua`, with the book's highlights,
// notes and bookmarks, how far it was read and whether it was finished.
namespace KoreaderSidecar {

// A highlight (with or without a note) or a bookmark, as KOReader made it.
struct Mark {
    QString id;   // KOReader's own for it: where it starts and when it was made, the same each time it is read
    QString kind; // "highlight", "margin-note" (a highlight with a note) or "bookmark"
    QString quote;
    QString note;
    QString color;      // one of Omabook's highlight colours (HighlightColors), "" for the first or one it lacks
    QString page;       // where it is: an XPointer in a flowing book, a page number (from 1) in a paged one
    qint64 created = 0; // seconds since the epoch, as the device's clock said, taken as this computer's time zone
};

struct Sidecar {
    QString document; // KOReader's hash of the book's file (KoreaderDocument::hash); empty when not kept
    QString format;   // of the book: "epub", "pdf"…, from the sidecar's name
    QString title;
    QStringList authors;
    QString progress;      // the place it was read to, as KOReader's progress sync says it; empty when not kept
    double percentage = 0; // how far through, 0 to 1
    bool finished = false; // marked as finished on the device
    QList<Mark> marks;     // in the order KOReader keeps them
};

// A sidecar's text: none when it isn't one KOReader wrote. `format` is the
// book's, as its file name says (metadata.epub.lua is an EPUB's).
[[nodiscard]] std::optional<Sidecar> read(QByteArrayView text, const QString &format);

// The book's format a sidecar's file name says: "epub" for "metadata.epub.lua";
// empty for a file that isn't a sidecar (a backup of one, "….lua.old", isn't).
[[nodiscard]] QString formatOf(const QString &fileName);

// Every sidecar under a folder (an e-reader's), at any depth, without
// following links: KOReader keeps them beside the books, or in its own
// folder (koreader/docsettings, koreader/hashdocsettings).
[[nodiscard]] QStringList findUnder(const QString &folder);

} // namespace KoreaderSidecar
