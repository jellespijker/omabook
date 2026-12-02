#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

class Library;

// A book's paper copies as the window shows them (#395): listed in the
// book's details, where single copies are added, changed and removed, and
// counted for the Paper pill on a cover. Everything written goes through the
// copies' own operations (CopyOps), as the command line and the tools do.
class CopyDesk : public QObject {
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(CopyDesk)

public:
    using LibraryOf = std::function<Library *()>;
    explicit CopyDesk(LibraryOf library, QObject *parent = nullptr);
    ~CopyDesk() override = default;

    // A book's copies, in the order they were added: each as CopyOps::described
    // says it ("id", "name", "isbn", "edition", "year", "publisher", "note"),
    // and "about", the rest of what is known of it beside its name, in a line.
    Q_INVOKABLE QVariantList of(qint64 bookId) const;
    // How many copies a book has.
    Q_INVOKABLE int count(qint64 bookId) const;
    // A copy added to a book, changed, or removed. `details` are the fields
    // as typed, each one named ("year" as text, empty for none). Each answers
    // why not, in the window's words, and nothing when it was done.
    Q_INVOKABLE QString add(qint64 bookId, const QVariantMap &details);
    Q_INVOKABLE QString change(qint64 copyId, const QVariantMap &details);
    Q_INVOKABLE QString remove(qint64 copyId);

signals:
    // A copy was written: what shows books is to read them again.
    void wrote();

private:
    LibraryOf m_library;
};
