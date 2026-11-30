#pragma once

#include <QList>
#include <QStringList>

#include "graph.h"

class Library;

// The notes of relations that a library held before a note was kept with the
// place it was learned at (#341). An older Omabook let a passage further on
// replace a relation's note while the relation kept its earlier place, and
// which notes were taken so can't be told. So every note of a book's relation
// there was then is listed, with how far that book's graph had been built,
// which no passage it was learned in is past; a model is told such a note only
// to a reader who is that far, or, where how far isn't known, has read the
// book. The notes stay as they are, and a note written since is none of them.
//
// This library's own: it isn't logged, so a graph that comes from another
// computer after the upgrade is taken as it is.
namespace UnplacedNotes {

// The library's step to the format that lists them.
[[nodiscard]] QStringList step();
// Takes the note off each of `edges` that is listed and of whose book `knows`
// doesn't reach as far as its graph had been built. The relation stays.
void withhold(const Library &library, QList<GraphEdge> &edges, const GraphKnown &knows);

} // namespace UnplacedNotes
