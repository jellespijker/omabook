#pragma once

#include <QMap>
#include <QString>
#include <optional>

#include "bookplace.h"
#include "spacereducer.h"

// What a relation was noted in each book that said it and by hand in each
// tenant (graph_edges.notes, #109, ADR 0003), as it is kept in the row,
//
//   {"books": {book's global id: note}, "tenants": {tenant's global id: note},
//    "placed": {"<book's global id>:<section>:<fraction>": note}}
//
// where "placed" holds each note a book said with the place it was learned at
// (#347); "books" says which other books said the relation, and of one said
// before places were kept it is all there is. As it travels: whole in the
// relation's "link", and each note in a field of its own (#306), so that of
// two computers' words on one the later stands and neither takes the other's
// away. By key, "books:<gid>", "tenants:<gid>" or "placed:<gid>:<s>:<f>".
namespace EdgeNotes {

// A note's key by the place it was learned at, and the place a key says.
struct Placed {
    QString book;
    BookPlace place;
};
[[nodiscard]] QString placedKey(const QString &bookGid, const BookPlace &place);
[[nodiscard]] std::optional<Placed> placedOf(const QString &key);

// The field of a relation's operation that says the note of `key`.
[[nodiscard]] QString field(const QString &key);
// The key a field says the note of, if it is such a field.
[[nodiscard]] std::optional<QString> keyOf(const QString &field);

// The row's notes by key, and the row's text of them ("" for none).
[[nodiscard]] QMap<QString, QString> byKey(const QString &json);
[[nodiscard]] QString json(const QMap<QString, QString> &notes);

// Keeps `said` as the note of `key` where it outweighs the one there: words
// over none, a field of its own over what a "link" carried (a higher
// priority), and then the later.
void take(QMap<QString, SpaceStamp> &notes, const QString &key, const SpaceStamp &said);
// The notes kept so, without their stamps.
[[nodiscard]] QMap<QString, QString> words(const QMap<QString, SpaceStamp> &notes);

// Of a relation whose operations are all folded: what they say of it now.
// Nothing said before it was last taken away counts, unless it still is.
void settle(ReducedEdge &edge);

} // namespace EdgeNotes
