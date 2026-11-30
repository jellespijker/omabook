#pragma once

#include <QJsonObject>
#include <QtTypes>
#include <functional>
#include <optional>

#include "graphbuilder.h"
#include "library.h"

namespace GraphOps {

// How far a build goes, and what it takes in.
struct Goal {
    std::optional<GraphPlace> upTo; // as far as the book was read, when empty
    bool whole = false;             // to the end of the book, read or not
    bool again = false;             // from the first page
    // Whether the chapters read are described too; the setting's word when empty.
    std::optional<bool> describes;
};

// Brings the graph of a book up to a place with the model, in as many
// requests as it takes: {"requests", "nodes", "edges", "sent", "complete",
// "up_to", "chronology" (GraphBuild::Timed), "described", "problems"}. The
// chapters it takes in that the reader has read are described too
// (graphdescribe.h), unless that is switched off; one that can't be is among
// the problems, and the next build asks again.
QJsonObject build(Library &library, qint64 bookId, const Goal &goal, const GraphBuild::Asker &ask,
                  const std::function<void(const GraphBuild::Built &)> &said = {});

} // namespace GraphOps
