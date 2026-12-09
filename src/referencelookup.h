#pragma once

#include <QList>
#include <QStringList>
#include <QtTypes>
#include <memory>

#include "graph.h"
#include "historylookup.h"
#include "library.h"
#include "referencework.h"
#include "referenceworks.h"

// Looking a book's things up in the reference works (#442, ADR 0025), as far
// as the reader has read: what the graph build and "bring up to date" run.
// Wikidata is the first, built in: its events of real history are dated as
// ADR 0020 says (historylookup.h), its rules unchanged. Then each work of a
// plugin that covers the book is asked about the things newly met in it:
//
// - Only the thing's name leaves the computer, then the ids of the pages the
//   work answered, to the host it declared (referencerequest.h).
// - A page goes by the name exactly (its title or another name of it, case,
//   accents and a leading article aside). Among several, the model chooses
//   only among them, shown the passage read, or the person is asked and
//   nothing is placed.
// - Each claim of the page is kept at the place its citation points to
//   (referencecite.h), or not at all: another name as one the thing goes by
//   from there, sameness as a "same as" relation (never a merge), an event's
//   order as a "before" or "after" relation, and its date for the chronology,
//   which ranks it below what a book says and what was put in by hand.
// - What the plugin answers is bounded and checked; what is out of bounds is
//   refused and counted.
namespace ReferenceLookup {

using HistoryLookup::How;
using Works = QList<std::shared_ptr<Reference::Work>>;

struct Done {
    int looked = 0;   // things asked about, Wikidata's events among them
    int dated = 0;    // of those, events Wikidata placed by its date
    int placed = 0;   // claims of reference works kept at their citations
    int asked = 0;    // waiting for the person's word
    int refused = 0;  // answers of a plugin out of bounds, refused
    int requests = 0; // of the model
    QStringList problems;
};

// Whether things of a book up to a place wait to be looked up in a work, Wikidata among them.
[[nodiscard]] bool due(const Library &library, qint64 book, const GraphPlace &upTo, const Works &works = ReferenceWorks::all());
// Looks those up. Nothing is asked of a work that is off, or doesn't cover the book.
Done run(const Library &library, qint64 book, const GraphPlace &upTo, const How &how, const Works &works = ReferenceWorks::all());
// The most requests to the works a run would make, for an estimate.
[[nodiscard]] int requests(const Library &library, qint64 book, const GraphPlace &upTo, const Works &works = ReferenceWorks::all());

} // namespace ReferenceLookup
