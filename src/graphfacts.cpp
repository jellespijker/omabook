// What is learned of a thing, and kept as its facts (graph.h): said of a
// book at a place, or of none; and what was written by hand in a tenant
// (#109, #110), here or on another computer (#305).

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>

#include "changeloggraph.h"
#include "graph.h"
#include "graphkeep.h"
#include "graphrows.h"
#include "library.h"
#include "librarybatch.h"
#include "lookedup.h"
#include "spaces.h"

using namespace Qt::StringLiterals;
using namespace GraphRows;

namespace {

// No book binds as NULL.
[[nodiscard]] QVariant bookColumn(qint64 bookId) { return bookId > 0 ? QVariant(bookId) : QVariant(QMetaType(QMetaType::LongLong)); }

} // namespace

qint64 Graph::recordFact(qint64 node, const QString &kind, const QString &value, const std::optional<GraphMoment> &revealed,
                         const std::optional<GraphWritten> &written) {
    const qint64 bookId = revealed ? revealed->place.bookId : 0;
    const GraphPlace place = revealed && bookId > 0 ? revealed->place : GraphPlace();
    const QString anchor = revealed && bookId > 0 ? anchorText(revealed->anchor) : QString("");
    // Of no book and written by hand in a tenant, it is that tenant's (#109).
    const QString byHandIn = bookId > 0 ? QString("") : writtenIn(node);
    const QString tenant = written ? written->tenant : byHandIn;
    // Revealed again in the same book: the earlier moment stands. Of no
    // book, the fact is kept anew as the latest word (in its tenant), in one
    // batch, so the log never takes it for removed.
    const Library::Batch batch(*m_library);
    bool again = false;
    QSqlQuery before = m_library->query(QString("SELECT %1 FROM graph_facts WHERE node_id = ? AND kind = ? AND value = ? "
                                                "AND COALESCE(book_id, 0) = ? AND tenant = ?")
                                            .arg(factColumns),
                                        {node, kind, value, bookId, tenant});
    if (before.next()) {
        const GraphFact known = factFrom(before);
        before.finish();
        if (bookId == 0)
            again = m_library->exec("DELETE FROM graph_facts WHERE id = ?", {known.id});
        else if (known.revealed.place.notAfter(place))
            return known.id;
        else
            return m_library->exec("UPDATE graph_facts SET section = ?, fraction = ?, anchor = ? WHERE id = ?",
                                   {place.section, place.fraction, anchor, known.id})
                       ? known.id
                       : 0;
    }
    const qint64 kept = m_library
                            ->insert("INSERT INTO graph_facts (node_id, kind, value, book_id, section, fraction, anchor, tenant) "
                                     "VALUES (?, ?, ?, ?, ?, ?, ?, ?)",
                                     {node, kind, value, bookColumn(bookId), place.section, place.fraction, anchor, tenant})
                            .value_or(0);
    // Written in a tenant, or said again, by hand: the log says so at a tick of
    // its own, so it is the latest word on every computer, and not removed (left
    // to the write, a fact is as old as its thing's last change, to the second).
    // One taken from another computer keeps the stamp it had there.
    if (kept > 0 && (again || !tenant.isEmpty()))
        ChangeLogGraph::sayFact(*m_library, kept, written.transform([](const GraphWritten &there) { return there.saidAt; }));
    return kept;
}

void Graph::keepOnNode(const GraphNode &known, const QString &kind, const QString &said) {
    if (kind == "summary") {
        m_library->exec("UPDATE graph_nodes SET summary = ?, updated = ? WHERE id = ?", {said, Spaces::wallSeconds(*m_library), known.id});
    } else if (kind == "alias" && known.name.compare(said, Qt::CaseInsensitive) != 0
               && !known.aliases().contains(said, Qt::CaseInsensitive)) {
        QJsonObject data = known.data;
        data.insert("aliases", QJsonArray::fromStringList(known.aliases() << said));
        m_library->exec("UPDATE graph_nodes SET data = ?, updated = ? WHERE id = ?",
                        {QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)), Spaces::wallSeconds(*m_library), known.id});
    }
}

bool GraphFact::tells(QStringView kind) {
    return kind == u"summary" || kind == u"alias" || kind == u"when" || kind == u"branch" || LookedUp::isKind(kind);
}

QString GraphFact::kept(const QString &kind, const QString &value) {
    if (kind == "alias" || kind == "name")
        return value.simplified();
    if (kind == "when")
        return EventTime::kept(value);
    if (const auto looked = LookedUp::kept(kind, value))
        return *looked;
    return value.trimmed();
}

qint64 Graph::learn(qint64 id, const QString &kind, const QString &value, const std::optional<GraphMoment> &revealed) {
    const QString said = GraphFact::kept(kind, value);
    const auto known = node(id);
    if (!known || said.isEmpty() || !GraphFact::learnable(kind))
        return 0;
    if (kind == "alias" && known->name.compare(said, Qt::CaseInsensitive) == 0)
        return 0; // its own name is no other name
    if (m_keep && !m_keep->admits(*this, id, kind, said))
        return 0;
    keepOnNode(*known, kind, said);
    return recordFact(id, kind, said, revealed);
}

qint64 Graph::keepWritten(qint64 id, const GraphWritten &written) {
    const QString said = GraphFact::kept(written.kind, written.value);
    const auto known = node(id);
    if (!known || said.isEmpty() || written.tenant.isEmpty())
        return 0;
    if (written.onNode)
        keepOnNode(*known, written.kind, said);
    return recordFact(id, written.kind, said, std::nullopt, written);
}

QStringList Graph::written(qint64 node, const QString &kind, const QString &tenant) const {
    QStringList values;
    for (QSqlQuery query = m_library->query(u"SELECT value FROM graph_facts WHERE node_id = ? AND kind = ? AND tenant = ? "
                                            "AND book_id IS NULL ORDER BY id"_s,
                                            {node, kind, tenant});
         query.next();)
        values << query.value(0).toString();
    return values;
}

bool Graph::anyChapterDescribed() const {
    return m_library->query(u"SELECT 1 FROM graph_facts WHERE kind = 'style.chapter' LIMIT 1"_s).next();
}
