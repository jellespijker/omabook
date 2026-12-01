// What is written by hand in a tenant (a fact, a relation, a thing's name:
// #109, #110), and what a relation was noted in each book and tenant
// (graph.h, ADR 0003). A relation is one row however many books say it: its
// own note is that of the book it was first learned in (or of none), and
// graph_edges.notes keeps the rest,
//
//   {"books": {book's global id: note}, "tenants": {tenant's global id: note},
//    "placed": {book's global id and place: note}}
//
// which TenancySchema reads for where it is, and told() for what each tenant
// reads of it, and how far into a book (RelationNotes). So one tenant's book,
// or its hand, never changes the note another tenant reads, and no note is
// read before the place it was learned at.

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>
#include <algorithm>
#include <ranges>

#include "edgenotes.h"
#include "graph.h"
#include "graphcontext.h"
#include "graphkeep.h"
#include "graphrows.h"
#include "library.h"
#include "relationnotes.h"
#include "spaces.h"

using namespace Qt::StringLiterals;
using namespace GraphRows;

namespace {

[[nodiscard]] QJsonObject notesFrom(const QString &json) { return QJsonDocument::fromJson(json.toUtf8()).object(); }

[[nodiscard]] QString notesText(const QJsonObject &notes) {
    return notes.isEmpty() ? u""_s : QString::fromUtf8(QJsonDocument(notes).toJson(QJsonDocument::Compact));
}

// The notes with `said` kept for `key` among `whose` ("books" or "tenants"):
// a note said replaces the one there, and nothing said keeps it (or keeps
// that it was said there, with no note).
[[nodiscard]] QJsonObject noted(QJsonObject notes, const QString &whose, const QString &key, const QString &said) {
    QJsonObject part = notes.value(whose).toObject();
    if (!said.isEmpty() || !part.contains(key))
        part.insert(key, said);
    notes.insert(whose, part);
    return notes;
}

// Both notes, those of `theirs` added to `mine` where mine has none.
[[nodiscard]] QJsonObject merged(QJsonObject mine, const QJsonObject &theirs) {
    for (const QString &whose : {u"books"_s, u"tenants"_s, u"placed"_s}) {
        QJsonObject part = mine.value(whose).toObject();
        const QJsonObject other = theirs.value(whose).toObject();
        for (auto note = other.begin(); note != other.end(); ++note)
            if (part.value(note.key()).toString().isEmpty())
                part.insert(note.key(), note.value());
        if (!part.isEmpty())
            mine.insert(whose, part);
    }
    return mine;
}

// A relation said: where (bookId 0 for no book), with what note, by hand in
// which tenant ("" for none), and the words there.
struct Saying {
    GraphPlace place;
    QString said, tenant, anchor;
};

// Whether a relation of a book is said at no place and of no tenant.
[[nodiscard]] bool atNoPlace(const GraphEdge &edge, const Saying &saying) {
    return saying.place.bookId <= 0 && saying.tenant.isEmpty() && edge.learned.bookId > 0;
}

// The notes of a relation said so (by hand, in the whole library): kept at the furthest its reader got there, and
// no earlier than the relation, so it replaces nothing learned before (#347).
[[nodiscard]] QJsonObject byHand(const Library &library, const GraphEdge &edge, QJsonObject notes, const QString &said) {
    const GraphPlace far = GraphContext::furthest(library, edge.learned.bookId);
    return RelationNotes::placed(library, std::move(notes), far.notAfter(edge.learned) ? edge.learned : far, said);
}

// The notes of a relation said again in a book or by hand: in the tenant that
// wrote it, or beside its own in another book; and what a book said at the
// place it was said, with the one a relation moving earlier (`moves`) had at
// the old place (#347).
[[nodiscard]] QJsonObject notesAgain(const Library &library, const GraphEdge &edge, QJsonObject notes, const Saying &saying, bool moves) {
    const qint64 bookId = saying.place.bookId;
    if (!saying.tenant.isEmpty())
        return noted(std::move(notes), u"tenants"_s, saying.tenant, saying.said);
    if (bookId > 0 && bookId != edge.learned.bookId)
        notes = noted(std::move(notes), u"books"_s, Spaces::bookId(library, bookId), saying.said);
    if (moves)
        notes = RelationNotes::placed(library, std::move(notes), edge.learned, edge.note);
    return RelationNotes::placed(library, std::move(notes), saying.place, saying.said);
}

// The note, place, anchor and notes of a relation said again. By hand in a
// tenant, or in another book, it is noted beside what it is, which stays as
// its own book (or none) says it. In its own book an earlier place stands,
// with its note: a note goes with the place it was learned at, and is never
// told earlier (#341). Said further on, the relation stays as it was; said
// before, it is what is said there, a note or none; at the same place, a note
// said replaces the one there.
[[nodiscard]] QVariantList again(const Library &library, const GraphEdge &edge, QJsonObject notes, const Saying &saying) {
    const qint64 bookId = saying.place.bookId;
    if (atNoPlace(edge, saying))
        return {edge.note,
                edge.learned.bookId,
                edge.learned.section,
                edge.learned.fraction,
                edge.anchor,
                notesText(byHand(library, edge, std::move(notes), saying.said))};
    const bool beside = !saying.tenant.isEmpty() || (bookId > 0 && bookId != edge.learned.bookId);
    const bool own = !beside && bookId > 0;
    const bool further = own && !saying.place.notAfter(edge.learned);
    const bool before = own && !edge.learned.notAfter(saying.place);
    const bool there = own && !further;
    const GraphPlace place = there ? saying.place : edge.learned;
    const bool kept = beside || further || (!before && saying.said.isEmpty());
    return {kept ? edge.note : saying.said,
            place.bookId,
            place.section,
            place.fraction,
            there ? saying.anchor : edge.anchor,
            notesText(notesAgain(library, edge, std::move(notes), saying, before))};
}

// A relation's row, with all it is noted.
struct Row {
    GraphEdge edge;
    QMap<QString, QString> noted;

    [[nodiscard]] bool same(const Row &other) const {
        return edge.note == other.edge.note && edge.anchor == other.edge.anchor && edge.learned.bookId == other.edge.learned.bookId
               && edge.learned.notAfter(other.edge.learned) && other.edge.learned.notAfter(edge.learned) && noted == other.noted;
    }
};

// Whether a relation told elsewhere says more than the one here: it was
// learned earlier in the same book, or it has a note where this has none
// (which link() keeps at its own place). One of no book says none of a
// relation of a book: it has no place to be kept at (#347).
[[nodiscard]] bool saysMore(const GraphEdge &mine, const GraphTold &told) {
    const GraphPlace &learned = told.learned;
    const bool earlier =
        learned.bookId > 0 && (mine.learned.bookId == 0 || (mine.learned.bookId == learned.bookId && !mine.learned.notAfter(learned)));
    const bool unplaced = learned.bookId == 0 && mine.learned.bookId > 0;
    return earlier || (mine.note.isEmpty() && !told.note.isEmpty() && !unplaced);
}

// The notes here with those told: a note told replaces the one here; nothing
// told keeps it (or keeps that it was said there, with no note).
[[nodiscard]] QMap<QString, QString> withTold(QMap<QString, QString> mine, const QMap<QString, QString> &told) {
    for (auto note = told.cbegin(); note != told.cend(); ++note)
        if (!note.value().isEmpty() || !mine.contains(note.key()))
            mine.insert(note.key(), note.value());
    return mine;
}

} // namespace

bool Graph::keepTold(const GraphTold &told) {
    const QString relation = told.kind.simplified().toLower();
    if (told.source == 0 || told.target == 0 || told.source == told.target || relation.isEmpty() || !node(told.source)
        || !node(told.target))
        return false;
    const Library::Batch batch(*m_library);
    const auto row = [&] -> std::optional<Row> {
        QSqlQuery query =
            m_library->query(QString("SELECT %1, notes FROM graph_edges WHERE source = ? AND target = ? AND kind = ?").arg(edgeColumns),
                             {told.source, told.target, relation});
        if (!query.next())
            return std::nullopt;
        return Row{edgeFrom(query), EdgeNotes::byKey(query.value(9).toString())};
    };
    const std::optional<Row> before = row();
    const bool learnedInABook = told.learned.bookId > 0;
    if (!before)
        return m_library
            ->insert("INSERT INTO graph_edges (source, target, kind, note, book_id, section, fraction, anchor, notes) "
                     "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)",
                     {told.source, told.target, relation, text(told.note), told.learned.bookId, told.learned.section, told.learned.fraction,
                      learnedInABook ? anchorText(told.anchor) : u""_s, EdgeNotes::json(told.noted)})
            .has_value();
    if (saysMore(before->edge, told))
        Graph(*m_library)
            .link(told.source, told.target, relation, told.note, learnedInABook ? std::optional(told.learned) : std::nullopt, told.anchor);
    const std::optional<Row> linked = row();
    if (!linked)
        return false;
    if (const QMap<QString, QString> noted = withTold(linked->noted, told.noted); noted != linked->noted)
        m_library->exec(u"UPDATE graph_edges SET notes = ? WHERE id = ?"_s, {EdgeNotes::json(noted), linked->edge.id});
    const std::optional<Row> after = row();
    return after && !after->same(*before);
}

QString Graph::writtenIn(qint64 node) const {
    if (!m_tenant || *m_tenant == Tenant::wholeLibrary() || *m_tenant == Tenant::everyone())
        return u""_s;
    QSqlQuery query = m_library->query(u"SELECT scope FROM graph_nodes WHERE id = ?"_s, {node});
    return query.next() && query.value(0).toString().isEmpty() ? m_tenant->globalId() : u""_s;
}

qint64 Graph::link(qint64 source, qint64 target, const QString &kind, const QString &note, const std::optional<GraphPlace> &learned,
                   const QString &anchor) {
    if (m_keep)
        return m_keep->link(unkept(), {source, target, kind, note, learned, anchor});
    const QString relation = kind.simplified().toLower();
    if (source == 0 || target == 0 || source == target || relation.isEmpty() || !node(source) || !node(target))
        return 0;
    const GraphPlace place = learned.value_or(GraphPlace());
    const Saying saying{place, note.trimmed(), place.bookId > 0 ? u""_s : writtenIn(source), anchorText(anchor)};
    QSqlQuery existing =
        m_library->query(QString("SELECT %1, notes FROM graph_edges WHERE source = ? AND target = ? AND kind = ?").arg(edgeColumns),
                         {source, target, relation});
    if (existing.next()) {
        const GraphEdge edge = edgeFrom(existing);
        const QJsonObject notes = notesFrom(existing.value(9).toString());
        existing.finish();
        m_library->exec("UPDATE graph_edges SET note = ?, book_id = ?, section = ?, fraction = ?, anchor = ?, notes = ? WHERE id = ?",
                        again(*m_library, edge, notes, saying) << edge.id);
        return edge.id;
    }
    existing.finish();
    const bool byHand = !saying.tenant.isEmpty();
    const QJsonObject notes =
        byHand ? noted({}, u"tenants"_s, saying.tenant, saying.said) : RelationNotes::placed(*m_library, {}, place, saying.said);
    return m_library
        ->insert("INSERT INTO graph_edges (source, target, kind, note, book_id, section, fraction, anchor, notes) "
                 "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)",
                 {source, target, relation, byHand ? u""_s : saying.said, place.bookId, place.section, place.fraction,
                  place.bookId > 0 ? saying.anchor : u""_s, notesText(notes)})
        .value_or(0);
}

void Graph::relink(const GraphEdge &edge, qint64 source, qint64 target) {
    QSqlQuery was = m_library->query(u"SELECT notes FROM graph_edges WHERE id = ?"_s, {edge.id});
    const QJsonObject theirs = was.next() ? notesFrom(was.value(0).toString()) : QJsonObject();
    was.finish();
    // As it was: of no tenant, so that its notes go along as they are.
    Graph whole(*m_library);
    const qint64 moved =
        whole.link(source, target, edge.kind, edge.note, edge.learned.bookId > 0 ? std::optional(edge.learned) : std::nullopt, edge.anchor);
    if (moved == 0 || theirs.isEmpty())
        return;
    QSqlQuery mine = m_library->query(u"SELECT notes FROM graph_edges WHERE id = ?"_s, {moved});
    const QJsonObject kept = mine.next() ? notesFrom(mine.value(0).toString()) : QJsonObject();
    mine.finish();
    m_library->exec(u"UPDATE graph_edges SET notes = ? WHERE id = ?"_s, {notesText(merged(kept, theirs)), moved});
}

void Graph::copyRelation(const GraphEdge &edge, qint64 source, qint64 target) {
    QSqlQuery was = m_library->query(u"SELECT note, notes FROM graph_edges WHERE id = ?"_s, {edge.id});
    if (!was.next())
        return;
    const QString own = was.value(0).toString();
    QJsonObject copied = notesFrom(was.value(1).toString());
    was.finish();
    // The note as it is kept, never as some reader is told it; where one was
    // written by hand in this graph's tenant, that one.
    const QString tenant = m_tenant ? m_tenant->globalId() : QString();
    const QString hand = copied.take(u"tenants"_s).toObject().value(tenant).toString();
    const qint64 made = link(source, target, edge.kind, hand.isEmpty() ? own : hand,
                             edge.learned.bookId > 0 ? std::optional(edge.learned) : std::nullopt, edge.anchor);
    if (made == 0 || copied.isEmpty())
        return;
    QSqlQuery there = m_library->query(u"SELECT notes FROM graph_edges WHERE id = ?"_s, {made});
    const QJsonObject linked = there.next() ? notesFrom(there.value(0).toString()) : QJsonObject();
    there.finish();
    // The copy's own notes stand over what linking it noted there.
    m_library->exec(u"UPDATE graph_edges SET notes = ? WHERE id = ?"_s, {notesText(merged(copied, linked)), made});
}

Graph Graph::knowing(GraphKnown knows) const {
    Graph graph(*this);
    graph.m_known = std::move(knows);
    return graph;
}

Graph Graph::upTo(qint64 bookId, const std::optional<GraphPlace> &place) const {
    if (!place || (!m_tenant && !m_known))
        return *this;
    const GraphKnown otherwise = m_known && *m_known ? *m_known : GraphContext::readerKnows(*m_library);
    return knowing(
        [otherwise, bookId, bound = *place](const GraphPlace &at) { return at.bookId == bookId ? at.notAfter(bound) : otherwise(at); });
}

void Graph::told(QList<GraphEdge> &edges) const {
    if ((!m_tenant && !m_known) || edges.isEmpty())
        return;
    const GraphKnown knows = m_known && *m_known ? *m_known : GraphContext::readerKnows(*m_library);
    QHash<qint64, RelationNotes::Kept> kept;
    const QList<qint64> ids = edges | std::views::transform(&GraphEdge::id) | std::ranges::to<QList<qint64>>();
    for (const auto batch : ids | std::views::chunk(500))
        for (QSqlQuery query = m_library->query(
                 QString("SELECT id, note, book_id, section, fraction, notes FROM graph_edges WHERE id IN (%1) AND (notes <> '' "
                         "OR (book_id > 0 AND note <> ''))%2")
                     .arg(marks(std::ranges::ssize(batch)), andWithin(&TenantFilter::hasEdge, u"graph_edges.id")),
                 batch | std::ranges::to<QVariantList>());
             query.next();)
            kept.insert(query.value(0).toLongLong(),
                        {query.value(1).toString(), placeFrom(query, 2), notesFrom(query.value(5).toString())});
    // Any other has no note, or is of no book and has its own alone; a book's
    // that this didn't read (not the tenant's) is told nothing of.
    for (GraphEdge &edge : edges)
        if (const auto found = kept.constFind(edge.id); found != kept.cend())
            edge.note = RelationNotes::told(*this, *found, knows);
        else if (edge.learned.bookId > 0)
            edge.note.clear();
}

QJsonObject Graph::madeIn(QJsonObject data, qint64 id, const QString &scope, const std::optional<GraphPlace> &seen) const {
    // Made by hand in a tenant, met in no book, it is that tenant's: the
    // whole library's is every tenant's, and a world keeps a scope of its own.
    if (!scope.isEmpty() || (seen && seen->bookId > 0) || !m_tenant || *m_tenant == Tenant::wholeLibrary())
        return data;
    const auto known = Graph(*m_library).node(id);
    QStringList tenants = known ? known->data.value(Tenancy::madeInKey()).toVariant().toStringList() : QStringList();
    if (!tenants.contains(m_tenant->globalId()))
        data.insert(Tenancy::madeInKey(), QJsonArray::fromStringList(tenants << m_tenant->globalId()));
    return data;
}

bool Graph::edit(qint64 id, const QString &name, const QString &summary) {
    const auto shown = node(id);
    const QString called = name.simplified();
    if (!shown || called.isEmpty())
        return false;
    // Renamed in a tenant, the name is that tenant's (#110): it clashes only
    // with a thing the tenant sees by that name.
    const QString tenant = writtenIn(id);
    const auto goesBy = [&](qint64 other) {
        const auto there = node(other);
        return there && (there->name.compare(called, Qt::CaseInsensitive) == 0 || there->aliases().contains(called, Qt::CaseInsensitive));
    };
    if (const qint64 other = named(shown->scope, shown->kind, called); other != 0 && other != id && (tenant.isEmpty() || goesBy(other)))
        return false;
    return tenant.isEmpty() ? editOwn(id, called, summary.trimmed()) : editHere(*shown, called, summary.trimmed());
}

bool Graph::editHere(const GraphNode &shown, const QString &called, const QString &said) {
    if (!m_library->exec("UPDATE graph_nodes SET summary = ?, updated = ? WHERE id = ?", {said, Spaces::wallSeconds(*m_library), shown.id}))
        return false;
    if (said != shown.summary && !said.isEmpty())
        recordFact(shown.id, "summary", said, std::nullopt);
    // The tenant's latest name for it; the name it had stays one of its names (told()).
    if (shown.name != called)
        recordFact(shown.id, "name", called, std::nullopt);
    return true;
}

bool Graph::editOwn(qint64 id, const QString &called, const QString &said) {
    // The thing's own name: as it is, not as a tenant tells it.
    const auto own = Graph(*m_library).node(id);
    if (!own)
        return false;
    const GraphNode &known = *own;
    QJsonObject data = known.data;
    QStringList aliases = known.aliases();
    aliases.removeAll(called);
    if (known.name.compare(called, Qt::CaseInsensitive) != 0 && !aliases.contains(known.name, Qt::CaseInsensitive))
        aliases << known.name;
    if (aliases.isEmpty())
        data.remove("aliases");
    else
        data.insert("aliases", QJsonArray::fromStringList(aliases));
    if (!m_library->exec(
            "UPDATE graph_nodes SET name = ?, summary = ?, data = ?, updated = ? WHERE id = ?",
            {called, said, QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)), Spaces::wallSeconds(*m_library), id}))
        return false;
    // Written by hand, it is the latest word on it, at no place of a book.
    if (said != known.summary && !said.isEmpty())
        recordFact(id, "summary", said, std::nullopt);
    // The name it had is one of its names from where it was met, as the
    // name itself was; a name given by hand is known everywhere.
    if (known.name.compare(called, Qt::CaseInsensitive) != 0) {
        m_library->exec("DELETE FROM graph_facts WHERE node_id = ? AND kind = 'alias' AND value = ? COLLATE NOCASE", {id, called});
        const QList<GraphPlace> places = seen(id);
        if (places.isEmpty())
            recordFact(id, "alias", known.name, std::nullopt);
        for (const GraphPlace &place : places)
            recordFact(id, "alias", known.name, GraphMoment{place, firstMet(id, place.bookId).value_or(GraphMoment()).anchor});
    }
    return true;
}

// A style profile measured or described again (#176).
bool Graph::forgetFact(qint64 fact) {
    return m_library->exec("DELETE FROM graph_facts WHERE id = ?" + andWithin(&TenantFilter::hasFact, u"graph_facts.id"), {fact});
}

QList<GraphEdge> Graph::relationsFrom(qint64 node) const {
    QList<GraphEdge> edges;
    for (QSqlQuery query = m_library->query(QString("SELECT %1 FROM graph_edges WHERE source = ?").arg(edgeColumns), {node}); query.next();)
        edges << edgeFrom(query);
    return edges;
}
