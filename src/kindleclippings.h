#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QtTypes>

// What a Kindle keeps of what was marked on it (#426): `documents/My
// Clippings.txt`, every highlight, note and bookmark of every book, one
// after another, each as
//
//     Title (Author)
//     - Your Highlight on page 12 | Location 180-182 | Added on Wednesday, 4 November 2026 08:00:00
//
//     the words highlighted
//     ==========
//
// in the Kindle's language. A note follows the highlight it is on, at the
// highlight's last location, and is joined to it.
namespace KindleClippings {

struct Clipping {
    QString id; // the book and its header line: the same each time the file is read
    QString title;
    QStringList authors;
    QString kind; // "highlight", "margin-note" (a highlight with a note) or "bookmark"
    QString quote;
    QString note;
    qint64 created = 0; // seconds since the epoch, as this computer's time zone; 0 when its language's dates aren't known
};

// The clippings of the file's text, in its order. Entries of a kind it
// doesn't know (an article's clip, a language it doesn't read) are left out.
[[nodiscard]] QList<Clipping> read(QStringView text);

} // namespace KindleClippings
