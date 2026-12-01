#pragma once

#include <QString>
#include <QStringList>
#include <optional>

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
// For a note of a relation learned in `bookId` that is listed, the place a
// reader of that book must know before being told it: how far its graph had
// been built, or past its end where that isn't known. Nothing for a note that
// isn't listed.
[[nodiscard]] std::optional<GraphPlace> waitsFor(const Library &library, qint64 bookId, const QString &note);

} // namespace UnplacedNotes
