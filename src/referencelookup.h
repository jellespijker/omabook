#pragma once

#include <QList>
#include <QStringList>
#include <QtTypes>
#include <expected>
#include <functional>
#include <memory>
#include <optional>

#include "document.h"
#include "failure.h"
#include "graph.h"
#include "historylookup.h"
#include "library.h"
#include "lookedup.h"
#include "referencework.h"

// Looking a book's things up in the reference works (#442, ADR 0026), as far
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
// - A page found by another name of its, not its title, is the thing's only
//   from the place the page cites that name: no claim of it is told before.
//
// The works are passed in: those of the plugins running here
// (ReferenceWorks::all()). A hub runs none of this: it looks nothing up, and
// what was found reaches it through the log (hubgraphjob.cpp).
namespace ReferenceLookup {

using HistoryLookup::How;
using HistoryLookup::Model;
using Works = QList<std::shared_ptr<Reference::Work>>;

// What Wikidata's lookup did (looked counts the things of every work), and
// what the plugins' works did besides.
struct Done : HistoryLookup::Done {
    int placed = 0;  // claims of reference works kept at their citations
    int refused = 0; // answers of a plugin out of bounds, refused
};

// Whether things of a book up to a place wait to be looked up in Wikidata or `works`.
[[nodiscard]] bool due(const Library &library, qint64 book, const GraphPlace &upTo, const Works &works);
// Looks those up. Nothing is asked of a work that is off, or doesn't cover the book.
Done run(const Library &library, qint64 book, const GraphPlace &upTo, const How &how, const Works &works);
// What the graph build and "bring up to date" do: those of a book up to a
// place looked up, if any wait, the model shown the book as far as that.
// Nothing when none waited.
std::optional<Done> lookUpMet(const Library &library, const Document &document, const GraphPlace &upTo, const Model &model,
                              const std::function<bool()> &stop, const Works &works);
// The most requests to the works a run would make, for an estimate.
[[nodiscard]] int requests(const Library &library, qint64 book, const GraphPlace &upTo, const Works &works);

// A thing a work found several pages of, waiting for the person to say which it is.
struct Waiting {
    GraphNode thing;
    QString work; // the reference work's id
    QList<LookedUp::Page> candidates;
};

// The things the reader knows that wait for their word, in those of the works that are on.
[[nodiscard]] QList<Waiting> waiting(const Library &library, const GraphKnown &known, const Works &works);
// The person's word on a thing a work asked them about: the page it is, by
// its id among those found, read again from the work and placed as one that
// alone went by its name; or that it is none of them. `work` may be empty
// when only one work waits on the thing.
[[nodiscard]] std::expected<Done, Failure> pick(const Library &library, qint64 thing, const QString &work, const QString &id,
                                                const Works &works);
[[nodiscard]] std::expected<void, Failure> refuse(const Library &library, qint64 thing, const QString &work);

} // namespace ReferenceLookup
