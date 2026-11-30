#pragma once

#include <QCache>
#include <QList>
#include <QString>
#include <QVariantMap>

#include <cstddef>
#include <memory>

#include "library.h"

// A book as QML sees it: the shelf's roles and Backend::book share this, so
// a field has one name everywhere in the window.
QVariantMap bookToMap(const Book &book, const QString &libraryRoot);
// A plugin's launcher (ScriptPlugins::launchers) as a book is shown, with
// "launcher" true and "held" "launcher"; and as the Book it stands in for
// on the shelf, which only its title, author and description are of.
QVariantMap launcherToMap(const QVariantMap &launcher);
Book launcherBook(const QVariantMap &launcher);

// What a shelf holds: the library's books, then the launchers plugins put on
// it. Each book is kept once, as a Book. What a view reads of it is made when
// a view first asks, and only the last few hundred of those are kept: made
// for every book up front, they took several times what the books do (#356).
// What was shown of each is remembered as one number, to tell a change by.
class ShelfBooks {
public:
    ShelfBooks() = default;
    ShelfBooks(QList<Book> library, QList<QVariantMap> launchers, QString libraryRoot);

    [[nodiscard]] qsizetype size() const noexcept { return m_library.size() + m_launcherBooks.size(); }
    [[nodiscard]] const Book &at(qsizetype index) const;
    [[nodiscard]] const QList<Book> &library() const noexcept { return m_library; }
    [[nodiscard]] const QList<QVariantMap> &launchers() const noexcept { return m_launchers; }
    [[nodiscard]] const QString &root() const noexcept { return m_root; }

    // bookToMap of the book, or launcherToMap of the launcher.
    [[nodiscard]] QVariantMap shown(qsizetype index) const;
    // The same number for as long as shown() says the same.
    [[nodiscard]] std::size_t print(qsizetype index) const { return m_prints.at(index); }
    // Whether a view would be told nothing new by `other`.
    [[nodiscard]] bool looksAs(const ShelfBooks &other) const { return m_root == other.m_root && m_prints == other.m_prints; }

private:
    [[nodiscard]] QVariantMap made(qsizetype index) const;

    // More than any view shows at once, on the largest screen.
    static constexpr int keptAtMost = 400;

    QList<Book> m_library;
    QList<QVariantMap> m_launchers;
    QList<Book> m_launcherBooks;
    QString m_root;
    QList<std::size_t> m_prints;
    // What was last asked for: filled as views ask, so by a shelf that is only read.
    std::unique_ptr<QCache<qsizetype, QVariantMap>> m_kept;
};
