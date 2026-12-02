#include "scandecision.h"

#include <QHash>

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
