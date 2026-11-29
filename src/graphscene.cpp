#include "graphscene.h"

#include <QHash>
#include <algorithm>
#include <ranges>

#include "graphcontext.h"
#include "prompts.h"

namespace {

// How much of the known graph goes with one request.
constexpr int mostDetailed = 40, mostNamed = 120, mostThreads = 10, mostEarlierBooks = 6;
constexpr qsizetype summaryRoom = 220;
// How much of the other books' part of the general graph goes with it.
constexpr int mostShared = 30, mostNamedElsewhere = 10, mostWeighed = 400;
constexpr qsizetype elsewhereRoom = 120;

QString line(const GraphNode &node, bool detailed) {
    QString text = node.name + " (" + node.kind;
    if (detailed && !node.aliases().isEmpty())
        text += "; also " + node.aliases().join(", ");
    text += ")";
    if (detailed && !node.summary.isEmpty())
        text += ": " + node.summary.simplified().left(summaryRoom);
    return text;
}

// The nodes of a view cut to what their reader knows: each as told by then,
// and a book's only when it was met by then.
[[nodiscard]] GraphView readerOnlyView(const Library &library, const Graph &graph, GraphView view, qint64 bookId,
                                       const std::optional<GraphPlace> &upTo) {
    const GraphContext::Reach reach = GraphContext::reachOf(library, bookId);
    const GraphKnown knows = GraphContext::readerKnows(library);
    const GraphKnown here = [&](const GraphPlace &at) { return upTo && at.bookId == upTo->bookId ? at.notAfter(*upTo) : knows(at); };
    view.nodes.removeIf([&](const GraphNode &node) {
        const auto met = graph.firstMet(node.id, bookId);
        return !met || !(upTo && bookId == upTo->bookId ? met->place.notAfter(*upTo) : reach.covers(met->place));
    });
    for (GraphNode &node : view.nodes)
        node = Graph::asKnown(node, graph.facts(node.id), bookId, here);
    return view;
}

// A thing of another book that these passages could be about, weighed by what they say.
struct Weighed {
    GraphNode node;
    int weight = 0;
};

// How much the text speaks of an idea: its name most, a word of it less.
[[nodiscard]] int weightOf(const GraphNode &node, const QString &text) {
    if (GraphContext::namedIn(node, text))
        return 10;
    return GraphContext::namedIn(node, text, true) ? 3 : 0;
}

// Weighed by what the text says: a name that is in it counts most, a word of
// a name less. A theme is seldom named by the text it runs through, so the
// ones no word points at still stand in line, the most lately met first, for
// the model to recognise.
[[nodiscard]] QList<Weighed> ideasFor(const Graph &graph, const QSet<qint64> &mine, const QString &text) {
    QList<Weighed> ideas;
    for (const QString &kind : {QString("theme"), QString("topic"), QString("concept")})
        for (const GraphNode &node : graph.find({}, kind, QString(), mostWeighed))
            if (!mine.contains(node.id))
                ideas.append({node, weightOf(node, text)});
    std::ranges::stable_sort(ideas, [](const Weighed &a, const Weighed &b) {
        return a.weight != b.weight ? a.weight > b.weight : a.node.updated > b.node.updated;
    });
    return ideas;
}

// The groups and places whose name the text holds.
[[nodiscard]] QList<Weighed> namedFor(const Graph &graph, const QSet<qint64> &mine, const QString &text) {
    QList<Weighed> named;
    for (const QString &kind : {QString("group"), QString("place")})
        for (const GraphNode &node : graph.find({}, kind, QString(), mostWeighed))
            if (!mine.contains(node.id) && GraphContext::namedIn(node, text))
                named.append({node, 10});
    return named;
}

// The book being read, and what it is looked at from.
struct Elsewhere {
    const Library &library;         // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    const Graph &graph;             // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    const GraphBuild::Scene &scene; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    qint64 bookId = 0;
};

// At most `most` of these, a line each: only what was met in another book, as
// far as that book was read, and as it was known there.
[[nodiscard]] QStringList linesOf(const Elsewhere &here, const QList<Weighed> &candidates, int most) {
    const GraphKnown knows = GraphContext::readerKnows(here.library);
    QHash<qint64, GraphContext::Reach> reaches;
    QStringList lines;
    for (const Weighed &candidate : candidates.mid(0, static_cast<qsizetype>(most) * 3)) {
        if (lines.size() >= most)
            break;
        for (const GraphPlace &at : here.graph.seen(candidate.node.id)) {
            // Nor of a book on another side of the library.
            if (here.scene.books.contains(at.bookId) || !here.graph.together(here.bookId, at.bookId))
                continue;
            if (!reaches.contains(at.bookId))
                reaches.insert(at.bookId, GraphContext::reachOf(here.library, at.bookId));
            const auto from = reaches.value(at.bookId).covers(at) ? here.library.book(at.bookId) : std::nullopt;
            if (!from)
                continue;
            const GraphNode known = Graph::asKnown(candidate.node, here.graph.facts(candidate.node.id), 0, knows);
            lines << known.name + " (" + known.kind + "; in " + from->meta.title + ")"
                         + (known.summary.isEmpty() ? QString() : ": " + known.summary.simplified().left(elsewhereRoom));
            break;
        }
    }
    return lines;
}

} // namespace

// With `upTo`, the book's own things as its reader knows them there.
GraphBuild::Scene GraphBuild::sceneOf(const Library &library, qint64 bookId, const std::optional<GraphPlace> &upTo, bool readerOnly) {
    Scene scene;
    const auto book = library.book(bookId);
    if (!book)
        return scene;
    const QString series = book->meta.series.trimmed();
    scene.qualifier = series.isEmpty() ? book->meta.title : series;
    scene.books << bookId;
    if (!series.isEmpty())
        for (const Book &other : library.books())
            if (other.meta.series.trimmed().compare(series, Qt::CaseInsensitive) == 0)
                scene.books << other.id;

    const Graph graph(library);
    QSet<qint64> taken;
    const auto take = [&](const GraphView &view) {
        for (const GraphNode &node : view.nodes) {
            if (taken.contains(node.id) || !Prompts::graphKinds().contains(node.kind))
                continue;
            taken << node.id;
            scene.nodes << node;
        }
    };
    // The earlier books first, so the book's own things are the latest met.
    const QList<Book> earlier = library.earlierInSeries(bookId);
    for (const Book &before : earlier.mid(qMax(0, earlier.size() - mostEarlierBooks)))
        take(readerOnly ? readerOnlyView(library, graph, graph.ofBook(before.id), before.id, upTo) : graph.ofBook(before.id));
    take(readerOnly ? readerOnlyView(library, graph, graph.ofBook(bookId, upTo), bookId, upTo) : graph.ofBook(bookId, upTo));

    const QString suffix = " (" + scene.qualifier.toLower() + ")";
    for (int index = 0; index < scene.nodes.size(); ++index) {
        const GraphNode &node = scene.nodes.at(index);
        QStringList names = QStringList{node.name} + node.aliases();
        for (const QString &name : std::as_const(names)) {
            const QString key = name.simplified().toLower();
            scene.byName.insert(key, index);
            if (key.endsWith(suffix))
                scene.byName.insert(key.left(key.size() - suffix.size()), index);
        }
    }
    return scene;
}

QString GraphBuild::known(const Library &library, qint64 bookId, const QList<Passage> &passages, bool readerOnly) {
    // As things stood where these passages end: what a whole build of the
    // book once found further on is not the model's to know yet.
    const std::optional<GraphPlace> end =
        passages.isEmpty() ? std::nullopt : std::optional(GraphPlace{bookId, passages.last().section, passages.last().to});
    const Scene scene = sceneOf(library, bookId, end, readerOnly);
    QString text;
    for (const GraphBuild::Passage &passage : passages)
        text += passage.text.toLower() + "\n";
    // The things the text names, and the threads still open (the text may
    // move one on without naming it), go with what is known of them; the
    // rest by name only, the most recently met first, so the model reuses a
    // name rather than making the thing anew.
    QList<const GraphNode *> detailed;
    QList<const GraphNode *> named;
    int threads = 0;
    for (const GraphNode &node : std::as_const(scene.nodes) | std::views::reverse) {
        const bool touched = GraphContext::namedIn(node, text, true);
        const bool open = !touched && node.kind == "thread" && threads < mostThreads;
        if (open)
            ++threads;
        if ((touched || open) && detailed.size() < mostDetailed)
            detailed << &node;
        else if (named.size() < mostNamed)
            named << &node;
    }
    QStringList lines;
    for (const GraphNode *node : std::as_const(detailed))
        lines << line(*node, true);
    for (const GraphNode *node : std::as_const(named))
        lines << line(*node, false);
    return lines.join('\n');
}

QString GraphBuild::elsewhere(const Library &library, qint64 bookId, const QList<Passage> &passages) {
    const Scene scene = sceneOf(library, bookId);
    QSet<qint64> mine;
    for (const GraphNode &node : scene.nodes)
        mine << node.id;
    QString text;
    for (const GraphBuild::Passage &passage : passages)
        text += passage.text.toLower() + "\n";
    const Graph graph(library);
    const Elsewhere from{library, graph, scene, bookId};
    return (linesOf(from, ideasFor(graph, mine, text), mostShared) + linesOf(from, namedFor(graph, mine, text), mostNamedElsewhere))
        .join('\n');
}
