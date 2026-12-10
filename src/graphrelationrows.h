#pragma once

#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtTypes>
#include <functional>

#include "graph.h"
#include "lookedupsaid.h"

// What the details of a thing in the graph (GraphBrowser::describe) say of
// how it relates to other things, and of what a reference work's page
// placed of it (#451): each other name, "same as", "before" and "after" that
// came from a page says which page, with its link, as far as the reader
// knows the claim (lookedupsaid.h).
namespace GraphRelationRows {

// A thing among those around it, as the details show it.
struct Around {
    GraphView near;     // the things and relations around it
    QSet<qint64> far;   // of those, the things of other books
    bool scope = false; // the whole scope is shown, not a book
    // Whether a relation was learned where the reader knows it.
    GraphKnown known;
    // Whether the reader is told a claim of a page placed there: known, and not past a book's cut.
    GraphKnown told;
    // The title of the book a thing of another book is from.
    std::function<QString(const GraphNode &)> bookOf;
};

// Its relations: {edge, relation, note, outgoing, bookId, section, fraction,
// anchor, other, otherName, otherKind, across, otherFrom, lookedUp}, where
// lookedUp is the page that placed it (source()), or empty.
[[nodiscard]] QVariantList of(const Graph &graph, const GraphNode &node, const Around &around);
// Its other names that came from a page: {name, lookedUp}.
[[nodiscard]] QVariantList names(const GraphNode &node, const QList<LookedUpSaid::Said> &said);
// A page that said something: {work (the reference work's title), page (its title), link}.
[[nodiscard]] QVariantMap source(const LookedUpSaid::Said &said);

} // namespace GraphRelationRows
