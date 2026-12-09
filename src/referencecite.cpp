#include "referencecite.h"

#include <QRegularExpression>
#include <algorithm>

#include "formats.h"
#include "wikidata.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QString compared(const QString &words) { return Wikidata::Source::compared(words); }

// The number a label gives a chapter by ("Chapter 3", "3", "3. The Road"),
// or none for a label that is no number.
[[nodiscard]] std::optional<int> numberOf(const QString &label) {
    static const QRegularExpression numbered(u"^(?:chapter\\s+)?(\\d{1,4})(?:$|[^\\d])"_s);
    const auto match = numbered.match(label);
    return match.hasMatch() ? std::optional(match.captured(1).toInt()) : std::nullopt;
}

// Whether a title begins with the label, as words: "chapter 3: the road" with "chapter 3".
[[nodiscard]] bool beginsWith(const QString &title, const QString &label) {
    return title.startsWith(label) && (title.size() == label.size() || !title.at(label.size()).isLetterOrNumber());
}

// The sections of the entries that pass, when they are one.
template <typename Test> [[nodiscard]] std::optional<int> onlyOne(const QList<TocEntry> &contents, Test test) {
    std::optional<int> found;
    for (const TocEntry &entry : contents) {
        if (!test(compared(entry.title)))
            continue;
        if (found && *found != entry.section)
            return std::nullopt;
        found = entry.section;
    }
    return found;
}

} // namespace

ReferenceCite::ReferenceCite(const Library &library, qint64 book) : m_library(library), m_book(book) {}

std::optional<int> ReferenceCite::section(const QList<TocEntry> &contents, const QString &label) {
    const QString wanted = compared(label);
    if (wanted.isEmpty())
        return std::nullopt;
    // The same words, else a title that begins with them, else the same number.
    if (const auto same = onlyOne(contents, [&wanted](const QString &title) { return title == wanted; }))
        return same;
    if (const auto begun = onlyOne(contents, [&wanted](const QString &title) { return beginsWith(title, wanted); }))
        return begun;
    const auto number = numberOf(wanted);
    if (!number)
        return std::nullopt;
    return onlyOne(contents, [number](const QString &title) { return numberOf(title) == number; });
}

std::optional<qint64> ReferenceCite::bookTitled(const QString &title) const {
    const QString wanted = compared(title);
    const Graph graph(m_library);
    std::optional<qint64> found;
    for (const Book &book : m_library.books()) {
        if (compared(book.meta.title) != wanted || (book.id != m_book && !graph.together(m_book, book.id)))
            continue;
        // Two books of the title: which one is meant isn't sure.
        if (found)
            return std::nullopt;
        found = book.id;
    }
    return found;
}

const QList<TocEntry> &ReferenceCite::contentsOf(qint64 book) {
    if (const auto known = m_contents.constFind(book); known != m_contents.cend())
        return *known;
    QList<TocEntry> contents;
    const auto found = m_library.book(book);
    if (const QString format = found ? Formats::openedAs(found->formats) : QString(); !format.isEmpty())
        if (const auto document = Formats::open(m_library.formatPath(book, format)))
            contents = document->toc();
    return *m_contents.insert(book, contents);
}

std::optional<GraphPlace> ReferenceCite::place(const LookedUp::Claim &claim) {
    const auto book = bookTitled(claim.work);
    if (!book)
        return std::nullopt;
    const auto section = ReferenceCite::section(contentsOf(*book), claim.chapter);
    if (!section)
        return std::nullopt;
    return GraphPlace{*book, *section, 1.0};
}
