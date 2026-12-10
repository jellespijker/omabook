#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>

#include "ai.h"
#include "document.h"
#include "graph.h"
#include "graphkeep.h"
#include "graphpassages.h"
#include "graphscene.h"
#include "graphtimes.h"
#include "library.h"

// Growing the knowledge graph from what is read. The model is shown only the
// text read since the graph of the book was last brought up to date, and the
// few known things that text could touch; it answers with nodes and edges as
// JSON, which are laid into the graph with the place each was learned at. A
// note of the kind "graph" kept with the book marks how far that got, so no
// page is ever sent twice and nothing past the reader's place is sent at all.
namespace GraphBuild {

// The most text sent with one request, in characters (some six thousand
// tokens): a chapter or two. Longer stretches are cut into several requests.
constexpr qsizetype chunkSize = 24000;
// Less than this since the last time is not worth a request yet.
constexpr qsizetype worthAsking = 1500;

// Passages (graphpassages.h) as requests: each at most `most` characters, cut between
// paragraphs where a section is longer than that.
QList<QList<Passage>> chunks(const QList<Passage> &passages, qsizetype most = chunkSize);

// How far the graph of a book has been built; nothing when it never was.
std::optional<GraphPlace> builtTo(const Library &library, qint64 bookId);
void setBuiltTo(Library &library, qint64 bookId, const GraphPlace &place);
// Forgets how far it got, so the next build starts at the first page. What
// is in the graph stays, and is brought up to date rather than doubled: what
// that build keeps to, so nothing done by hand is undone, is the answer.
[[nodiscard]] GraphKeep startOver(Library &library, qint64 bookId);

// What a request of these passages asks: with what the graph knows that they
// could touch (graphscene.h), cut at the reader's place.
AiRequest request(const Library &library, qint64 bookId, const QList<Passage> &passages);

struct Applied {
    bool understood = false; // the answer held the JSON asked for
    int nodes = 0, edges = 0;
    Timed times; // what it said of when its events happen
};
// Lays a model's answer into the graph. Every node and edge is placed in
// the passages it came from, never after their end; an answer that is not
// the JSON asked for changes nothing. With `keep`, text read again, only what
// it admits is written.
Applied apply(const Library &library, qint64 bookId, const QList<Passage> &passages, const QString &answer, GraphKeep *keep = nullptr);

// Asks a model one thing and waits; BookOps::ask is one.
using Asker = std::function<bool(const AiRequest &request, QString *answer, QString *error)>;

struct Built {
    int requests = 0, nodes = 0, edges = 0;
    qsizetype sent = 0;       // characters of the book's text sent
    Timed times;              // the times of events noted, and those dropped
    QStringList problems;     // answers that could not be read, and the call that failed
    bool complete = false;    // it got as far as was asked
    GraphPlace upTo;          // how far the graph of the book now goes
};
// What a build tells and keeps to.
struct Hooks {
    std::function<void(const Built &)> said; // hears of each request as it is answered
    GraphKeep *keep = nullptr;               // for a build that reads text again
    // Looks what was met up in the reference works when the build is done
    // (referencelookup.h): the events named as real history in Wikidata, when
    // that lookup is on, and the things of a covered book in a plugin's work.
    // A hub looks nothing up.
    bool lookUp = true;
};
// Brings the graph of a book up to a place, a request at a time, each
// starting where the last ended. A call that fails stops it there, to be
// picked up the next time; an answer that can't be read is passed over.
Built build(Library &library, const Document &document, qint64 bookId, const GraphPlace &upTo, const Asker &ask, const Hooks &hooks = {});

} // namespace GraphBuild
