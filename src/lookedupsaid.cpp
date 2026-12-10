#include "lookedupsaid.h"

#include <algorithm>

namespace {

[[nodiscard]] bool sameName(const QString &one, const QString &other) {
    return one.simplified().compare(other.simplified(), Qt::CaseInsensitive) == 0;
}

} // namespace

QList<LookedUpSaid::Said> LookedUpSaid::of(const QList<GraphFact> &facts, const GraphKnown &told) {
    QList<Said> said;
    for (const GraphFact &fact : facts) {
        if (fact.kind != LookedUp::factKind() || !told(fact.revealed.place))
            continue;
        const auto found = LookedUp::Fact::parse(fact.value);
        if (found && found->state == LookedUp::State::Found && found->claim && found->page && !found->link.isEmpty())
            said << Said{.claim = *found->claim, .work = found->work, .page = *found->page, .link = found->link};
    }
    return said;
}

std::optional<LookedUpSaid::Said> LookedUpSaid::named(const QList<Said> &said, const QString &name) {
    const auto one = std::ranges::find_if(
        said, [&name](const Said &each) { return each.claim.kind == LookedUp::Claim::Kind::Name && sameName(each.claim.name, name); });
    return one == said.end() ? std::nullopt : std::optional(*one);
}

std::optional<LookedUpSaid::Said> LookedUpSaid::related(const QList<Said> &said, const QString &relation, const QStringList &other) {
    const auto one = std::ranges::find_if(said, [&](const Said &each) {
        const QString kept = each.claim.relation();
        return !kept.isEmpty() && kept == relation
               && std::ranges::any_of(other, [&each](const QString &name) { return sameName(each.claim.name, name); });
    });
    return one == said.end() ? std::nullopt : std::optional(*one);
}
