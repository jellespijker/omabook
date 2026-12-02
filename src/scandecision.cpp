#include "scandecision.h"

#include <QHash>

#include "curation.h"

using namespace Qt::StringLiterals;

namespace {

// Whether two books' details are of one book, by the tidy's sure rules.
[[nodiscard]] bool sameBook(const BookMeta &one, const BookMeta &other) {
    const QList<Proposal> found = Curation::duplicates({Book{.id = 1, .meta = one}, Book{.id = 2, .meta = other}});
    return !found.isEmpty() && found.first().kind == "duplicate"_L1 && !found.first().unsure;
}

} // namespace

ScanDecision::Decided ScanDecision::decide(const QList<Seen> &seen) {
    Decided decided;
    // The new books so far, each by the place of the reading that makes it.
    QHash<QString, qsizetype> made;
    for (qsizetype place = 0; place < seen.size(); ++place) {
        const auto &looked = seen.at(place).looked;
        if (!looked) {
            decided.outcomes << Wait{.why = looked.error()};
        } else if (looked->book > 0) {
            decided.outcomes << CopyOfBook{.book = looked->book};
        } else if (const auto first = made.constFind(looked->work); first != made.cend()) {
            decided.outcomes << CopyOfNewBook{.first = *first};
        } else {
            made.insert(looked->work, place);
            decided.outcomes << NewBook{};
        }
    }
    return decided;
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
