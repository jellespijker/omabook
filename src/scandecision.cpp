#include "scandecision.h"

#include <QHash>
#include <QSet>
#include <optional>
#include <utility>

#include "curation.h"

using namespace Qt::StringLiterals;

namespace {

// Whether two books' details are of one book, by the tidy's sure rules.
[[nodiscard]] bool sameBook(const BookMeta &one, const BookMeta &other) {
    const QList<Proposal> found = Curation::duplicates({Book{.id = 1, .meta = one}, Book{.id = 2, .meta = other}});
    return !found.isEmpty() && found.first().kind == "duplicate"_L1 && !found.first().unsure;
}

// The rules at work on one scene: what they decided so far, and what that took.
class Rules {
public:
    explicit Rules(const ScanDecision::Scene &scene) : m_scene(scene) {}

    ScanDecision::Decided decided;

    // What becomes of the reading at `place`, the readings before it decided.
    [[nodiscard]] ScanDecision::Outcome of(qsizetype place) {
        const ScanDecision::Seen &seen = m_scene.seen.at(place);
        if (!seen.looked)
            return ScanDecision::Wait{.why = seen.looked.error()};
        const QString spot = m_scene.spots.value(seen.photo);
        const QString overlapping = overlappingOf(seen.photo);
        if (overlapping.isEmpty())
            return copyOf(place, *seen.looked);
        // Which copy of the book there this is: counted in its photo, and the same in every photo of the spot.
        const QString book = seen.looked->book > 0 ? u"b%1"_s.arg(seen.looked->book) : u"w"_s + seen.looked->work;
        const qsizetype nth = m_counted[u"%1\n%2"_s.arg(seen.photo).arg(book)]++;
        const QString copy = u"%1\n%2\n%3"_s.arg(overlapping, book).arg(nth);
        if (const auto first = m_copies.constFind(copy); first != m_copies.cend())
            return ScanDecision::SameAs{.first = *first};
        m_copies.insert(copy, place);
        if (spot.isEmpty() || seen.looked->book <= 0)
            return copyOf(place, *seen.looked);
        return standing(*seen.looked, Scans::isbnOf(seen.reading.read), spot);
    }

    // The copies in the photos' spots that no reading was.
    void leaveUnseen() {
        for (const ScanDecision::Standing &copy : m_scene.copies)
            if (!copy.spot.isEmpty() && m_scene.spots.contains(copy.spot) && !m_taken.contains(copy.copy))
                decided.notSeen << copy.copy;
    }

private:
    // What the photo overlaps with: the photos of its spot, else the frames
    // of its video (#387); nothing for a photo of no spot on its own.
    [[nodiscard]] QString overlappingOf(qsizetype photo) const {
        if (const QString spot = m_scene.spots.value(photo); !spot.isEmpty())
            return u"s"_s + spot;
        const qsizetype take = m_scene.takes.value(photo);
        return take != 0 ? u"t%1"_s.arg(take) : QString();
    }

    // A copy, as of a photo of no spot: of the library's book, or of the book the reading makes or one before it made.
    [[nodiscard]] ScanDecision::Outcome copyOf(qsizetype place, const ScanDecision::Known &known) {
        if (known.book > 0)
            return ScanDecision::CopyOfBook{.book = known.book};
        if (const auto first = m_made.constFind(known.work); first != m_made.cend())
            return ScanDecision::CopyOfNewBook{.first = *first};
        m_made.insert(known.work, place);
        return ScanDecision::NewBook{};
    }

    // A copy of the library's book seen in a spot: one of its copies, by where it stands, or else a new one.
    [[nodiscard]] ScanDecision::Outcome standing(const ScanDecision::Known &known, const QString &isbn, const QString &spot) {
        if (const auto there = take(known.book, isbn, [&spot](const QString &at) { return at == spot; }))
            return ScanDecision::ThisCopy{.copy = there->copy, .completes = !isbn.isEmpty() && there->isbn.isEmpty(), .places = false};
        if (const auto nowhere = take(known.book, isbn, [](const QString &at) { return at.isEmpty(); }))
            return ScanDecision::ThisCopy{.copy = nowhere->copy, .completes = !isbn.isEmpty() && nowhere->isbn.isEmpty(), .places = true};
        if (const auto elsewhere = take(known.book, isbn, [](const QString &) { return true; }))
            return ScanDecision::MovedOrSecond{.copy = elsewhere->copy};
        return ScanDecision::CopyOfBook{.book = known.book};
    }

    // The first of the book's copies not yet taken that stands where `at` says
    // and may be the one read: one of the ISBN read, else one of none.
    template <typename Where> [[nodiscard]] std::optional<ScanDecision::Standing> take(qint64 book, const QString &isbn, const Where &at) {
        const auto may = [&](const ScanDecision::Standing &copy, bool sameIsbn) {
            return copy.book == book && !m_taken.contains(copy.copy) && at(copy.spot)
                   && (sameIsbn ? !isbn.isEmpty() && copy.isbn == isbn : copy.isbn.isEmpty() || isbn.isEmpty());
        };
        for (const bool sameIsbn : {true, false})
            for (const ScanDecision::Standing &copy : m_scene.copies)
                if (may(copy, sameIsbn)) {
                    m_taken.insert(copy.copy);
                    return copy;
                }
        return std::nullopt;
    }

    const ScanDecision::Scene &m_scene;  // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): lives for one decide()
    QHash<QString, qsizetype> m_made;    // the new books so far, each by the place of the reading that makes it
    QHash<QString, qsizetype> m_counted; // how many copies of a book each photo of a spot saw so far
    QHash<QString, qsizetype> m_copies;  // each copy seen in a spot, by the place of the reading that first saw it
    QSet<qint64> m_taken;                // the copies the library has that a reading was
};

} // namespace

ScanDecision::Decided ScanDecision::decide(const Scene &scene) {
    Rules rules(scene);
    for (qsizetype place = 0; place < scene.seen.size(); ++place)
        rules.decided.outcomes << rules.of(place);
    rules.leaveUnseen();
    return std::move(rules.decided);
}

std::expected<qsizetype, Scans::Finding::Why> ScanDecision::agreeing(const Typed &typed, const QList<BookMeta> &answers,
                                                                     bool everyCatalogAnswered) {
    QList<qsizetype> agreed;
    for (qsizetype place = 0; place < answers.size(); ++place) {
        // With no author typed there is none to disagree with: the answer's own stand in.
        BookMeta asTyped;
        asTyped.title = typed.title;
        asTyped.authors = typed.authors.isEmpty() ? answers.at(place).authors : typed.authors;
        if (sameBook(asTyped, answers.at(place)))
            agreed << place;
    }
    if (agreed.isEmpty())
        return std::unexpected(everyCatalogAnswered ? Scans::Finding::Why::Unknown : Scans::Finding::Why::NotLookedUp);
    for (const qsizetype other : agreed.mid(1))
        if (!sameBook(answers.at(agreed.first()), answers.at(other)))
            return std::unexpected(Scans::Finding::Why::Several);
    return agreed.first();
}
