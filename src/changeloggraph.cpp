#include "changeloggraph.h"

#include <QDateTime>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSqlQuery>
#include <QStringList>
#include <optional>
#include <utility>

#include "changelog.h"
#include "changelogfields.h"
#include "edgenotes.h"
#include "hlc.h"
#include "spacereplay.h"
#include "spaces.h"
#include "statements.h"

using namespace Qt::StringLiterals;

namespace {

using FieldMap = ChangeLogFields::Map;
using GraphContext = ChangeLogFields::Context;

[[nodiscard]] QString compactJson(const QJsonObject &object) {
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

// Whether the log's latest word of where a thing was met in a book (by the
// book's global id) is that it was taken away (#136): an "unseen:" later
// than every "seen:" of it.
[[nodiscard]] bool unseenLast(const FieldMap &existing, const QString &bookGid) {
    const auto unseen = existing.constFind(u"unseen:"_s + bookGid);
    const auto seen = existing.constFind(u"seen:"_s + bookGid);
    return unseen != existing.cend() && (seen == existing.cend() || seen->hlc < unseen->hlc);
}

// A sighting taken away and then made again is written anew, after the
// removal, though the log had its value before: as if the log had none.
void forgetUnseen(GraphContext &ctx) {
    QStringList books;
    for (auto field = ctx.existing.cbegin(); field != ctx.existing.cend(); ++field)
        if (field.key().startsWith("unseen:"_L1) && unseenLast(ctx.existing, field.key().mid(7)))
            books << field.key().mid(7);
    for (const QString &book : std::as_const(books)) {
        const ChangeLogFields::Logged unseen = ctx.existing.value(u"unseen:"_s + book);
        ctx.existing.insert(u"seen:"_s + book, {unseen.hlc, unseen.device, QString(), QString()});
    }
}

// Of each book here the log says a thing was met in, but the thing's rows
// no longer do, that it isn't (#136), unless the log says so already. A
// book that is gone from here says nothing: its own removal does.
void writeUnseen(GraphContext &ctx, const QSet<qint64> &seenNow) {
    QStringList gone;
    for (auto field = ctx.existing.cbegin(); field != ctx.existing.cend(); ++field) {
        const QString book = field.key().startsWith("seen:"_L1) ? field.key().mid(5) : QString();
        if (book.isEmpty() || field->value.isEmpty() || unseenLast(ctx.existing, book))
            continue;
        const qint64 here = Spaces::localId(*ctx.library, u"book"_s, book);
        if (here > 0 && !seenNow.contains(here)
            && ChangeLog::statements(*ctx.library).first("SELECT 1 FROM books WHERE id = ?", {here}).has_value())
            gone << book;
    }
    for (const QString &book : std::as_const(gone)) {
        const qint64 hlc = Spaces::tickHlc(*ctx.library);
        ChangeLog::append(*ctx.library, {ctx.space, ctx.entity, ctx.gid, u"unseen:"_s + book, u"1"_s, hlc});
        ctx.existing.insert(u"unseen:"_s + book, {hlc, Spaces::deviceId(*ctx.library), u"1"_s, u"1"_s});
    }
}

void syncNodeRowToLog(const Library &library, const QSqlQuery &query, bool baseline, std::optional<qint64> explicitHlc = std::nullopt) {
    const qint64 id = query.value(0).toLongLong();
    const QString scope = query.value(1).toString();
    const QString gid = Spaces::nodeId(library, id);
    GraphContext ctx{&library, Spaces::spaceForScope(library, scope), u"node"_s, gid, ChangeLogFields::logged(library, u"node"_s, gid),
                     baseline};
    const qint64 hlc = explicitHlc ? Hlc::normalize(*explicitHlc) : Hlc::normalize(query.value(7).toLongLong());
    const qint64 bookId = query.value(6).toLongLong();
    for (const auto &[field, col] : {std::pair{u"scope"_s, 1}, {u"kind"_s, 2}, {u"name"_s, 3}, {u"summary"_s, 4}, {u"data"_s, 5}})
        ChangeLogFields::write(ctx, field, query.value(col).toString(), hlc);
    ChangeLogFields::write(ctx, u"book"_s, bookId > 0 ? Spaces::bookId(library, bookId) : QString(), hlc);
    if (ctx.existing.contains(u"removed"_s) && ctx.existing.value(u"removed"_s).value == "1"_L1)
        ChangeLog::append(library, {ctx.space, u"node"_s, gid, u"removed"_s, u"0"_s, Spaces::tickHlc(library)});
    forgetUnseen(ctx);
    QSet<qint64> seenNow;
    ChangeLog::statements(library).each("SELECT book_id, section, fraction, anchor FROM graph_seen WHERE node_id = ? ORDER BY book_id",
                                        {id}, [&](const QSqlQuery &seen) {
                                            seenNow.insert(seen.value(0).toLongLong());
                                            const QString bookGid = Spaces::bookId(library, seen.value(0).toLongLong());
                                            if (!bookGid.isEmpty())
                                                ChangeLogFields::write(ctx, u"seen:"_s + bookGid,
                                                                       compactJson({{"section", seen.value(1).toInt()},
                                                                                    {"fraction", seen.value(2).toDouble()},
                                                                                    {"anchor", seen.value(3).toString()}}),
                                                                       hlc);
                                        });
    writeUnseen(ctx, seenNow);
    if (explicitHlc && SpaceReplay::entityHlc(library, u"node"_s, gid) < hlc)
        ChangeLog::append(library, {ctx.space, u"node"_s, gid, u"name"_s, query.value(3).toString(), hlc});
}

// " AND x IN (1, 2, 3)" for these ids, or nothing for all of them. The ids are
// numbers from the database, so they go into the statement as they are.
[[nodiscard]] QString onlyThese(const QString &column, const std::optional<QList<qint64>> &ids) {
    if (!ids)
        return {};
    QStringList listed;
    for (const qint64 id : *ids)
        listed << QString::number(id);
    return u" AND "_s + column + u" IN ("_s + (listed.isEmpty() ? u"NULL"_s : listed.join(u',')) + u")"_s;
}

// How a fact is said anew (sayFact), whatever the log says of it already.
struct Anew {
    std::optional<qint64> takenAt;
};

void writeAnew(const GraphContext &ctx, const QString &value, const Anew &anew) {
    if (anew.takenAt && ctx.existing.value(u"revealed"_s).value == value)
        return;
    const qint64 hlc = anew.takenAt ? Hlc::normalize(*anew.takenAt) : Spaces::tickHlc(*ctx.library);
    ChangeLog::append(*ctx.library, {ctx.space, ctx.entity, ctx.gid, u"revealed"_s, value, hlc});
}

void syncFactsToLog(const Library &library, const std::optional<QList<qint64>> &ids = std::nullopt,
                    const std::optional<Anew> &anew = std::nullopt) {
    if (ids && ids->isEmpty())
        return;
    const auto makeCtx = [&](const QString &space, const QString &entity, const QString &gid) {
        return GraphContext{&library, space, entity, gid, ChangeLogFields::logged(library, entity, gid), true};
    };
    for (QSqlQuery query = ChangeLog::query(
             library, u"SELECT f.id, f.node_id, f.kind, f.value, COALESCE(f.book_id, 0), f.section, f.fraction, f.anchor, "
                      "n.scope, n.updated, f.tenant FROM graph_facts AS f JOIN graph_nodes AS n ON n.id = f.node_id WHERE 1"_s
                          + onlyThese(u"f.id"_s, ids) + u" ORDER BY f.id"_s);
         query.next();) {
        const QString gid = Spaces::factId(library, query.value(0).toLongLong());
        const qint64 bookId = query.value(4).toLongLong();
        const QString space = Spaces::spaceForScope(library, query.value(8).toString());
        GraphContext ctx = makeCtx(space, u"fact"_s, gid);
        QJsonObject revealed{{"node", Spaces::nodeId(library, query.value(1).toLongLong())},
                             {"kind", query.value(2).toString()},
                             {"value", query.value(3).toString()},
                             {"book", bookId > 0 ? Spaces::bookId(library, bookId) : QString()},
                             {"section", query.value(5).toInt()},
                             {"fraction", query.value(6).toDouble()},
                             {"anchor", query.value(7).toString()}};
        // The tenant it was written in by hand (#109), only when it was.
        if (const QString tenant = query.value(10).toString(); !tenant.isEmpty())
            revealed.insert("tenant", tenant);
        // Said again after it was dropped (a style profile as it was told before, #176): written anew, as only
        // a word newer than the removal brings it back.
        const ChangeLogFields::Logged removed = ctx.existing.value(u"removed"_s);
        if (anew)
            writeAnew(ctx, compactJson(revealed), *anew);
        else if (removed.value == "1"_L1 && removed.hlc >= ctx.existing.value(u"revealed"_s).hlc)
            ChangeLog::append(library, {space, u"fact"_s, gid, u"revealed"_s, compactJson(revealed), Spaces::tickHlc(library)});
        else
            ChangeLogFields::write(ctx, u"revealed"_s, compactJson(revealed), Hlc::normalize(query.value(9).toLongLong()));
    }
}

// Whether the log has a relation as gone, or as taken away and not said again
// since: nothing but a later "link" brings it back (SpaceReducer).
[[nodiscard]] bool takenAway(const FieldMap &existing) {
    const auto removed = existing.constFind(u"removed"_s);
    return removed != existing.cend() && removed->hlc >= existing.value(u"link"_s).hlc;
}

// Of a relation here that the log has as taken away, whether it is back: its
// row was written (`written`), or this computer was the last to speak of its
// removal. What only another computer took away stays away. Then all of it is
// said anew, after the removal, so it is back on every computer (#306).
[[nodiscard]] bool bringBack(GraphContext &ctx, bool written) {
    if (!takenAway(ctx.existing))
        return false;
    const ChangeLogFields::Logged removed = ctx.existing.value(u"removed"_s);
    if (!written && removed.ownHlc != removed.hlc)
        return false;
    if (removed.value == "1"_L1)
        ChangeLog::append(*ctx.library, {ctx.space, ctx.entity, ctx.gid, u"removed"_s, u"0"_s, Spaces::tickHlc(*ctx.library)});
    ctx.existing.removeIf([](const auto &field) { return field.key() == "link"_L1 || EdgeNotes::keyOf(field.key()); });
    return true;
}

// Each note of a relation in a book or a tenant in a field of its own, at a
// tick of its own when it is new here (#306).
void writeNoted(GraphContext &ctx, const QString &notes) {
    const QMap<QString, QString> noted = EdgeNotes::byKey(notes);
    for (auto note = noted.cbegin(); note != noted.cend(); ++note)
        ChangeLogFields::write(ctx, EdgeNotes::field(note.key()), note.value(), Spaces::tickHlc(*ctx.library));
}

void syncEdgesToLog(const Library &library, const std::optional<QList<qint64>> &ids = std::nullopt) {
    if (ids && ids->isEmpty())
        return;
    for (QSqlQuery query = ChangeLog::query(
             library, u"SELECT e.id, e.source, e.target, e.kind, e.note, e.book_id, e.section, e.fraction, e.anchor, "
                      "n.scope, n.updated, e.notes FROM graph_edges AS e JOIN graph_nodes AS n ON n.id = e.source WHERE 1"_s
                          + onlyThese(u"e.id"_s, ids) + u" ORDER BY e.id"_s);
         query.next();) {
        const QString gid = Spaces::edgeId(library, query.value(0).toLongLong());
        const qint64 bookId = query.value(5).toLongLong();
        const QString space = Spaces::spaceForScope(library, query.value(9).toString());
        GraphContext ctx{&library, space, u"edge"_s, gid, ChangeLogFields::logged(library, u"edge"_s, gid), true};
        QJsonObject link{{"source", Spaces::nodeId(library, query.value(1).toLongLong())},
                         {"target", Spaces::nodeId(library, query.value(2).toLongLong())},
                         {"kind", query.value(3).toString()},
                         {"note", query.value(4).toString()},
                         {"book", bookId > 0 ? Spaces::bookId(library, bookId) : QString()},
                         {"section", query.value(6).toInt()},
                         {"fraction", query.value(7).toDouble()},
                         {"anchor", query.value(8).toString()}};
        // What the other books that said it, and the tenants that wrote it by hand, noted (#109), only when any did.
        const QString notes = query.value(11).toString();
        if (!notes.isEmpty())
            link.insert("notes", notes);
        const bool back = bringBack(ctx, ids.has_value());
        ChangeLogFields::write(ctx, u"link"_s, compactJson(link),
                               back ? Spaces::tickHlc(library) : Hlc::normalize(query.value(10).toLongLong()));
        writeNoted(ctx, notes);
    }
}

void syncNodesToLog(const Library &library, bool baseline, const std::optional<QList<qint64>> &ids) {
    if (ids && ids->isEmpty())
        return;
    for (QSqlQuery query = ChangeLog::query(library, u"SELECT id, scope, kind, name, summary, data, COALESCE(book_id, 0), updated "
                                                     "FROM graph_nodes WHERE 1"_s
                                                         + onlyThese(u"id"_s, ids) + u" ORDER BY id"_s);
         query.next();)
        syncNodeRowToLog(library, query, baseline);
}

void syncReadingLogToLog(const Library &library, const std::optional<QList<qint64>> &books) {
    if (books && books->isEmpty())
        return;
    for (QSqlQuery query = ChangeLog::query(library, u"SELECT book_id, day, from_percent, to_percent, seconds FROM reading_log WHERE 1"_s
                                                         + onlyThese(u"book_id"_s, books) + u" ORDER BY book_id, day"_s);
         query.next();) {
        const QString bookGid = Spaces::bookId(library, query.value(0).toLongLong());
        if (bookGid.isEmpty())
            continue;
        const QString day = query.value(1).toString();
        const QString gid = bookGid + u":"_s + day;
        const QString space = Spaces::personalSpace(library);
        GraphContext ctx{&library, space, u"reading_log"_s, gid, ChangeLogFields::logged(library, u"reading_log"_s, gid), true};
        QJsonObject range{{"book", bookGid}, {"day", day}, {"from", query.value(2).toDouble()}, {"to", query.value(3).toDouble()}};
        // Its time only when it took some (#68): a day of before is said as it always was, and isn't written again.
        if (const qint64 seconds = query.value(4).toLongLong(); seconds > 0)
            range.insert("seconds", seconds);
        ChangeLogFields::write(ctx, u"range"_s, compactJson(range), Spaces::lastHlc(library));
    }
}

// Whether the log already says a thing, fact or relation is gone: its
// tombstone, unless it was said again since (a fact or a relation comes back
// by that, #176, #306).
[[nodiscard]] bool saidGone(const FieldMap &existing, const QString &entity) {
    const ChangeLogFields::Logged removed = existing.value(u"removed"_s);
    if (removed.value != "1"_L1)
        return false;
    if (entity == "edge"_L1)
        return removed.hlc >= existing.value(u"link"_s).hlc;
    return entity != "fact"_L1 || removed.hlc >= existing.value(u"revealed"_s).hlc;
}

// A thing, fact or relation that is gone: its tombstone, unless it has one.
void tombstone(const Library &library, const QString &entity, const QString &gid, const QString &space) {
    if (gid.isEmpty())
        return;
    const FieldMap existing = ChangeLogFields::logged(library, entity, gid);
    if (!existing.isEmpty() && !saidGone(existing, entity))
        ChangeLog::append(library, {space, entity, gid, u"removed"_s, u"1"_s, Spaces::tickHlc(library)});
}

[[nodiscard]] bool exists(const Library &library, const QString &table, qint64 id) {
    return ChangeLog::statements(library).first(u"SELECT 1 FROM "_s + table + u" WHERE id = ?"_s, {id}).has_value();
}

// A kind of row's global ids, by local id.
[[nodiscard]] QHash<qint64, QString> globalIdsOf(const Library &library, const QString &entity) {
    QHash<qint64, QString> ids;
    for (QSqlQuery row = ChangeLog::query(library, u"SELECT local_id, global_id FROM global_ids WHERE entity = ?"_s, {entity}); row.next();)
        ids.insert(row.value(0).toLongLong(), row.value(1).toString());
    return ids;
}

} // namespace

void ChangeLogGraph::syncToLog(const Library &library, bool baseline) {
    syncNodesToLog(library, baseline, std::nullopt);
    syncFactsToLog(library);
    syncEdgesToLog(library);
    syncReadingLogToLog(library, std::nullopt);
}

void ChangeLogGraph::syncNodeAt(const Library &library, qint64 nodeId, qint64 hlc) {
    const ChangeLog::Scope guard;
    const qint64 normalized = Hlc::normalize(hlc);
    if (normalized > 0)
        Spaces::observeHlc(library, normalized);
    for (QSqlQuery query = ChangeLog::query(
             library, "SELECT id, scope, kind, name, summary, data, COALESCE(book_id, 0), updated FROM graph_nodes WHERE id = ?", {nodeId});
         query.next();)
        syncNodeRowToLog(library, query, true, normalized);
    ChangeLog::exec(library, "DELETE FROM log_dirty WHERE entity = 'node' AND local_id = ?", {nodeId});
}

void ChangeLogGraph::sayFact(const Library &library, qint64 factId, std::optional<qint64> takenAt) {
    const ChangeLog::Scope guard;
    syncFactsToLog(library, QList<qint64>{factId}, Anew{takenAt});
}

void ChangeLogGraph::syncRowsToLog(const Library &library, const Rows &rows) {
    syncNodesToLog(library, false, rows.nodes);
    syncFactsToLog(library, rows.facts);
    syncEdgesToLog(library, rows.edges);
    syncReadingLogToLog(library, rows.readingBooks);
    // What is no longer there; its space is the one its operations went to.
    const auto gone = [&](const QString &entity, const QString &table, const QList<qint64> &ids, const auto &globalId) {
        for (const qint64 id : ids) {
            if (exists(library, table, id))
                continue;
            const QString gid = globalId(library, id);
            QSqlQuery space = ChangeLog::query(library,
                                               "SELECT s.name FROM live_ops AS o JOIN log_ids AS s ON s.id = o.space "
                                               "WHERE o.entity = ? AND o.id = (SELECT id FROM log_ids WHERE name = ?) LIMIT 1",
                                               {entity, gid});
            if (space.next())
                tombstone(library, entity, gid, space.value(0).toString());
        }
    };
    gone(u"node"_s, u"graph_nodes"_s, rows.nodes, Spaces::nodeId);
    gone(u"fact"_s, u"graph_facts"_s, rows.facts, Spaces::factId);
    gone(u"edge"_s, u"graph_edges"_s, rows.edges, Spaces::edgeId);
}

void ChangeLogGraph::detectDeletedEntity(const Library &library, const QString &entity, const QString &table) {
    QSet<QString> alive;
    for (QSqlQuery query = ChangeLog::query(library, "SELECT id FROM " + table); query.next();) {
        const qint64 id = query.value(0).toLongLong();
        if (entity == "node"_L1)
            alive.insert(Spaces::nodeId(library, id));
        else if (entity == "edge"_L1)
            alive.insert(Spaces::edgeId(library, id));
        else
            alive.insert(Spaces::factId(library, id));
    }
    for (QSqlQuery query = ChangeLog::query(library,
                                            "SELECT DISTINCT s.name, i.name FROM live_ops AS o JOIN log_ids AS s ON s.id = o.space "
                                            "JOIN log_ids AS i ON i.id = o.id WHERE o.entity = ?",
                                            {entity});
         query.next();) {
        const QString space = query.value(0).toString();
        const QString gid = query.value(1).toString();
        if (alive.contains(gid))
            continue;
        if (!saidGone(ChangeLogFields::logged(library, entity, gid), entity))
            ChangeLog::append(library, {space, entity, gid, u"removed"_s, u"1"_s, Spaces::tickHlc(library)});
    }
}

ChangeLogGraph::GlobalIds ChangeLogGraph::globalIds(const Library &library) {
    GlobalIds graph;
    const QHash<qint64, QString> books = globalIdsOf(library, u"book"_s);
    QHash<qint64, QString> nodes = globalIdsOf(library, u"node"_s);
    for (QSqlQuery row = ChangeLog::query(library, u"SELECT id, scope, kind, name FROM graph_nodes"_s); row.next();) {
        QString &id = nodes[row.value(0).toLongLong()];
        if (id.isEmpty())
            id = Spaces::nodeGlobalId(row.value(1).toString(), row.value(2).toString(), row.value(3).toString());
        graph.things.insert(id);
    }
    const QHash<qint64, QString> edges = globalIdsOf(library, u"edge"_s);
    for (QSqlQuery row = ChangeLog::query(library, u"SELECT id, source, target, kind FROM graph_edges"_s); row.next();) {
        const QString known = edges.value(row.value(0).toLongLong());
        graph.relations.insert(known.isEmpty() ? Spaces::edgeGlobalId(nodes.value(row.value(1).toLongLong()),
                                                                      nodes.value(row.value(2).toLongLong()), row.value(3).toString())
                                               : known);
    }
    const QHash<qint64, QString> facts = globalIdsOf(library, u"fact"_s);
    for (QSqlQuery row = ChangeLog::query(library, u"SELECT id, node_id, kind, value, book_id FROM graph_facts"_s); row.next();) {
        const QString known = facts.value(row.value(0).toLongLong());
        graph.facts.insert(known.isEmpty() ? Spaces::factGlobalId(nodes.value(row.value(1).toLongLong()), row.value(2).toString(),
                                                                  row.value(3).toString(), books.value(row.value(4).toLongLong()))
                                           : known);
    }
    return graph;
}
