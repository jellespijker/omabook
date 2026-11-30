#include "graphbuilder.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <algorithm>
#include <ranges>

#include "aiversions.h"
#include "chronology.h"
#include "graphlinks.h"
#include "historyjob.h"
#include "historylookup.h"
#include "prompts.h"

namespace {

// The marker's text: a note with any other text is no marker.
const QString builtMark = "built";

// Names as the graph keeps a thing that shares its name with a thing of an
// unrelated book: "Tom (The Other Series)".
QString qualified(const QString &name, const QString &qualifier) { return name + " (" + qualifier + ")"; }

// The kind a model meant: its own words for a kind are taken for ours, and
// anything else is an idea of the book's.
QString kindOf(const QString &said) {
    const QString kind = said.simplified().toLower();
    if (Prompts::graphKinds().contains(kind))
        return kind;
    static const QHash<QString, QString> meant{
        {"person", "character"}, {"people", "character"}, {"creature", "character"}, {"location", "place"},
        {"setting", "place"}, {"world", "place"}, {"organization", "group"}, {"organisation", "group"},
        {"faction", "group"}, {"family", "group"}, {"object", "item"}, {"artifact", "item"}, {"plot", "thread"},
        {"mystery", "thread"}, {"question", "thread"}, {"plotline", "thread"}, {"work", "topic"}, {"author", "topic"},
        {"reference", "topic"}, {"book", "topic"}, {"motif", "theme"},
    };
    return meant.value(kind, "concept");
}

// Whether a kind of thing belongs to its story: two books' characters of
// one name are two people, while a theme or a real-world topic is the same
// thing wherever it is met.
bool storyBound(const QString &kind) { return kind != "theme" && kind != "topic"; }

// The kinds that can be one thing in two unrelated books: what a book is
// about, the real world, and ideas, and the real places and institutions
// among the places and groups. Whether a thing of these kinds IS the same
// is the model's call (its "same_as"), never the name's alone.
const QStringList shareable{"theme", "topic", "concept", "group", "place"};

// The thing of another book a model said this one is the same as: by its
// name as it was listed, of the kind given or another shareable one, and
// met in a book that is not this one or of its series, on this one's side.
std::optional<GraphNode> sharedNode(const Graph &graph, const GraphBuild::Scene &scene, qint64 bookId, const QString &kind,
                                    const QString &name) {
    QStringList kinds{kind};
    for (const QString &other : shareable)
        if (other != kind)
            kinds << other;
    for (const QString &tried : std::as_const(kinds)) {
        const qint64 id = shareable.contains(tried) ? graph.named({}, tried, name) : 0;
        if (id == 0)
            continue;
        const QList<GraphPlace> met = graph.seen(id);
        if (std::ranges::any_of(met, [&](const GraphPlace &at) {
                return !scene.books.contains(at.bookId) && graph.together(bookId, at.bookId);
            }))
            return graph.node(id);
    }
    return std::nullopt;
}

QStringList stringsOf(const QJsonValue &value, int most) {
    QStringList strings;
    for (const QJsonValue &entry : value.toArray()) {
        const QString text = entry.toString().simplified();
        if (!text.isEmpty() && text.size() <= 120 && !strings.contains(text, Qt::CaseInsensitive) && strings.size() < most)
            strings << text;
    }
    return strings;
}

// The edges of an answer, but for those of order (graphtimes.h): each known
// where the words the model quoted are, and failing those once both ends
// have shown, the later of the two.
int linkEdges(Graph &graph, qint64 bookId, const QList<GraphBuild::Passage> &passages, const QJsonArray &edges,
              const GraphBuild::NodeOf &idOf, const QHash<QString, QStringList> &calledAlso) {
    int linked = 0;
    for (qsizetype index = 0; index < edges.size() && index < GraphBuild::mostEdges; ++index) {
        const QJsonObject edge = edges.at(index).toObject();
        const QString from = edge.value("from").toString().simplified();
        const QString to = edge.value("to").toString().simplified();
        const QString relation = edge.value("relation").toString().simplified().left(60);
        const qint64 source = idOf(from);
        const qint64 target = idOf(to);
        if (source == 0 || target == 0 || relation.isEmpty() || GraphBuild::ofOrder(relation))
            continue;
        const int section = GraphBuild::sectionOf(edge.value("section"));
        const GraphMoment first = GraphBuild::placeOf(bookId, passages, section, QStringList{from} + calledAlso.value(from.toLower()));
        const GraphMoment second = GraphBuild::placeOf(bookId, passages, section, QStringList{to} + calledAlso.value(to.toLower()));
        const GraphMoment learned =
            GraphBuild::revealedAt(bookId, passages, section, edge.value("quote"), first.place.notAfter(second.place) ? second : first);
        if (graph.link(source, target, relation, edge.value("note").toString().simplified().left(300), learned.place, learned.anchor) > 0)
            ++linked;
    }
    return linked;
}

// One answer being laid into one book's graph.
struct Reading {
    Graph &graph;                   // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    const GraphBuild::Scene &scene; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    qint64 bookId = 0, bookNode = 0;
    const QList<GraphBuild::Passage> &passages; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
};

// What a thing of an answer is called in the graph.
struct Called {
    QString name, kind;
    QStringList aliases;
    bool joined = false; // to a thing of another book
};

// A thing the book already has keeps its name and kind. A new one whose name
// a thing of an unrelated book has is another thing, and is told apart by its
// series or book. And one the model says is the same thing as a thing of
// another book joins that node, so the two books meet in it.
Called calledBy(const Reading &reading, Called said, const QString &sameAs) {
    const QString name = said.name;
    const GraphNode *existing = reading.scene.find(name, said.kind);
    for (const QString &alias : std::as_const(said.aliases))
        if (!existing)
            existing = reading.scene.find(alias, said.kind);
    if (existing) {
        if (existing->name.compare(name, Qt::CaseInsensitive) != 0)
            said.aliases << name;
        said.name = existing->name;
        said.kind = existing->kind;
    } else if (const auto same =
                   sameAs.isEmpty() ? std::nullopt : sharedNode(reading.graph, reading.scene, reading.bookId, said.kind, sameAs)) {
        if (same->name.compare(name, Qt::CaseInsensitive) != 0)
            said.aliases << name;
        said.name = same->name;
        said.kind = same->kind;
        said.joined = true;
    } else if (storyBound(said.kind)) {
        const qint64 other = reading.graph.named({}, said.kind, name);
        const QList<GraphPlace> met = other > 0 ? reading.graph.seen(other) : QList<GraphPlace>();
        const bool elsewhere =
            !met.isEmpty() && std::ranges::none_of(met, [&](const GraphPlace &at) { return reading.scene.books.contains(at.bookId); });
        if (elsewhere)
            said.name = qualified(name, reading.scene.qualifier);
    }
    said.aliases.removeAll(said.name);
    return said;
}

// A thing laid in: its number, the name the model gave it and its other names.
struct Laid {
    qint64 id = 0;
    QString name;
    QStringList aliases;
};

std::optional<Laid> layNode(const Reading &reading, const QJsonObject &node) {
    const QString name = node.value("name").toString().simplified();
    const QString meant = kindOf(node.value("kind").toString());
    // A timeline is made from what the answer says of its events (graphtimes.h).
    if (name.isEmpty() || name.size() > 120 || meant == Chronology::timelineKind())
        return std::nullopt;
    const QStringList aliases = stringsOf(node.value("aliases"), 8);
    const QString summary = node.value("summary").toString().simplified().left(600);
    const int section = GraphBuild::sectionOf(node.value("section"));
    // Met where one of its names first shows; what is said of it revealed
    // where the words the model quoted are, and met there at the latest.
    GraphMoment met = GraphBuild::placeOf(reading.bookId, reading.passages, section, QStringList{name} + aliases);
    const GraphMoment revealed = GraphBuild::revealedAt(reading.bookId, reading.passages, section, node.value("quote"), met);
    if (revealed.place.notAfter(met.place) && revealed.anchor != met.anchor)
        met = revealed;
    const GraphPlace place = met.place;
    const Called called = calledBy(reading, {name, meant, aliases}, node.value("same_as").toString().simplified());

    // What a theme or a topic is, or a thing two books share, stays as it was
    // first put; what this book makes of it is said on its tie to the book.
    Graph &graph = reading.graph;
    const bool shared = called.joined || !storyBound(called.kind);
    const qint64 before = shared ? graph.named({}, called.kind, called.name) : 0;
    const bool keepSummary = before > 0 && !graph.node(before).value_or(GraphNode()).summary.isEmpty();
    const qint64 id = graph.upsert({}, called.kind, called.name, keepSummary ? QString() : summary, {}, place, met.anchor, revealed);
    if (id == 0)
        return std::nullopt;
    // Each other name from where it first shows, which for a true name
    // revealed late is late: a reader before it doesn't know it yet.
    for (const QString &alias : called.aliases)
        graph.learn(id, "alias", alias, GraphBuild::momentOf(reading.bookId, reading.passages, section, {alias}).value_or(revealed));
    // Tied to its book, so the graph of everything read hangs together:
    // a book, what is in it, and through that the books that share it.
    graph.link(id, reading.bookNode, called.kind == "topic" ? "referred to in" : "appears in", shared ? summary : QString(), place,
               met.anchor);
    return Laid{id, name, called.aliases};
}

} // namespace

QList<QList<GraphBuild::Passage>> GraphBuild::chunks(const QList<Passage> &passages, qsizetype most) {
    most = qMax<qsizetype>(most, 200);
    // A section longer than a request is cut where a paragraph ends, and
    // failing that between words.
    QList<GraphBuild::Passage> pieces;
    for (const GraphBuild::Passage &passage : passages) {
        qsizetype start = 0;
        const qsizetype length = passage.text.size();
        while (length - start > most) {
            qsizetype cut = passage.text.lastIndexOf('\n', start + most);
            if (cut < start + most / 2)
                cut = passage.text.lastIndexOf(' ', start + most);
            if (cut < start + most / 2)
                cut = start + most;
            pieces.append({passage.section, passage.from + (passage.to - passage.from) * double(start) / length,
                           passage.from + (passage.to - passage.from) * double(cut) / length, passage.text.mid(start, cut - start)});
            start = cut;
        }
        pieces.append({passage.section, passage.from + (passage.to - passage.from) * double(start) / qMax<qsizetype>(1, length),
                       passage.to, passage.text.mid(start)});
    }
    QList<QList<GraphBuild::Passage>> chunks;
    qsizetype filled = 0;
    for (const GraphBuild::Passage &piece : std::as_const(pieces)) {
        if (chunks.isEmpty() || filled + piece.text.size() > most) {
            chunks.append(QList<GraphBuild::Passage>());
            filled = 0;
        }
        chunks.last().append(piece);
        filled += piece.text.size();
    }
    return chunks;
}

std::optional<GraphPlace> GraphBuild::builtTo(const Library &library, qint64 bookId) {
    const Recap marker = library.notes(bookId, "graph");
    if (marker.text != builtMark)
        return std::nullopt;
    return GraphPlace{bookId, marker.place};
}

void GraphBuild::setBuiltTo(Library &library, qint64 bookId, const GraphPlace &place) {
    library.setNotes(bookId, "graph", {.place = place.inBook(), .text = builtMark, .updated = 0});
}

GraphKeep GraphBuild::startOver(Library &library, qint64 bookId) {
    library.setNotes(bookId, "graph", {{}, QString(""), 0});
    AiVersions::afresh(library, bookId);
    return {library, bookId, GraphKeep::Mode::Again};
}

AiRequest GraphBuild::request(const Library &library, qint64 bookId, const QList<Passage> &passages, bool readerOnly) {
    QString text;
    for (const GraphBuild::Passage &passage : passages)
        text += QString("<section number=\"%1\">\n").arg(passage.section) + passage.text.trimmed() + "\n</section>\n";
    const auto book = library.book(bookId);
    return Prompts::graphExtraction(book ? book->meta : BookMeta(), known(library, bookId, passages, readerOnly), text,
                                    elsewhere(library, bookId, passages));
}

GraphBuild::Applied GraphBuild::apply(const Library &library, qint64 bookId, const QList<Passage> &passages, const QString &answer,
                                      GraphKeep *keep) {
    Applied applied;
    const auto object = answerObject(answer);
    if (!object || passages.isEmpty() || !library.book(bookId)
        || (!object->value("nodes").isArray() && !object->value("edges").isArray()))
        return applied;
    applied.understood = true;

    // One answer is one write: much faster than a statement at a time, and
    // a window watching the library sees it change once.
    const Library::Batch batch(library);
    Graph graph = keep ? Graph(library).keeping(*keep) : Graph(library);
    const Scene scene = sceneOf(library, bookId);
    const qint64 bookNode = graph.bookNode(bookId);
    // The things of this answer by the names the model used, for its edges.
    QHash<QString, qint64> named;
    QHash<QString, QStringList> calledAlso;

    const Reading reading{graph, scene, bookId, bookNode, passages};
    const QJsonArray nodes = object->value("nodes").toArray();
    for (qsizetype index = 0; index < nodes.size() && index < mostNodes; ++index) {
        const auto laid = layNode(reading, nodes.at(index).toObject());
        if (!laid)
            continue;
        ++applied.nodes;
        named.insert(laid->name.toLower(), laid->id);
        calledAlso.insert(laid->name.toLower(), laid->aliases);
        for (const QString &alias : laid->aliases)
            named.insert(alias.toLower(), laid->id);
    }

    const GraphBuild::NodeOf idOf = [&](const QString &name) {
        if (const qint64 id = named.value(name.toLower()))
            return id;
        const GraphNode *known = scene.find(name);
        return known ? known->id : qint64{0};
    };
    applied.edges = linkEdges(graph, bookId, passages, object->value("edges").toArray(), idOf, calledAlso);
    applied.times = applyTimes(graph, library, bookId, passages, *object, idOf);
    return applied;
}

namespace {

// The events a build named as real history, dated from Wikidata, no further than it went.
void dateReal(const Library &library, const Document &document, const GraphPlace &upTo, const GraphBuild::Asker &ask,
              GraphBuild::Built &built) {
    if (!HistoryLookup::due(library, upTo.bookId, upTo))
        return;
    const auto done = HistoryLookup::run(
        library, upTo.bookId, upTo,
        {.passage = HistoryLookup::within(GraphBuild::passages(document, std::nullopt, upTo)), .model = ask, .stop = {}});
    built.requests += done.requests;
    built.times.dated += done.dated;
    built.times.asked += done.asked;
    built.problems << done.problems;
}

} // namespace

GraphBuild::Built GraphBuild::build(Library &library, const Document &document, qint64 bookId, const GraphPlace &upTo, const Asker &ask,
                                    const Hooks &hooks) {
    Built built;
    const bool flows = document.kind() == Document::Flow;
    const GraphPlace goal{bookId, qBound(0, upTo.section, qMax(0, document.count() - 1)), flows ? qBound(0.0, upTo.fraction, 1.0) : 0.0};
    const std::optional<GraphPlace> after = builtTo(library, bookId);
    built.upTo = after.value_or(GraphPlace{bookId, 0, 0});
    // Already built this far, or further on an earlier reading.
    if (after && goal.notAfter(*after)) {
        // What a lookup could not do before is tried again.
        if (hooks.lookUp)
            dateReal(library, document, goal, ask, built);
        built.complete = true;
        return built;
    }
    const QList<QList<GraphBuild::Passage>> work = chunks(passages(document, after, goal));
    if (!work.isEmpty())
        AiVersions::beginning(library, bookId, after.has_value());
    for (const QList<GraphBuild::Passage> &chunk : work) {
        QString answer, error;
        if (!ask(request(library, bookId, chunk), &answer, &error)) {
            built.problems << error;
            return built;
        }
        ++built.requests;
        built.sent += size(chunk);
        if (hooks.keep)
            hooks.keep->look();
        const Applied applied = apply(library, bookId, chunk, answer, hooks.keep);
        if (!applied.understood)
            built.problems << QString("The model's answer for section %1 was not the JSON asked for, so that part was passed over.")
                                  .arg(chunk.first().section);
        built.nodes += applied.nodes;
        built.edges += applied.edges;
        built.times += applied.times;
        built.upTo = {bookId, chunk.last().section, chunk.last().to};
        setBuiltTo(library, bookId, built.upTo);
        AiVersions::reached(library, bookId, built.upTo.inBook());
        if (hooks.said)
            hooks.said(built);
    }
    built.upTo = goal;
    setBuiltTo(library, bookId, goal);
    AiVersions::reached(library, bookId, goal.inBook());
    if (hooks.lookUp)
        dateReal(library, document, goal, ask, built);
    built.complete = true;
    return built;
}

GraphBuilder::GraphBuilder(Factory factory, LibraryNow library, QObject *parent)
    : QObject(parent), m_factory(std::move(factory)), m_library(std::move(library)) {}

void GraphBuilder::grow(qint64 bookId, const QList<GraphBuild::Passage> &passages, int most, bool connect) {
    Library *library = m_library ? m_library() : nullptr;
    if (busy() || !library || passages.isEmpty())
        return;
    m_root = library->root();
    m_bookId = bookId;
    m_chunks = GraphBuild::chunks(passages).mid(0, qMax(1, most));
    m_connect = connect;
    m_passages = passages;
    next();
}

void GraphBuilder::next() {
    // The call that just answered is still on the stack below this.
    if (m_call)
        m_call.release()->deleteLater();
    Library *library = m_library ? m_library() : nullptr;
    // The last chunk is in: what this session added is compared with the
    // other books once, not chunk by chunk.
    if (m_chunks.isEmpty() && m_connect && connectNow(library))
        return;
    QString why;
    std::unique_ptr<AiProvider> provider = m_chunks.isEmpty() ? nullptr : m_factory(&why);
    // Another library, or the book gone from it: what was asked is dropped.
    if (!provider || !library || library->root() != m_root || !library->book(m_bookId)) {
        lookUp(library);
        m_chunks.clear();
        emit busyChanged();
        if (!why.isEmpty())
            emit failed(why);
        return;
    }
    const QList<GraphBuild::Passage> chunk = m_chunks.takeFirst();
    m_call = std::make_unique<AiCall>(std::move(provider));
    connect(m_call.get(), &AiCall::done, this, [this, chunk](const QString &answer) {
        Library *now = m_library ? m_library() : nullptr;
        if (now && now->root() == m_root && now->book(m_bookId)) {
            // An answer that can't be read is passed over like any other
            // part with nothing in it: asking again would cost the same.
            AiVersions::beginning(*now, m_bookId, GraphBuild::builtTo(*now, m_bookId).has_value());
            const GraphBuild::Applied applied = GraphBuild::apply(*now, m_bookId, chunk, answer);
            const GraphPlace read{m_bookId, chunk.last().section, chunk.last().to};
            GraphBuild::setBuiltTo(*now, m_bookId, read);
            AiVersions::reached(*now, m_bookId, read.inBook());
            emit grown(m_bookId, applied.nodes, applied.edges);
        } else {
            m_chunks.clear();
        }
        next();
    });
    connect(m_call.get(), &AiCall::failed, this, [this](const Failure &failure) {
        // Nothing is marked as built, so the same pages go again next time.
        m_chunks.clear();
        m_connect = false;
        next();
        emit failed(failure.text());
    });
    emit busyChanged();
    m_call->ask(GraphBuild::request(*library, m_bookId, chunk));
}

// All that could be read is in: its real events are dated, beside the window.
void GraphBuilder::lookUp(const Library *library) {
    if (library && library->root() == m_root)
        HistoryLookup::inBackground(*library, m_bookId, std::exchange(m_passages, {}), m_factory, this,
                                    [this, book = m_bookId] { emit grown(book, 0, 0); });
}

// Asks for the connections across books when there is something new to
// compare; false when there is nothing to ask.
bool GraphBuilder::connectNow(Library *library) {
    m_connect = false;
    if (!library || library->root() != m_root || !library->book(m_bookId) || !GraphLinks::due(*library, m_bookId))
        return false;
    std::unique_ptr<AiProvider> provider = m_factory(nullptr);
    if (!provider)
        return false;
    const GraphPlace at = *GraphBuild::builtTo(*library, m_bookId);
    const GraphLinks::Offer offer = GraphLinks::offer(*library, m_bookId, at);
    m_call = std::make_unique<AiCall>(std::move(provider));
    connect(m_call.get(), &AiCall::done, this, [this, at, offer](const QString &answer) {
        Library *now = m_library ? m_library() : nullptr;
        if (now && now->root() == m_root && now->book(m_bookId)) {
            const GraphLinks::Applied applied = GraphLinks::apply(*now, m_bookId, at, offer, answer);
            GraphLinks::setConnected(*now, m_bookId, at, offer);
            emit grown(m_bookId, applied.topics, applied.links + 2 * applied.topics);
        }
        next();
    });
    // Without an answer nothing is kept, so it is asked again next time.
    connect(m_call.get(), &AiCall::failed, this, [this] { next(); });
    emit busyChanged();
    m_call->ask(GraphLinks::request(*library, m_bookId, offer));
    return true;
}

void GraphBuilder::cancel() {
    m_chunks.clear();
    m_connect = false;
    if (!m_call)
        return;
    m_call->cancel();
    m_call.release()->deleteLater();
    emit busyChanged();
}
