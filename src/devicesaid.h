#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QtTypes>
#include <expected>

#include "failure.h"

// What an e-reader says of a book that was read on it (#422, #423), in one
// shape whichever software kept it: KOReader beside the book, or a Kobo's
// own reader in its database, or a Kindle in its clippings. DeviceTake takes it into the library.
namespace DeviceSaid {

// A highlight (with or without a note) or a bookmark made on the device.
struct Mark {
    QString key;  // what names it on every device and mount: its software, the book and its own id there
    QString kind; // "highlight", "margin-note" (a highlight with a note) or "bookmark"
    QString quote;
    QString note;
    QString color;      // one of Omabook's highlight colours, "" for the first
    int section = 0;    // the section of the device's file it is in
    qint64 created = 0; // seconds since the epoch
};

struct Book {
    QString from;     // where it was read from, under the device's folder, as the summary names it
    QString document; // KOReader's hash of the book's file; empty when not known
    QString file;     // the book's file on the device; empty when it isn't there
    QString format;   // of that file
    QString title;
    QStringList authors;
    QString progress;      // the place it was read to, as KOReader's progress sync says it; empty when not known
    double percentage = 0; // how far through, 0 to 1
    bool finished = false;
    qint64 at = 0; // when the device last wrote of it, seconds since the epoch
    QList<Mark> marks;
};

// What a device's software keeps that can't be read, under its folder.
struct Unread {
    QString from;
    Failure why;
};

struct All {
    QList<Book> books;
    QList<Unread> unread;
};

// Everything the e-reader mounted at `folder` says: KOReader's sidecars,
// then the Kobo's database, then the Kindle's clippings.
[[nodiscard]] All under(const QString &folder);

} // namespace DeviceSaid
