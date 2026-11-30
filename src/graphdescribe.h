#pragma once

#include <QList>
#include <QString>

#include "document.h"
#include "graph.h"
#include "graphbuilder.h"
#include "graphpassages.h"
#include "library.h"

// Describing how a book is written is part of building its knowledge graph
// (#342): the chapters read are described (styledescribe.h) as the graph takes
// them in, by the same model, never past where the reader is, unless the
// setting says the graph alone.
//
// A build owes the chapters past those it has dealt with before (the style
// record of AiVersions): one not described, for a call that failed or an answer
// that couldn't be read, is asked about again by the next build. What a graph
// held before descriptions came with it, or took in with them switched off, is
// not: bringing the book up to date describes it, when asked (AiUpdate).
namespace GraphDescribe {

// The chapters a build that takes the graph as far as `goal` describes. With
// `again`, a build that reads the book anew, from the first one never described.
// Ask before the build or after it: it answers the same.
[[nodiscard]] QList<GraphBuild::Passage> owed(const Library &library, const Document &document, const GraphPlace &goal, bool again = false);
// One of a build's requests was answered and kept: the chapters asked about
// are dealt with, up to the last of them.
void dealtWith(const Library &library, qint64 bookId, const QList<GraphBuild::Passage> &asked);
// The graph went this far with describing switched off.
void passedOver(const Library &library, qint64 bookId, const GraphPlace &goal);

struct Done {
    int requests = 0, chapters = 0;
    QString problem; // why some weren't described, when any weren't; the build goes on
};
// After a build that took the graph as far as `goal`: has the chapters it owes
// described, or with `describe` false notes that they were passed over.
Done after(const Library &library, const Document &document, const GraphPlace &goal, const GraphBuild::Asker &ask, bool describe);

} // namespace GraphDescribe
