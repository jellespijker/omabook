#pragma once

#include <QList>
#include <QMultiHash>
#include <QSet>
#include <QString>
#include <optional>

#include "graph.h"
#include "graphpassages.h"
#include "library.h"

// What a model is shown of what the graph already holds, as it reads a book
// (graphbuilder.h): the things of the book and of the earlier books of its
// series that the text could touch, and what other books hold that it could
// be about too.
namespace GraphBuild {

// What a book's graph is drawn from: the things known of it and of the
// earlier books of its series, findable by any of their names.
struct Scene {
    QList<GraphNode> nodes;
    QMultiHash<QString, int> byName; // a name or alias, lower case, to its nodes
    QSet<qint64> books;              // this book and the others of its series
    QString qualifier;               // the series, or the title of a book in none

    const GraphNode *find(const QString &name, const QString &kind = {}) const {
        const QString key = name.simplified().toLower();
        // A place and a person can share a name: the one of the kind asked
        // for is taken where there is one.
        const GraphNode *any = nullptr;
        const QList<int> called = byName.values(key);
        for (const int index : called) {
            const GraphNode &node = nodes.at(index);
            if (kind.isEmpty() || node.kind == kind)
                return &node;
            any = &node;
        }
        return any;
    }
};

// The things known of a book and of the earlier books of its series, whole,
// for matching an answer to them. With `upTo`, the book's own things as its
// reader knows them there. What goes into a request is cut further (known()).
[[nodiscard]] Scene sceneOf(const Library &library, qint64 bookId, const std::optional<GraphPlace> &upTo = std::nullopt);

// What the graph knows that these passages could touch, as the model is
// shown it: things of this book and the earlier books of its series whose
// names occur in the text and the threads still open, with their summaries;
// then the most recently met of the rest by name only. Bounded whatever the
// size of the graph, and of other books only what their reader has reached
// (GraphContext::asTold): a re-read finds the graph further on than the page
// it is at, and none of that goes with the page.
QString known(const Library &library, qint64 bookId, const QList<Passage> &passages);
// What the general graph holds from the reader's OTHER books that these
// passages could be about too, as the model is shown it, each with the book
// it is from: the themes, real-world topics and ideas that the text's words
// point at (and failing that the ones most lately met), and the groups and
// places whose name the text holds. Only what the reader of those books has
// reached, by name and one line, and at most forty of them, so two books
// that share a theme meet in one node.
QString elsewhere(const Library &library, qint64 bookId, const QList<Passage> &passages);

} // namespace GraphBuild
