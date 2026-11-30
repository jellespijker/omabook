#include "graphgrowth.h"

#include <QJsonArray>

#include "bookops.h"
#include "graphdescribe.h"
#include "settings.h"

namespace {

[[nodiscard]] QJsonObject problem(const QString &why) { return {{"error", why}}; }

} // namespace

QJsonObject GraphOps::build(Library &library, qint64 bookId, const Goal &goal, const GraphBuild::Asker &ask,
                            const std::function<void(const GraphBuild::Built &)> &said) {
    if (!library.book(bookId))
        return problem(QString("There is no book %1 in the library.").arg(bookId));
    QString error;
    const auto document = BookOps::open(&library, QString::number(bookId), &error);
    if (!document)
        return problem(error);
    // As far as it was read, unless a place is named: the graph of a book
    // is not to run ahead of its reader by itself.
    const Progress read = library.progress(bookId);
    const GraphPlace end = goal.whole ? GraphPlace{bookId, document->count() - 1, 1.0} : goal.upTo.value_or(GraphPlace{bookId, read.place});
    if (!goal.whole && !goal.upTo && read.percent <= 0)
        return problem("This book has not been read yet, and its graph goes no further than its reader. Name a section "
                       "with --upto, or take the whole book with --all.");
    std::optional<GraphKeep> keep;
    if (goal.again)
        keep = GraphBuild::startOver(library, bookId);
    const auto built = GraphBuild::build(library, *document, bookId, end, ask, {.said = said, .keep = keep ? &*keep : nullptr});
    // Nothing at all could be asked: that is a failure, not a thin graph.
    if (!built.complete && built.requests == 0)
        return problem(built.problems.value(0, "The graph could not be built."));
    // A build that stopped early asks nothing more: the next one describes what it took in.
    const GraphDescribe::Done described =
        built.complete ? GraphDescribe::after(library, *document, built.upTo, ask, goal.describes.value_or(Settings().graphDescribes()))
                       : GraphDescribe::Done{};
    QStringList problems = built.problems;
    if (!described.problem.isEmpty())
        problems << described.problem;
    return {{"book", bookId},
            {"requests", built.requests + described.requests},
            {"nodes", built.nodes},
            {"edges", built.edges},
            {"sent", built.sent},
            {"complete", built.complete},
            {"up_to", QJsonObject{{"book", bookId}, {"section", built.upTo.section}, {"fraction", built.upTo.fraction}}},
            {"chronology", built.times.toJson()},
            {"described", described.chapters},
            {"problems", QJsonArray::fromStringList(problems)}};
}
