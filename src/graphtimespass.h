#pragma once

#include <QList>
#include <QString>
#include <optional>

#include "ai.h"
#include "graphpassages.h"
#include "graphtimes.h"
#include "library.h"

class GraphKeep;

// A book's chronology made for a graph built before it had one (#318): only
// what is missing is asked for. The model is shown the text again with the
// names of the events the graph already holds there that have no time, and
// says only when each happens, in what order and on which timeline. No thing
// or relation of another kind is made, and a stretch with no such event isn't
// sent at all.
namespace GraphTimesPass {

// One request's passages, and the events first met in them that have no time.
struct Part {
    QList<GraphBuild::Passage> passages;
    QList<GraphNode> events; // each as its reader knows it at the end of the part
};
// Whether any event first met between those places has no time.
[[nodiscard]] bool due(const Library &library, qint64 bookId, const std::optional<GraphPlace> &after, const GraphPlace &upTo);
// What there is to ask between one place (the start when empty) and another.
// A part without events is among them, to be passed over.
[[nodiscard]] QList<Part> parts(const Library &library, qint64 bookId, const Document &document, const std::optional<GraphPlace> &after,
                                const GraphPlace &upTo);
[[nodiscard]] AiRequest request(const Library &library, qint64 bookId, const Part &part);
// Lays an answer into the graph, writing only what `keep` admits; nothing
// when it is not the JSON asked for.
[[nodiscard]] std::optional<GraphBuild::Timed> apply(const Library &library, qint64 bookId, const Part &part, const QString &answer,
                                                     GraphKeep &keep);

} // namespace GraphTimesPass
