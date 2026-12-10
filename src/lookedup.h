#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringView>
#include <cstdint>
#include <optional>

#include "eventtime.h"
#include "historynote.h"

// What a reference work says of a thing the books already named (#442, ADR
// 0025, GLOSSARY "Looked-up fact"): the value of a thing's "lookedup" fact,
// kept as JSON. A claim is revealed at the place in a book its citation
// points to, so it is cut at the reader's place as every fact is; what was
// looked at without a claim is revealed where the thing was met, and says
// nothing of what was found.
//
//   {"work": "coppermind", "name": "Wit", "state": "looked"}
//   {"work": "coppermind", "name": "Wit", "state": "asked", "candidates": [{"id": "Hoid", "title": "Hoid"}, ...]}
//   {"work": "coppermind", "name": "Wit", "state": "found", "page": {"id": "Hoid", "title": "Hoid"},
//    "link": "https://coppermind.net/wiki/Hoid",
//    "claim": {"kind": "same", "name": "Hoid", "cite": {"work": "The Way of Kings", "chapter": "Chapter 3"}}}
//
// - "looked": one page went by the name; its claims are kept apart, each at its citation.
// - "none": no page went by the name.
// - "asked": several did and it isn't clear which; the person is asked, and nothing is placed.
// - "found": one claim of the page, at the place it cites.
// - "chosen": the person said which of them it is (with "page"); its claims follow, as for "looked".
// - "refused": the person said it is none of them.
//
// No copied text is kept: only the claim, its citation as the work writes it,
// and a link made from the page's id and the work's declared host.
namespace LookedUp {

[[nodiscard]] inline QString factKind() { return QStringLiteral("lookedup"); }

// The most that is kept of each.
constexpr qsizetype mostName = 120, mostCandidates = 6, mostId = 200, mostCited = 200;

struct Claim {
    enum class Kind : std::uint8_t { Name, Same, Date, Order };
    // For an order: the event happens before `name`, or after it.
    enum class Order : std::uint8_t { Before, After };
    Kind kind = Kind::Name;
    // Another name it goes by; the thing it is the same as; the event it
    // happens before or after.
    QString name;
    std::optional<EventTime> time; // for a date, on the real calendar or the story's
    Order order = Order::Before;
    // The citation as the work writes it: a work's title and a chapter's label.
    QString work, chapter;

    [[nodiscard]] QJsonObject toJson() const;
    // The relation a sameness or an order is kept as in the graph: "same as",
    // "before" or "after"; empty for a name or a date.
    [[nodiscard]] QString relation() const;
    // Nothing for what isn't a claim with a citation; words made plain and bounded.
    [[nodiscard]] static std::optional<Claim> parse(const QJsonObject &object);
};

struct Page {
    QString id, title;

    [[nodiscard]] QJsonObject toJson() const;
    [[nodiscard]] static std::optional<Page> parse(const QJsonObject &object);
    // Whether an id is one a link may be made of: plain words on one line.
    [[nodiscard]] static bool isId(const QString &id);
};

enum class State : std::uint8_t { Looked, None, Asked, Found, Refused, Chosen };

struct Fact {
    QString work; // the reference work: its plugin's folder name
    QString name; // what it was looked up by
    State state = State::Looked;
    std::optional<Page> page; // for a claim
    QString link;             // to the page, for the reader to check
    std::optional<Claim> claim;
    QList<Page> candidates; // for the person to choose among
    bool byPerson = false;

    [[nodiscard]] QJsonObject toJson() const;
    [[nodiscard]] QString written() const;
    [[nodiscard]] static std::optional<Fact> parse(const QString &value);
};

// Whether a fact of this kind is something looked up: of real history
// (historynote.h) or of a reference work.
[[nodiscard]] bool isKind(QStringView kind);
// What such a fact keeps of `value` (empty when it is none); nothing for another kind.
[[nodiscard]] std::optional<QString> kept(QStringView kind, const QString &value);

} // namespace LookedUp
