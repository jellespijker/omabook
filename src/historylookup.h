#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QtTypes>
#include <expected>
#include <functional>
#include <optional>

#include "failure.h"
#include "graph.h"
#include "graphbuilder.h"
#include "graphpassages.h"
#include "historynote.h"
#include "library.h"

// Dating the events of a book that are real history (#321, ADR 0020). The
// model reading a book names the events that really happened (historynote.h:
// "named"); here each of those, as far as the reader has read, is looked up
// by that name in Wikidata (wikidata.h), and the date comes from there, never
// from the model. Where one event goes by the name, it is placed. Where
// several do, the book's own date and else the model, shown the passage, may
// say which; when neither is clear, the person is asked and nothing is placed.
//
// Left alone: an event the book gives a date on a story's own calendar, one on
// a world's timeline or a branch, and every event of a book that departs from
// real history (ADR 0015). A person may still ask about one of those, and then
// only their own choice places it.
namespace HistoryLookup {

// What of a book's text speaks of the event revealed there, never past the
// reader; empty when it isn't at hand.
using Passage = std::function<QString(const GraphPlace &mention)>;
// Asks a model one thing and waits.
using Model = GraphBuild::Asker;

// The passage about a place, out of passages that were sent.
[[nodiscard]] Passage within(const QList<GraphBuild::Passage> &passages);

struct How {
    Passage passage;
    Model model;                // none: what only a model could tell apart is left to the person
    std::function<bool()> stop; // asked before every event
};

struct Done {
    int looked = 0;   // events asked about
    int dated = 0;    // of those, placed by a looked-up date
    int asked = 0;    // waiting for the person's word
    int requests = 0; // of the model
    QStringList problems;
};

// Whether events of a book up to a place wait to be looked up, with the lookup on.
[[nodiscard]] bool due(const Library &library, qint64 book, const GraphPlace &upTo);
// Looks those up. Nothing is asked of anyone when the lookup is off or none wait.
Done run(const Library &library, qint64 book, const GraphPlace &upTo, const How &how);

// One event the person asks about, in the book and at the place it was first
// met as far as they read. What is found is theirs to keep or refuse.
struct One {
    qint64 event = 0;
    GraphMoment revealed; // where the book speaks of it; of no book for one made by hand
    QString name;         // looked up by this
    QStringList languages;
};
[[nodiscard]] std::expected<History::Note, Failure> ask(const Library &library, const One &one, const How &how);
// The person's choice of a candidate (by its id), or that none of them is it.
[[nodiscard]] bool pick(const Library &library, qint64 event, const QString &id);
[[nodiscard]] bool refuse(const Library &library, qint64 event);

// The languages a book's names are searched in.
[[nodiscard]] QStringList languagesOf(const Library &library, qint64 book);
// Whether a book departs from real history: a timeline met in it branches off it.
[[nodiscard]] bool departs(const Graph &graph, qint64 book);

} // namespace HistoryLookup
