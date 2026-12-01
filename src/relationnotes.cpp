#include "relationnotes.h"

#include <QSet>
#include <QStringList>
#include <limits>
#include <optional>

#include "edgenotes.h"
#include "library.h"
#include "spaces.h"
#include "unplacednotes.h"

using namespace Qt::StringLiterals;

namespace {

// Before a key of the "placed" part, as EdgeNotes names it.
constexpr QLatin1StringView placedPart{"placed:"};

// The latest of the notes offered that the reader knows the place of; of two
// at one place, the one offered last.
class Latest {
public:
    explicit Latest(const GraphKnown &knows) : m_knows(&knows) {}
    void offer(const GraphPlace &at, const QString &note) {
        if (!note.isEmpty() && (*m_knows)(at) && (!m_at || m_at->notAfter(at))) {
            m_at = at;
            m_note = note;
        }
    }
    [[nodiscard]] const QString &note() const noexcept { return m_note; }

private:
    const GraphKnown *m_knows;
    std::optional<GraphPlace> m_at;
    QString m_note;
};

// A book of the relation's notes, by its number here.
[[nodiscard]] QString latestOf(const Library &library, const RelationNotes::Kept &kept, qint64 book, const GraphKnown &knows) {
    Latest latest(knows);
    if (book == kept.learned.bookId)
        latest.offer(UnplacedNotes::waitsFor(library, book, kept.note).value_or(kept.learned), kept.note);
    QList<std::pair<GraphPlace, QString>> placed;
    QSet<QString> placedWords;
    const QJsonObject all = kept.notes.value("placed"_L1).toObject();
    for (auto note = all.begin(); note != all.end(); ++note) {
        const auto at = EdgeNotes::placedOf(placedPart + note.key());
        if (!at || Spaces::localId(library, u"book"_s, at->book) != book)
            continue;
        placed.append({GraphPlace{book, at->place}, note.value().toString()});
        placedWords.insert(note.value().toString());
    }
    // What the book is noted with no place for: told at its end alone.
    const QJsonObject books = kept.notes.value("books"_L1).toObject();
    for (auto note = books.begin(); note != books.end(); ++note)
        if (!placedWords.contains(note.value().toString()) && Spaces::localId(library, u"book"_s, note.key()) == book)
            latest.offer({book, std::numeric_limits<int>::max(), 1.0}, note.value().toString());
    for (const auto &[at, note] : std::as_const(placed))
        latest.offer(at, note);
    return latest.note();
}

// The books that noted the relation, by global id.
[[nodiscard]] QStringList noting(const QJsonObject &notes) {
    QStringList books = notes.value("books"_L1).toObject().keys();
    const QStringList placed = notes.value("placed"_L1).toObject().keys();
    for (const QString &key : placed)
        if (const auto at = EdgeNotes::placedOf(placedPart + key))
            books << at->book;
    books.sort();
    books.removeDuplicates();
    return books;
}

} // namespace

QString RelationNotes::told(const Graph &graph, const Kept &kept, const GraphKnown &knows) {
    const Library &library = graph.library();
    if (graph.tenant()) {
        const QString hand = kept.notes.value("tenants"_L1).toObject().value(graph.tenant()->globalId()).toString();
        if (!hand.isEmpty())
            return hand;
    }
    const qint64 own = kept.learned.bookId;
    if (own == 0 && !kept.note.isEmpty())
        return kept.note;
    if (own > 0 && graph.sees(own))
        if (const QString said = latestOf(library, kept, own, knows); !said.isEmpty())
            return said;
    for (const QString &gid : noting(kept.notes)) {
        const qint64 book = Spaces::localId(library, u"book"_s, gid);
        if (book <= 0 || book == own || !graph.sees(book))
            continue;
        if (const QString said = latestOf(library, kept, book, knows); !said.isEmpty())
            return said;
    }
    return {};
}

QJsonObject RelationNotes::placed(const Library &library, QJsonObject notes, const GraphPlace &at, const QString &said) {
    const QString book = at.bookId > 0 && !said.isEmpty() ? Spaces::bookId(library, at.bookId) : QString();
    if (book.isEmpty() || UnplacedNotes::waitsFor(library, at.bookId, said))
        return notes;
    QJsonObject part = notes.value("placed"_L1).toObject();
    part.insert(EdgeNotes::placedKey(book, {.section = at.section, .fraction = at.fraction}).sliced(placedPart.size()), said);
    notes.insert("placed"_L1, part);
    return notes;
}
