#pragma once

#include <QHash>
#include <QList>
#include <QString>

#include "filehashes.h"
#include "library.h"

// What a sync manifest says of each book beyond its row: its files, its global
// id, its cover, and for an older Omabook its place and when each detail was
// last said. Each is read once for all books (#355), not asked book by book,
// which on a large library was most of what a sync of nothing took.
class ManifestFacts {
public:
    // Of these books of the library; one that has no global id yet is given one.
    ManifestFacts(const Library &library, const QList<Book> &books);

    [[nodiscard]] QList<FormatFile> files(const Book &book) const;
    // As Spaces::bookId gives it.
    [[nodiscard]] QString globalId(const Book &book) const { return m_ids.value(book.id); }
    // As Library::coverPath, and the hash of it: both empty without a cover.
    struct Cover {
        QString path, hash;
    };
    [[nodiscard]] Cover cover(const Book &book);
    // Remembers the covers' hashes for the next run.
    void keep() const { m_hashes.save(); }

private:
    [[nodiscard]] QString folder(const Book &book) const;

    QString m_root;
    QHash<qint64, QList<FormatFile>> m_files; // their paths relative to the book's folder
    QHash<qint64, QString> m_ids;
    FileHashes m_hashes;
};

// The part only an Omabook from before the log is told.
class OlderPeerFacts {
public:
    explicit OlderPeerFacts(const Library &library);

    // As SpaceReplay::bookFieldHlcs and Library::progress give them.
    [[nodiscard]] QHash<QString, qint64> stamps(const QString &globalId) const { return m_stamps.value(globalId); }
    [[nodiscard]] Progress progress(qint64 id) const { return m_places.value(id); }

private:
    QHash<QString, QHash<QString, qint64>> m_stamps;
    QHash<qint64, Progress> m_places;
};
