#include "spacereducer.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <array>
#include <tuple>
#include <utility>

#include "edgenotes.h"
#include "hlc.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QJsonObject parseObject(const QString &text) { return QJsonDocument::fromJson(text.toUtf8()).object(); }

void takeMax(SpaceStamp &target, const SpaceStamp &candidate) {
    if (candidate > target)
        target = candidate;
}

void foldCollection(ReducedCollection &col, const SpaceOperation &op) {
    if (op.field == "removed"_L1) {
        if (op.value == "1"_L1)
            takeMax(col.removed, {op.hlc, op.device, 0, op.value});
        else
            takeMax(col.alive, {op.hlc, op.device, 1, op.value});
        return;
    }
    takeMax(col.alive, {op.hlc, op.device, 1, op.value});
    if (op.field.startsWith("book:"_L1)) {
        const QString bookGid = op.field.mid(5);
        int prio = 0;
        if (op.value == "in"_L1)
            prio = 2;
        else if (op.value == "out"_L1)
            prio = 1;
        takeMax(col.books[bookGid], {op.hlc, op.device, prio, op.value});
        return;
    }
    takeMax(col.fields[op.field], {op.hlc, op.device, 1, op.value});
}

void foldAnnotation(ReducedAnnotation &annotation, const SpaceOperation &op) {
    if (op.field == "removed"_L1) {
        if (op.value == "1"_L1)
            takeMax(annotation.removed, {op.hlc, op.device, 0, op.value});
        else
            takeMax(annotation.alive, {op.hlc, op.device, 1, op.value});
        return;
    }
    takeMax(annotation.alive, {op.hlc, op.device, 1, op.value});
    takeMax(annotation.fields[op.field], {op.hlc, op.device, 1, op.value});
}

void foldNode(ReducedNode &node, const SpaceOperation &op) {
    if (op.field == "removed"_L1) {
        if (op.value == "1"_L1)
            takeMax(node.removed, {op.hlc, op.device, 0, op.value});
        else
            takeMax(node.alive, {op.hlc, op.device, 1, op.value});
        return;
    }
    takeMax(node.alive, {op.hlc, op.device, 1, op.value});
    if (op.field.startsWith("seen:"_L1)) {
        const QJsonObject obj = parseObject(op.value);
        node.sightings[op.field.mid(5)].append({op.hlc, SpaceMoment{BookPlace::fromJson(obj), obj.value("anchor").toString()}});
        return;
    }
    if (op.field.startsWith("unseen:"_L1)) {
        qint64 &latest = node.unseen[op.field.mid(7)];
        latest = std::max(latest, op.hlc);
        return;
    }
    if (op.field.startsWith("alias:"_L1)) {
        const QString alias = op.field.mid(6).trimmed();
        const int prio = (op.value != "0"_L1 && !op.value.isEmpty()) ? 2 : 0;
        if (!alias.isEmpty())
            takeMax(node.aliases[alias], {op.hlc, op.device, prio, prio > 0 ? u"1"_s : u"0"_s});
        return;
    }
    takeMax(node.fields[op.field], {op.hlc, op.device, 1, op.value});
}

// Where a thing was met in each book: the earliest place said there since
// it was last taken away (#136), once every operation is folded, whatever
// their order.
void settleSightings(ReducedNode &node) {
    for (auto book = node.sightings.cbegin(); book != node.sightings.cend(); ++book) {
        const qint64 cut = node.unseen.value(book.key(), -1);
        for (const auto &[hlc, moment] : *book)
            if (hlc > cut && (!node.seen.contains(book.key()) || moment.earlierThan(node.seen.value(book.key()))))
                node.seen.insert(book.key(), moment);
    }
}

void foldFact(ReducedFact &fact, const SpaceOperation &op) {
    if (op.field == "removed"_L1 && op.value == "1"_L1) {
        takeMax(fact.removed, {op.hlc, op.device, 0, op.value});
        return;
    }
    if (op.field != "revealed"_L1)
        return;
    takeMax(fact.alive, {op.hlc, op.device, 1, op.value});
    const QJsonObject obj = parseObject(op.value);
    fact.nodeGid = obj.value("node").toString();
    fact.kind = obj.value("kind").toString();
    fact.value = obj.value("value").toString();
    fact.bookGid = obj.value("book").toString();
    fact.tenant = obj.value("tenant").toString();
    const SpaceMoment candidate{BookPlace::fromJson(obj), obj.value("anchor").toString()};
    if (!fact.hasMoment || (!fact.bookGid.isEmpty() && candidate.earlierThan(fact.moment))) {
        fact.moment = candidate;
        fact.hasMoment = true;
    }
}

// What is said of a relation is settled once all of it is folded
// (EdgeNotes::settle): what was said before a removal no longer counts.
void foldEdge(ReducedEdge &edge, const SpaceOperation &op) {
    if (op.field == "removed"_L1 && op.value == "1"_L1) {
        takeMax(edge.removed, {op.hlc, op.device, 0, op.value});
        return;
    }
    const bool link = op.field == "link"_L1;
    if (!link && !EdgeNotes::keyOf(op.field))
        return;
    if (link)
        takeMax(edge.alive, {op.hlc, op.device, 1, op.value});
    edge.said.append({link ? QString() : op.field, {op.hlc, op.device, 1, op.value}});
}

void foldDay(ReducedDay &day, const SpaceOperation &op) {
    if (op.field == "removed"_L1 && op.value == "1"_L1) {
        takeMax(day.removed, {op.hlc, op.device, 0, op.value});
    } else if (op.field == "range"_L1) {
        takeMax(day.alive, {op.hlc, op.device, 1, op.value});
        const QJsonObject obj = parseObject(op.value);
        day.bookGid = obj.value("book").toString();
        day.day = obj.value("day").toString();
        day.from = std::min(day.from, obj.value("from").toDouble());
        day.to = std::max(day.to, obj.value("to").toDouble());
        day.seconds = std::max(day.seconds, obj.value("seconds").toInteger());
    } else {
        return;
    }
    day.valid = !day.bookGid.isEmpty() && !day.day.isEmpty() && !SpaceReducer::isRemoved(day.alive, day.removed);
}

} // namespace

bool SpaceMoment::earlierThan(const SpaceMoment &other) const noexcept {
    return place < other.place || (place == other.place && anchor > other.anchor);
}

bool SpaceReducer::isRemoved(const SpaceStamp &alive, const SpaceStamp &removed) noexcept {
    if (removed.hlc < 0)
        return false;
    if (alive.hlc < 0)
        return true;
    // A tie of the same device is one write that removed it, as a baseline
    // writes a removed collection's name and its removal at the time it has.
    return std::tie(removed.hlc, removed.device) >= std::tie(alive.hlc, alive.device);
}

void SpaceReducer::foldBook(ReducedBook &book, const SpaceOperation &op) {
    // What says two ids are not one book is of no book's fields (BookLinks, #158).
    if (op.field == "not_same_as"_L1)
        return;
    if (op.field == "removed"_L1) {
        if (op.value != "0"_L1 && !op.value.isEmpty())
            takeMax(book.removed, {op.hlc, op.device, 0, op.value});
        else
            takeMax(book.alive, {op.hlc, op.device, 1, op.value});
        return;
    }
    if (op.field == "removed_at"_L1) {
        takeMax(book.fields[op.field], {op.hlc, op.device, 1, op.value});
        return;
    }
    takeMax(book.alive, {op.hlc, op.device, 1, op.value});
    if (op.field.startsWith("tag:"_L1)) {
        const QString tag = op.field.mid(4).trimmed();
        const int prio = (op.value != "0"_L1 && !op.value.isEmpty()) ? 2 : 0;
        if (!tag.isEmpty())
            takeMax(book.tagSet[tag], {op.hlc, op.device, prio, prio > 0 ? u"1"_s : u"0"_s});
        return;
    }
    takeMax(book.fields[op.field], {op.hlc, op.device, 1, op.value});
}

namespace {

[[nodiscard]] qint64 stampedHlc(const ReducedBook &book, qint64 raw, const QString &stampField) {
    if (raw < 0)
        return 0;
    const auto stamp = book.fields.constFind(stampField);
    if (stamp != book.fields.cend() && stamp->hlc >= raw)
        return Hlc::normalize(stamp->value.toLongLong());
    return Hlc::normalize(raw);
}

[[nodiscard]] bool isReadingField(const QString &field) {
    return field == "shelf"_L1 || field == "rating"_L1 || field == "finished"_L1 || field == "paper"_L1;
}

[[nodiscard]] qint64 rawFieldHlc(const ReducedBook &book, const QString &field) {
    qint64 raw = -1;
    if (const auto it = book.fields.constFind(field); it != book.fields.cend())
        raw = it->hlc;
    if (field == "tags"_L1) {
        for (auto it = book.tagSet.cbegin(); it != book.tagSet.cend(); ++it)
            raw = std::max(raw, it.value().hlc);
    }
    return raw;
}

} // namespace

qint64 SpaceReducer::fieldHlc(const ReducedBook &book, const QString &field) {
    if (field == "progress"_L1) {
        const auto it = book.fields.constFind(field);
        if (it == book.fields.cend() || it->value.isEmpty())
            return 0;
        return Hlc::normalize(parseObject(it->value).value("hlc").toInteger(it->hlc));
    }
    if (field == "removed"_L1)
        return stampedHlc(book, book.removed.hlc, u"removed_at"_s);
    return stampedHlc(book, rawFieldHlc(book, field), isReadingField(field) ? u"reading_at"_s : u"details_at"_s);
}

qint64 SpaceReducer::detailsHlc(const ReducedBook &book) {
    static constexpr std::array detailKeys{"title"_L1,       "authors"_L1,   "series"_L1,    "series_index"_L1, "publisher"_L1,
                                           "language"_L1,    "isbn"_L1,      "published"_L1, "description"_L1,  "tags"_L1,
                                           "identifiers"_L1, "has_cover"_L1, "cover_hash"_L1};
    qint64 best = 0;
    for (const QLatin1StringView key : detailKeys)
        best = std::max(best, fieldHlc(book, QString(key)));
    return best;
}

qint64 SpaceReducer::readingHlc(const ReducedBook &book) {
    static constexpr std::array readingKeys{"shelf"_L1, "rating"_L1, "finished"_L1, "paper"_L1};
    qint64 best = 0;
    for (const QLatin1StringView key : readingKeys)
        best = std::max(best, fieldHlc(book, QString(key)));
    return best;
}

namespace {

[[nodiscard]] bool isSameAs(const SpaceOperation &op) {
    return op.field == "same_as"_L1 && (op.entity == "book"_L1 || op.entity == "node"_L1);
}

// The id a group of linked ids stands for, shortening the path on the way.
[[nodiscard]] QString rootOf(QHash<QString, QString> &parent, const QString &id) {
    QString root = id;
    while (parent.contains(root) && parent.value(root) != root)
        root = parent.value(root);
    for (QString at = id; at != root;)
        at = std::exchange(parent[at], root);
    return root;
}

} // namespace

QHash<QString, QString> SpaceReducer::sameAs(std::span<const SpaceOperation> ops, QLatin1StringView entity) {
    // Of two groups that are joined, the smaller root stays the root, so the
    // root of every group is its smallest id, whatever the order of the links.
    QHash<QString, QString> parent;
    for (const SpaceOperation &op : ops) {
        if (!isSameAs(op) || op.entity != entity || op.id.isEmpty() || op.value.isEmpty() || op.id == op.value)
            continue;
        const QString one = rootOf(parent, op.id);
        const QString other = rootOf(parent, op.value);
        parent.insert(std::max(one, other), std::min(one, other));
        parent.insert(std::min(one, other), std::min(one, other));
    }
    QHash<QString, QString> canonical;
    for (const QString &id : parent.keys())
        canonical.insert(id, rootOf(parent, id));
    return canonical;
}

bool SpaceReducer::tieByValue(const QString &entity, const QString &field) {
    return entity == "book"_L1 && (field == "shelf"_L1 || field == "rating"_L1 || field == "finished"_L1);
}

bool SpaceReducer::writtenAfter(const Written &op, const Written &before) {
    return op.space == before.space ? op.seq > before.seq : std::tie(op.hlc, op.tie) > std::tie(before.hlc, before.tie);
}

bool SpaceReducer::grows(const QString &field) {
    return field.startsWith("seen:"_L1) || field.startsWith("set:"_L1) || field == "revealed"_L1 || field == "link"_L1
           || field == "range"_L1 || field == "same_as"_L1 || field == "not_same_as"_L1;
}

namespace {

ReducedState reduceOf(std::span<const SpaceOperation> ops, std::span<const SpaceOperation> links, const QString &device) {
    SpaceFold fold(SpaceReducer::sameAs(links), SpaceReducer::sameAs(links, "node"_L1));
    for (const SpaceOperation &op : ops)
        if (device.isEmpty() || op.device == device)
            fold.add(op);
    return fold.finish();
}

} // namespace

ReducedState SpaceReducer::reduce(std::span<const SpaceOperation> ops) { return reduceOf(ops, ops, {}); }

void SpaceWritten::add(const SpaceOperation &op) {
    if (op.device != m_device)
        return;
    if (SpaceReducer::grows(op.field)) {
        m_written << op;
        return;
    }
    const QString key = op.entity + u'\x1f' + op.id + u'\x1f' + op.field;
    const auto at = m_last.constFind(key);
    if (at == m_last.cend()) {
        m_last.insert(key, m_written.size());
        m_written << op;
        return;
    }
    const auto written = [](const SpaceOperation &one) {
        return SpaceReducer::Written{one.space, one.seq, one.hlc, SpaceReducer::tieByValue(one.entity, one.field) ? one.value : QString()};
    };
    if (SpaceReducer::writtenAfter(written(op), written(m_written.at(*at))))
        m_written[*at] = op;
}

void SpaceFold::add(const SpaceOperation &op) {
    if (isSameAs(op))
        return;
    if (op.entity == "book"_L1)
        SpaceReducer::foldBook(m_state.books[m_books.value(op.id, op.id)], op);
    else if (op.entity == "collection"_L1)
        foldCollection(m_state.collections[op.id], op);
    else if (op.entity == "node"_L1)
        foldNode(m_state.nodes[m_things.value(op.id, op.id)], op);
    else if (op.entity == "fact"_L1)
        foldFact(m_state.facts[op.id], op);
    else if (op.entity == "edge"_L1)
        foldEdge(m_state.edges[op.id], op);
    else if (op.entity == "reading_log"_L1)
        foldDay(m_state.days[op.id], op);
    else if (op.entity == "annotation"_L1)
        foldAnnotation(m_state.annotations[op.id], op);
    else if (op.entity == "copy"_L1)
        foldAnnotation(m_state.copies[op.id], op);
    else if (op.entity == "scan"_L1)
        foldAnnotation(m_state.scans[op.id], op);
    else if (op.entity == "finding"_L1)
        foldAnnotation(m_state.findings[op.id], op);
}

ReducedState SpaceFold::finish() {
    for (ReducedNode &node : m_state.nodes)
        settleSightings(node);
    for (ReducedEdge &edge : m_state.edges)
        EdgeNotes::settle(edge);
    return std::exchange(m_state, {});
}

namespace {

[[nodiscard]] QList<SpaceOperation> writtenBy(std::span<const SpaceOperation> ops, const QString &device) {
    SpaceWritten written(device);
    for (const SpaceOperation &op : ops)
        written.add(op);
    return written.operations();
}

} // namespace

ReducedState SpaceReducer::reduce(std::span<const SpaceOperation> ops, const QString &device) {
    return reduceOf(writtenBy(ops, device), ops, device);
}

ReducedState SpaceReducer::reduceByName(std::span<const SpaceOperation> ops, const QString &device) {
    return reduceOf(writtenBy(ops, device), {}, device);
}
