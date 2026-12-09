#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

class Library;

// A book's paper copies as the window shows them (#395): listed in the
// book's details, where single copies are added, changed and removed, and
// counted for the Paper pill on a cover; and the spots one stands in (#396). Everything written goes through the
// copies' own operations (CopyOps), as the command line and the tools do.
class CopyDesk : public QObject {
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(CopyDesk)

public:
    using LibraryOf = std::function<Library *()>;
    explicit CopyDesk(LibraryOf library, QObject *parent = nullptr);
    ~CopyDesk() override = default;

    // A book's copies, in the order they were added: each as CopyOps::described
    // says it ("id", "name", "isbn", "edition", "year", "publisher", "note",
    // "spot", "spot_path"), and "about", the rest of what is known of it beside
    // its name and where it stands, in a line.
    Q_INVOKABLE QVariantList of(qint64 bookId) const;
    // How many copies a book has.
    Q_INVOKABLE int count(qint64 bookId) const;
    // A copy added to a book, changed, or removed. `details` are the fields
    // as typed, each one named ("year" as text, empty for none; "spot" the id
    // of the spot chosen, empty for none). Each answers why not, in the
    // window's words, and nothing when it was done.
    Q_INVOKABLE QString add(qint64 bookId, const QVariantMap &details);
    Q_INVOKABLE QString change(qint64 copyId, const QVariantMap &details);
    Q_INVOKABLE QString remove(qint64 copyId);
    // The spots a copy can be put in (#396), in the order of their paths: each
    // its "id", its "path", "Study › Left cabinet › Shelf 2", its "name" and
    // the id of the spot it is in ("parent", empty at the top). With `outside`
    // (an id), not that spot nor any inside it: where it can be moved (#397).
    Q_INVOKABLE QVariantList spots(const QString &outside = QString()) const;
    // Where something said to be in the spot `id` stands: that spot, or the nearest above it still there.
    Q_INVOKABLE QString standing(const QString &id) const;
    // Adds the spot `path` names inside the spot `in` (an id; empty for the
    // top), with each above it in the path that isn't there (Spots::add).
    // Answers its "id", or "problem": why not, in the window's words.
    Q_INVOKABLE QVariantMap addSpot(const QString &path, const QString &in);
    // A spot renamed, moved into the spot `into` (empty: to the top) with all
    // in it, or removed, what stood in it going to the spot above (#397).
    // Each answers what was done ("said") or why not ("problem"), in the
    // window's words.
    Q_INVOKABLE QVariantMap renameSpot(const QString &id, const QString &name);
    Q_INVOKABLE QVariantMap moveSpot(const QString &id, const QString &into);
    Q_INVOKABLE QVariantMap removeSpot(const QString &id);

signals:
    // A copy or a spot was written: what shows books is to read them again.
    void wrote();

private:
    LibraryOf m_library;
};
