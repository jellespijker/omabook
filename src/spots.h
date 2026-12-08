#pragma once

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <expected>
#include <optional>

#include "failure.h"

class Library;

// A spot: where paper copies stand (GLOSSARY, ADR 0024). One node of a tree
// the person builds, of any depth and with any names: a room, a cabinet in
// it, a row in that, a box in the attic. Never "shelf", which says a book's
// reading status and how the library is shown, nor "location" or "place": a
// place is a point in a book.
struct Spot {
    QString id;     // what it is called on every computer of the person: "sp:" and a UUID
    QString name;   // "Shelf 2"
    QString parent; // the spot it is in, by its id; empty for one at the top

    [[nodiscard]] QJsonObject toJson() const;
};

// The spots there are, read at once (#396). A spot is kept in the change log
// of the personal space and nowhere else, as a loan is (ADR 0022): the entity
// `spot`, a field for each thing said of it (`name`, `parent`), the latest
// winning, and a removal a tombstone (`removed`). There is no table of spots:
// they are few, and every question asked of them (a path, what is under a
// spot) is asked of the whole tree. They travel to one's own computers and
// into no shared or published space.
//
// A paper copy says where it stands by its spot's id (CopyDetails::spot). It
// stands in that spot, or, once that one is removed, in the nearest spot above
// it that is still there; a copy is never lost with its spot.
class SpotTree {
public:
    explicit SpotTree(const Library &library);

    // Every spot there is, in the order of their paths.
    [[nodiscard]] QList<Spot> all() const;
    // Where something said to be in the spot called `id` stands: that spot, or
    // the nearest above it that is still there. Empty for nowhere.
    [[nodiscard]] QString standing(const QString &id) const;
    // That spot, when there is one.
    [[nodiscard]] std::optional<Spot> spot(const QString &id) const;
    // The names from the top down to that spot ("Study", "Left cabinet",
    // "Shelf 2"), and as they are shown: "Study › Left cabinet › Shelf 2".
    [[nodiscard]] QStringList path(const QString &id) const;
    [[nodiscard]] QString pathText(const QString &id) const;
    // The spots directly in `parent` (empty: at the top).
    [[nodiscard]] QList<Spot> in(const QString &parent) const;
    // The spot that words name: its id; its whole path ("Study › Left
    // cabinet", with › or > between the names, in any case); or the end of
    // its path ("Shelf 2") when that ends one path only; else the start of its
    // id that no other spot's has. Refused when none is called so (NoSuchSpot)
    // and when more than one is (WhichSpot).
    [[nodiscard]] std::expected<Spot, Failure> find(const QString &said) const;

private:
    struct Known {
        Spot spot;
        bool removed = false;
    };
    QHash<QString, Known> m_spots;
};

namespace Spots {

// What stands between two names of a path as it is shown.
[[nodiscard]] QString separator();
// The names a path is written as, top down, each without the blanks around it.
[[nodiscard]] QStringList parts(const QString &path);
// Adds the spot `path` names inside the spot `in` (an id; empty for the top),
// and each above it in that path that is not there yet: "Study › Left
// cabinet" adds Study too where there is none. Answers the last. Refused when
// nothing is named (SpotNeedsName), when `in` is no spot (NoSuchSpot), and
// when all of it is there already (SpotThere). Two spots in one are never
// called the same, compared without regard to case.
[[nodiscard]] std::expected<Spot, Failure> add(const Library &library, const QString &path, const QString &in = {});

} // namespace Spots
