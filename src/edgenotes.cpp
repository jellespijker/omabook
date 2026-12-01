#include "edgenotes.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <tuple>

#include "bookplace.h"

using namespace Qt::StringLiterals;

namespace {

constexpr QLatin1StringView fieldMark{"noted:"};
// A placed note's key is its field too: an Omabook from before them leaves a
// field it doesn't know in its log and sends it on, and makes nothing of it.
constexpr QLatin1StringView placedMark{"placed:"};

[[nodiscard]] QStringList parts() { return {u"books"_s, u"tenants"_s, u"placed"_s}; }

[[nodiscard]] QJsonObject parseObject(const QString &text) { return QJsonDocument::fromJson(text.toUtf8()).object(); }

// What a relation's "link" says of it: its ends and kind, the earliest moment
// it was learned at, and what it carried of the others.
void foldLink(ReducedEdge &edge, const SpaceStamp &link) {
    const QJsonObject obj = parseObject(link.value);
    edge.sourceGid = obj.value("source").toString();
    edge.targetGid = obj.value("target").toString();
    edge.kind = obj.value("kind").toString();
    const QMap<QString, QString> noted = EdgeNotes::byKey(obj.value("notes").toString());
    for (auto note = noted.cbegin(); note != noted.cend(); ++note)
        EdgeNotes::take(edge.notes, note.key(), {link.hlc, link.device, 0, note.value()});
    const QString bookGid = obj.value("book").toString();
    const SpaceMoment candidate{BookPlace::fromJson(obj), obj.value("anchor").toString()};
    if (!bookGid.isEmpty() && (!edge.hasLearned || edge.bookGid.isEmpty() || candidate.earlierThan(edge.learned))) {
        edge.bookGid = bookGid;
        edge.learned = candidate;
        edge.hasLearned = true;
    }
}

// What a "link" notes of the relation, once the moment it was learned at is
// settled. A note goes with its place (#341): the relation's own is the latest
// said at that place of that book, or at no book's for one of none; one said
// further on in the book is not told earlier, so not taken (its placed note
// travels by itself); another book's is that book's note of it, as when it is
// said here (graph.h).
void noteOfLink(ReducedEdge &edge, const SpaceStamp &link) {
    const QJsonObject obj = parseObject(link.value);
    const QString note = obj.value("note").toString();
    const QString bookGid = obj.value("book").toString();
    if (!bookGid.isEmpty() && bookGid != edge.bookGid) {
        if (!note.isEmpty())
            EdgeNotes::take(edge.notes, u"books:"_s + bookGid, {link.hlc, link.device, 0, note});
        return;
    }
    if (!bookGid.isEmpty() && BookPlace::fromJson(obj) != edge.learned.place)
        return;
    // Said at no place of a relation that has one (another computer's, by
    // hand): kept as that book's with no place, told only at its end (#347).
    if (bookGid.isEmpty() && !edge.bookGid.isEmpty()) {
        if (!note.isEmpty())
            EdgeNotes::take(edge.notes, u"books:"_s + edge.bookGid, {link.hlc, link.device, 0, note});
        return;
    }
    if (!note.isEmpty() || edge.note.hlc < 0) {
        if (const SpaceStamp said{link.hlc, link.device, note.isEmpty() ? 0 : 1, note}; said > edge.note)
            edge.note = said;
    }
}

} // namespace

QString EdgeNotes::placedKey(const QString &bookGid, const BookPlace &place) {
    return placedMark + bookGid + u':' + QString::number(place.section) + u':' + QString::number(place.fraction, 'g', 17);
}

// A book's global id may hold a colon: the place is read from the end.
std::optional<EdgeNotes::Placed> EdgeNotes::placedOf(const QString &key) {
    const qsizetype fraction = key.lastIndexOf(u':');
    const qsizetype section = fraction > 0 ? key.lastIndexOf(u':', fraction - 1) : -1;
    if (!key.startsWith(placedMark) || section <= placedMark.size())
        return std::nullopt;
    bool whole = false;
    bool part = false;
    const BookPlace place{.section = key.sliced(section + 1, fraction - section - 1).toInt(&whole),
                          .fraction = key.sliced(fraction + 1).toDouble(&part)};
    if (!whole || !part)
        return std::nullopt;
    return Placed{key.sliced(placedMark.size(), section - placedMark.size()), place};
}

QString EdgeNotes::field(const QString &key) { return key.startsWith(placedMark) ? key : fieldMark + key; }

std::optional<QString> EdgeNotes::keyOf(const QString &field) {
    if (field.startsWith(placedMark))
        return field;
    return field.startsWith(fieldMark) ? std::optional(field.mid(fieldMark.size())) : std::nullopt;
}

QMap<QString, QString> EdgeNotes::byKey(const QString &json) {
    const QJsonObject notes = parseObject(json);
    QMap<QString, QString> keyed;
    for (const QString &part : parts()) {
        const QJsonObject said = notes.value(part).toObject();
        for (auto note = said.begin(); note != said.end(); ++note)
            keyed.insert(part + u':' + note.key(), note.value().toString());
    }
    return keyed;
}

QString EdgeNotes::json(const QMap<QString, QString> &notes) {
    QJsonObject whole;
    for (const QString &part : parts()) {
        const QString mark = part + u':';
        QJsonObject said;
        for (auto note = notes.cbegin(); note != notes.cend(); ++note)
            if (note.key().startsWith(mark))
                said.insert(note.key().mid(mark.size()), note.value());
        if (!said.isEmpty())
            whole.insert(part, said);
    }
    return whole.isEmpty() ? u""_s : QString::fromUtf8(QJsonDocument(whole).toJson(QJsonDocument::Compact));
}

void EdgeNotes::take(QMap<QString, SpaceStamp> &notes, const QString &key, const SpaceStamp &said) {
    const auto weight = [](const SpaceStamp &stamp) {
        return std::tuple(!stamp.value.isEmpty(), stamp.priority, stamp.hlc, stamp.device, stamp.value);
    };
    if (const auto there = notes.constFind(key); there == notes.cend() || weight(*there) < weight(said))
        notes.insert(key, said);
}

QMap<QString, QString> EdgeNotes::words(const QMap<QString, SpaceStamp> &notes) {
    QMap<QString, QString> words;
    for (auto note = notes.cbegin(); note != notes.cend(); ++note)
        words.insert(note.key(), note->value);
    return words;
}

void EdgeNotes::settle(ReducedEdge &edge) {
    const bool gone = SpaceReducer::isRemoved(edge.alive, edge.removed);
    QList<SpaceStamp> links;
    for (const auto &[field, said] : std::as_const(edge.said)) {
        if (!gone && SpaceReducer::isRemoved(said, edge.removed))
            continue;
        if (const std::optional<QString> key = keyOf(field)) {
            take(edge.notes, *key, {said.hlc, said.device, 1, said.value});
        } else {
            foldLink(edge, said);
            links << said;
        }
    }
    for (const SpaceStamp &link : std::as_const(links))
        noteOfLink(edge, link);
}
