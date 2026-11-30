#include "graphkeep.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlQuery>
#include <algorithm>

#include "changelog.h"
#include "chronology.h"
#include "chronologybranch.h"
#include "library.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

struct Said {
    qint64 hlc = -1;
    QString value;
};
using Fields = QHash<QString, Said>;

[[nodiscard]] QString folded(const QString &text) { return text.simplified().toCaseFolded(); }

[[nodiscard]] QString factKey(const QString &node, const QString &kind, const QString &value) {
    return node + u'\x1f' + kind + u'\x1f' + folded(value);
}

[[nodiscard]] std::pair<QString, QString> pairOf(const QString &a, const QString &b) { return a < b ? std::pair{a, b} : std::pair{b, a}; }

[[nodiscard]] QJsonObject parsed(const QString &value) { return QJsonDocument::fromJson(value.toUtf8()).object(); }

// The latest of each field of every thing, fact and relation the log says was ever removed.
[[nodiscard]] QHash<std::pair<QString, QString>, Fields> removals(const Library &library) {
    QHash<std::pair<QString, QString>, Fields> found;
    for (QSqlQuery query = ChangeLog::query(
             library, u"SELECT o.entity, i.name, o.field, o.value, o.hlc FROM live_ops AS o JOIN log_ids AS i ON i.id = o.id "
                      "WHERE o.entity IN ('node', 'edge', 'fact') AND o.id IN (SELECT id FROM live_ops WHERE field = 'removed' "
                      "AND entity IN ('node', 'edge', 'fact'))"_s);
         query.next();) {
        Said &said = found[{query.value(0).toString(), query.value(1).toString()}][query.value(2).toString()];
        if (const qint64 hlc = query.value(4).toLongLong(); hlc >= said.hlc)
            said = {hlc, query.value(3).toString()};
    }
    return found;
}

// Whether the log's latest word is that it is gone: removed, and not said again since.
[[nodiscard]] bool isGone(const Fields &fields, const QString &said) {
    const Said removed = fields.value(u"removed"_s);
    return removed.value == "1"_L1 && (said.isEmpty() || removed.hlc >= fields.value(said).hlc);
}

// The names a removed thing went by, if it was met in one of `books`, or in none.
[[nodiscard]] QStringList namesOf(const Fields &fields, const QSet<QString> &books) {
    bool met = false;
    bool ours = false;
    for (auto field = fields.cbegin(); field != fields.cend(); ++field)
        if (field.key().startsWith("seen:"_L1)) {
            met = true;
            ours = ours || books.contains(field.key().mid(5));
        }
    if (met && !ours)
        return {};
    QStringList names{fields.value(u"name"_s).value};
    for (const auto &alias : parsed(fields.value(u"data"_s).value).value("aliases"_L1).toArray())
        names << alias.toString();
    return names;
}

// Whether a summary may still be given a thing that was there before.
[[nodiscard]] bool takesSummary(const GraphKeep::Mode mode, const GraphNode &node, const QList<GraphFact> &facts) {
    const auto summary = [](const GraphFact &fact) { return fact.kind == "summary"_L1; };
    if (mode == GraphKeep::Mode::Additions)
        return node.summary.isEmpty() && std::ranges::none_of(facts, summary);
    return std::ranges::none_of(facts, [&](const GraphFact &fact) { return summary(fact) && fact.revealed.place.bookId == 0; });
}

} // namespace

GraphKeep::GraphKeep(const Library &library, qint64 book, Mode mode)
    : m_library(&library), m_book(Spaces::bookId(library, book)), m_bookIds{m_book}, m_mode(mode) {
    const auto one = library.book(book);
    const QString series = one ? one->meta.series.trimmed() : QString();
    if (!series.isEmpty())
        for (const Book &other : library.books())
            if (other.meta.series.trimmed().compare(series, Qt::CaseInsensitive) == 0)
                m_bookIds << Spaces::bookId(library, other.id);
    look();
}

void GraphKeep::look() {
    m_goneIds.clear();
    m_goneNames.clear();
    m_goneFacts.clear();
    m_gonePairs.clear();
    m_unseen.clear();
    const auto found = removals(*m_library);
    for (auto thing = found.cbegin(); thing != found.cend(); ++thing) {
        const auto &[entity, id] = thing.key();
        if (entity == "node"_L1 && isGone(*thing, {})) {
            const QStringList names = namesOf(*thing, m_bookIds);
            if (!names.isEmpty())
                m_goneIds << id;
            for (const QString &name : names)
                m_goneNames << folded(name);
        } else if (entity == "edge"_L1 && isGone(*thing, u"link"_s)) {
            const QJsonObject link = parsed(thing->value(u"link"_s).value);
            m_gonePairs << pairOf(link.value("source"_L1).toString(), link.value("target"_L1).toString());
        } else if (entity == "fact"_L1 && isGone(*thing, u"revealed"_s)) {
            const QJsonObject fact = parsed(thing->value(u"revealed"_s).value);
            m_goneFacts << factKey(fact.value("node"_L1).toString(), fact.value("kind"_L1).toString(), fact.value("value"_L1).toString());
        }
    }
    // Taken out of this book since it was last met in it.
    QHash<QString, std::pair<qint64, qint64>> last; // a thing: when it was last seen, and last taken out
    for (QSqlQuery query = ChangeLog::query(*m_library,
                                            u"SELECT i.name, o.field, o.hlc FROM live_ops AS o JOIN log_ids AS i ON i.id = o.id "
                                            "WHERE o.entity = 'node' AND o.field IN (?, ?)"_s,
                                            {u"seen:"_s + m_book, u"unseen:"_s + m_book});
         query.next();) {
        auto &[seen, unseen] = last[query.value(0).toString()];
        qint64 &at = query.value(1).toString().startsWith("seen:"_L1) ? seen : unseen;
        at = std::max(at, query.value(2).toLongLong());
    }
    for (auto thing = last.cbegin(); thing != last.cend(); ++thing)
        if (thing->second > thing->first)
            m_unseen << thing.key();
}

bool GraphKeep::gone(const Graph &graph, const Thing &thing) const {
    if (m_goneNames.contains(folded(thing.name))
        || m_goneIds.contains(Spaces::nodeGlobalId(thing.scope, thing.kind.simplified().toLower(), thing.name.simplified())))
        return true;
    return std::ranges::any_of(thing.data.value("aliases"_L1).toArray(), [&](const auto &alias) {
        return m_goneNames.contains(folded(alias.toString())) && graph.named(thing.scope, thing.kind, alias.toString()) == 0;
    });
}

bool GraphKeep::removedFact(const QString &node, const QString &kind, const QString &value) const {
    return m_goneFacts.contains(factKey(node, kind, value));
}

void GraphKeep::trim(const Graph &graph, qint64 id, Thing &thing) const {
    const auto node = graph.node(id);
    if (!node)
        return;
    const QString global = Spaces::nodeId(*m_library, id);
    if (!thing.summary.isEmpty()
        && (!takesSummary(m_mode, *node, graph.facts(id)) || removedFact(global, u"summary"_s, thing.summary.trimmed())))
        thing.summary.clear();
    QJsonArray aliases;
    for (const auto &alias : thing.data.value("aliases"_L1).toArray())
        if (!removedFact(global, u"alias"_s, alias.toString()))
            aliases << alias;
    if (m_mode == Mode::Additions)
        for (const QString &key : node->data.keys())
            thing.data.remove(key);
    thing.data.remove("aliases"_L1);
    if (!aliases.isEmpty())
        thing.data.insert("aliases"_L1, aliases);
    if (m_unseen.contains(global))
        thing.seen.reset();
}

qint64 GraphKeep::upsert(Graph graph, Thing thing) {
    const qint64 known = graph.named(thing.scope, thing.kind, thing.name.simplified());
    if (known == 0 && gone(graph, thing))
        return 0;
    if (known != 0 && !m_made.contains(known))
        trim(graph, known, thing);
    const qint64 id =
        graph.upsert(thing.scope, thing.kind, thing.name, thing.summary, thing.data, thing.seen, thing.anchor, thing.revealed);
    if (known == 0 && id != 0)
        m_made << id;
    return id;
}

qint64 GraphKeep::link(Graph graph, const Relation &relation) const {
    const QString kind = relation.kind.simplified().toLower();
    bool branched = false;
    for (const GraphEdge &edge : graph.relationsFrom(relation.source)) {
        // There already: with Additions it stays word for word.
        if (edge.target == relation.target && edge.kind == kind && m_mode == Mode::Additions)
            return edge.id;
        branched = branched || edge.kind == kind;
    }
    // A timeline branches off one thing at one event, as it was said first.
    if (branched && Chronology::ofBranch(kind))
        return 0;
    if (m_gonePairs.contains(pairOf(Spaces::nodeId(*m_library, relation.source), Spaces::nodeId(*m_library, relation.target))))
        return 0;
    return graph.link(relation.source, relation.target, relation.kind, relation.note, relation.learned, relation.anchor);
}

bool GraphKeep::admits(const Graph &graph, qint64 node, const QString &kind, const QString &value) const {
    const QString global = Spaces::nodeId(*m_library, node);
    const QString said = GraphFact::kept(kind, value);
    if (removedFact(global, kind, said))
        return false;
    if (m_made.contains(node))
        return true;
    const auto known = graph.node(node);
    const QList<GraphFact> facts = graph.facts(node);
    const auto has = [&facts](const QString &one) {
        return std::ranges::any_of(facts, [&](const GraphFact &fact) { return fact.kind == one; });
    };
    if (kind == "summary"_L1)
        return known && takesSummary(m_mode, *known, facts);
    // A time it has stays, and so does a word on a branch or on real history.
    if (kind == "when"_L1 && m_mode == Mode::Again)
        return std::ranges::none_of(facts, [](const GraphFact &fact) { return fact.kind == "when"_L1 && fact.revealed.place.bookId == 0; });
    if (kind == "when"_L1 || kind == Chronology::standingFact() || kind == History::factKind())
        return !has(kind);
    return true;
}
