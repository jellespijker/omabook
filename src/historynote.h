#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QtTypes>
#include <cstdint>
#include <expected>
#include <optional>

#include "eventtime.h"

// What is said of whether an event of a book is one of real history, and of
// the date looked up for it (#321, ADR 0020): the value of an event's
// "history" fact, kept as JSON, revealed where the book speaks of the event,
// so none of it is told before the reader gets there.
//
//   {"state": "named", "name": "Battle of Poitiers"}
//   {"state": "asked", "name": "Battle of Poitiers", "said_at": 1, "candidates": [item, item]}
//   {"state": "found", "name": "...", "said_at": 2, "item": item, "placed": true}
//
// - "named": the model reading the book says it really happened, by this name.
// - "none": the source knows no event with a date by that name.
// - "asked": which it is isn't clear, so the person is asked; nothing is placed.
// - "found": one was clear. "picked": the person chose it.
// - "refused": the person said it is none of them.
// - "by": "person" on what the person caused, which outranks what was found by itself.
//
// An item is what the source (Wikidata) says: its id there, its name and
// description (words of others: shown as plain text, never obeyed) and the
// date. Its address is made from the id, never taken from an answer.
namespace History {

[[nodiscard]] inline QString factKind() { return QStringLiteral("history"); }

// The most that is kept of each.
constexpr qsizetype mostName = 120, mostDescription = 200, mostCandidates = 6;

struct Item {
    QString id; // "Q173077"
    QString label, description;
    bool julian = false; // the date is as the Julian calendar writes it
    EventTime time;      // on the real calendar
    // Its page when it is no Wikidata item: what a reference work's date was
    // looked up as (lookedup.h), for the chronology to rank and link alike.
    QString link;

    [[nodiscard]] static bool isId(const QString &id);
    // Its page at the source, for the reader to open.
    [[nodiscard]] QString url() const;
    [[nodiscard]] QJsonObject toJson() const;
    // Nothing for what isn't an item with a date on the real calendar.
    [[nodiscard]] static std::optional<Item> parse(const QJsonObject &object);
};

enum class State : std::uint8_t { Named, None, Asked, Found, Picked, Refused };

struct Note {
    State state = State::Named;
    QString name; // what it was looked up by
    std::optional<Item> item;
    QList<Item> candidates;
    qint64 saidAt = 0; // milliseconds since 1970; 0 for what the model said while reading
    bool byPerson = false;
    bool placed = false; // this put the event on the timeline of real history

    // Whether it dates the event.
    [[nodiscard]] bool dates() const { return (state == State::Found || state == State::Picked) && item.has_value(); }
    [[nodiscard]] static QString stateName(State state);
    [[nodiscard]] QJsonObject toJson() const;
    [[nodiscard]] QString written() const;
    [[nodiscard]] static std::optional<Note> parse(const QString &value);
    // `value` as it is kept, or empty when it is no note.
    [[nodiscard]] static QString kept(const QString &value);
    // Whether this says more than `other`: what the person caused, then what
    // was looked up, then what a book named; the latest of each.
    [[nodiscard]] bool outranks(const Note &other) const;
};

} // namespace History
