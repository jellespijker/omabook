#include "chronologyhistory.h"

#include "lookedup.h"

namespace {

// The date a reference work gives an event (lookedup.h), at the place it
// cites, as the reader knows it: the latest kept of those known.
[[nodiscard]] std::optional<Chronology::Dated> fromWork(const QList<GraphFact> &facts, const GraphKnown &known) {
    std::optional<Chronology::Dated> dated;
    for (const GraphFact &fact : facts) {
        if (fact.kind != LookedUp::factKind() || !known(fact.revealed.place) || (dated && dated->fact > fact.id))
            continue;
        const auto said = LookedUp::Fact::parse(fact.value);
        if (!said || said->state != LookedUp::State::Found || !said->page || !said->claim
            || said->claim->kind != LookedUp::Claim::Kind::Date || !said->claim->time)
            continue;
        const History::Item item{.id = said->page->id,
                                 .label = said->page->title,
                                 .description = {},
                                 .julian = false,
                                 .time = *said->claim->time,
                                 .link = said->link};
        dated = Chronology::Dated{.time = item.time, .revealed = fact.revealed, .fact = fact.id, .looked = item};
    }
    return dated;
}

} // namespace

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
    // Wikidata's word on a real event comes first; else a reference work's (#442).
    if (!standing || !standing->note.dates())
        return fromWork(facts, known);
    const std::optional<History::Item> &item = standing->note.item;
    if (!item)
        return std::nullopt;
    return Dated{.time = item->time, .revealed = standing->revealed, .fact = standing->fact, .looked = item};
}
