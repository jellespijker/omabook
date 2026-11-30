#pragma once

#include <QList>
#include <QtTypes>
#include <optional>

#include "chronology.h"
#include "graph.h"
#include "historynote.h"

// The looked-up date of an event (#321, historynote.h), as the chronology
// reads it: of the "history" facts revealed at a known place, the one that
// stands, and the time it gives. A looked-up time comes after what the person
// put in and after what a book says (chronologyorder.h).
namespace Chronology {

struct HistoryStanding {
    History::Note note;
    GraphMoment revealed;
    qint64 fact = 0;
};

// The note that stands (History::Note::outranks); nothing when none is known.
[[nodiscard]] std::optional<HistoryStanding> historyOf(const QList<GraphFact> &facts, const GraphKnown &known);
// The time it dates the event with; nothing when it dates none.
[[nodiscard]] std::optional<Dated> lookedUp(const QList<GraphFact> &facts, const GraphKnown &known);

} // namespace Chronology
