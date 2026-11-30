#include "chronologyhistory.h"

std::optional<Chronology::HistoryStanding> Chronology::historyOf(const QList<GraphFact> &facts, const GraphKnown &known) {
    std::optional<HistoryStanding> standing;
    for (const GraphFact &fact : facts) {
        if (fact.kind != History::factKind() || !known(fact.revealed.place))
            continue;
        // Of two that say as much, the one kept later.
        if (auto note = History::Note::parse(fact.value);
            note && (!standing || note->outranks(standing->note) || (!standing->note.outranks(*note) && fact.id > standing->fact)))
            standing = HistoryStanding{.note = std::move(*note), .revealed = fact.revealed, .fact = fact.id};
    }
    return standing;
}

std::optional<Chronology::Dated> Chronology::lookedUp(const QList<GraphFact> &facts, const GraphKnown &known) {
    const auto standing = historyOf(facts, known);
    if (!standing || !standing->note.dates())
        return std::nullopt;
    const std::optional<History::Item> &item = standing->note.item;
    if (!item)
        return std::nullopt;
    return Dated{.time = item->time, .revealed = standing->revealed, .fact = standing->fact, .looked = item};
}
