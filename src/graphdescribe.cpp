#include "graphdescribe.h"

#include <algorithm>

#include "aiversions.h"
#include "failure.h"
#include "graphcontext.h"
#include "styledescribe.h"
#include "styleprofile.h"

namespace {

// `goal`, or where the reader is before it; nothing for a book not begun.
[[nodiscard]] std::optional<GraphPlace> read(const Library &library, const GraphPlace &goal) {
    const GraphContext::Reach reach = GraphContext::reachOf(library, goal.bookId);
    if (!reach.any)
        return std::nullopt;
    return reach.all || goal.notAfter(reach.place) ? goal : reach.place;
}

// How far builds have dealt with a book's chapters; nowhere yet when empty.
[[nodiscard]] std::optional<BookPlace> dealt(const Library &library, qint64 book) {
    if (const auto record = AiVersions::of(library, book, AiVersions::Feature::Style))
        return record->to;
    // A graph made before descriptions came with it: nothing of it is owed.
    const auto built = GraphBuild::builtTo(library, book);
    return built ? std::optional(built->inBook()) : std::nullopt;
}

// Where a walk through a book may start: nothing before it is owed. A paged
// book's parts are made from the pages in order, so from just after one that
// was described.
[[nodiscard]] int startOf(const Document &document, const std::optional<BookPlace> &after, const QList<int> &described) {
    if (!after)
        return 0;
    if (document.kind() == Document::Flow)
        return after->section;
    int start = 0;
    for (const int section : described)
        if (section <= after->section)
            start = std::max(start, section + 1);
    return start;
}

} // namespace

QList<GraphBuild::Passage> GraphDescribe::owed(const Library &library, const Document &document, const GraphPlace &goal, bool again) {
    const qint64 book = goal.bookId;
    const std::optional<GraphPlace> upTo = read(library, goal);
    if (!upTo || !StyleProfile::readable(library, book))
        return {};
    const std::optional<BookPlace> after = again ? std::nullopt : dealt(library, book);
    if (after && !(*after < upTo->inBook()))
        return {};
    const QList<int> described = StyleProfile::describedSections(library, book);
    QList<GraphBuild::Passage> owed = StyleDescribe::chapters(document, *upTo, startOf(document, after, described));
    owed.removeIf([&](const GraphBuild::Passage &chapter) {
        return described.contains(chapter.section) || (after && !(*after < BookPlace{chapter.section, chapter.to}));
    });
    return owed;
}

void GraphDescribe::dealtWith(const Library &library, qint64 bookId, const QList<GraphBuild::Passage> &asked) {
    if (!asked.isEmpty())
        AiVersions::described(library, bookId, {asked.last().section, asked.last().to});
}

void GraphDescribe::passedOver(const Library &library, qint64 bookId, const GraphPlace &goal) {
    if (const auto upTo = read(library, goal))
        AiVersions::passedOver(library, bookId, upTo->inBook());
}

GraphDescribe::Done GraphDescribe::after(const Library &library, const Document &document, const GraphPlace &goal,
                                         const GraphBuild::Asker &ask, bool describe) {
    if (!describe) {
        passedOver(library, goal.bookId, goal);
        return {};
    }
    const QList<GraphBuild::Passage> wanted = owed(library, document, goal);
    const auto requests = StyleDescribe::requests(wanted);
    // Dealt with in order, and no further than the first request that left a
    // chapter out or whose answer couldn't be read: the next build asks again.
    qsizetype next = 0;
    const StyleDescribe::Kept kept = [&](const QList<GraphBuild::Passage> &asked, int described) {
        if (described < asked.size() || asked.first().section != requests.value(next).value(0).section)
            return;
        ++next;
        dealtWith(library, goal.bookId, asked);
    };
    const StyleDescribe::Asker asker = [&ask](const AiRequest &request) -> std::expected<QString, Failure> {
        QString answer;
        QString why;
        if (!ask(request, &answer, &why))
            return std::unexpected(Failure::said(why));
        return answer;
    };
    const StyleDescribe::Done sent = StyleDescribe::send(library, goal.bookId, wanted, asker, {}, kept);
    Done done{.requests = sent.requests, .chapters = sent.chapters, .problem = {}};
    if (!sent.problems.isEmpty())
        done.problem = Failure(Failure::Code::StyleDescribeLater, {sent.problems.join(u' ')}).text();
    return done;
}
