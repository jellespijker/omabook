#include "graphrelationrows.h"

#include <QHash>
#include <algorithm>

#include "referenceworks.h"

namespace {

using LookedUpSaid::Said;

// The page that placed a relation to `other`, if one did.
[[nodiscard]] QVariantMap placedBy(const QList<Said> &said, const QString &relation, const GraphNode &other) {
    const auto one = LookedUpSaid::related(said, relation, QStringList{other.name} + other.aliases());
    return one ? GraphRelationRows::source(*one) : QVariantMap();
}

// A relation of the thing to `other`, as a row of the details.
[[nodiscard]] QVariantMap row(const GraphEdge &edge, const GraphNode &other, bool outgoing, const GraphRelationRows::Around &around) {
    // "echoes Tide-binding, in The Salt Clock": a connection across
    // books says which book its other end is from.
    const bool elsewhere = around.far.contains(other.id) || (around.scope && edge.across());
    return {{"edge", edge.id},
            {"relation", edge.relation()},
            {"note", edge.note},
            {"outgoing", outgoing},
            {"bookId", edge.learned.bookId},
            {"section", edge.learned.section},
            {"fraction", edge.learned.fraction},
            {"anchor", edge.anchor},
            {"other", other.id},
            {"otherName", other.name},
            {"otherKind", other.kind},
            {"across", edge.across()},
            {"otherFrom", elsewhere && around.bookOf ? around.bookOf(other) : QString()}};
}

} // namespace

QVariantList GraphRelationRows::of(const Graph &graph, const GraphNode &node, const Around &around) {
    QHash<qint64, const GraphNode *> byId;
    for (const GraphNode &other : around.near.nodes)
        byId.insert(other.id, &other);
    // What a page placed is the claim of the thing it was looked up for: this
    // one's own, and, for a relation pointing at it, the other end's.
    const QList<Said> own = LookedUpSaid::of(graph.facts(node.id), around.told);
    QList<qint64> pointing;
    for (const GraphEdge &edge : around.near.edges)
        if (edge.target == node.id && edge.source != node.id)
            pointing << edge.source;
    const QHash<qint64, QList<GraphFact>> theirs = pointing.isEmpty() ? QHash<qint64, QList<GraphFact>>() : graph.factsOf(pointing);

    QVariantList relations;
    for (const GraphEdge &edge : around.near.edges) {
        if (edge.source != node.id && edge.target != node.id)
            continue;
        // A relation learned past the reader's place is one of the things ahead.
        if (edge.learned.bookId > 0 && !around.known(edge.learned))
            continue;
        const bool outgoing = edge.source == node.id;
        const GraphNode *other = byId.value(outgoing ? edge.target : edge.source);
        if (!other)
            continue;
        QVariantMap shown = row(edge, *other, outgoing, around);
        shown.insert("lookedUp", outgoing ? placedBy(own, edge.relation(), *other)
                                          : placedBy(LookedUpSaid::of(theirs.value(other->id), around.told), edge.relation(), node));
        relations << shown;
    }
    return relations;
}

QVariantList GraphRelationRows::names(const GraphNode &node, const QList<Said> &said) {
    QVariantList names;
    for (const QString &name : node.aliases())
        if (const auto one = LookedUpSaid::named(said, name))
            names << QVariantMap{{"name", name}, {"lookedUp", source(*one)}};
    return names;
}

QVariantMap GraphRelationRows::source(const Said &said) {
    // The work by the title it gives itself while its plugin is here, else by its plugin's name.
    QString work = said.work;
    const auto works = ReferenceWorks::all();
    const auto here = std::ranges::find(works, said.work, [](const auto &one) { return one->declaration().id; });
    if (here != works.end() && !(*here)->declaration().title.isEmpty())
        work = (*here)->declaration().title;
    return {{"work", work}, {"page", said.page.title}, {"link", said.link}};
}
