#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QString>
#include <QStringList>
#include <cstdint>
#include <expected>
#include <optional>

#include "bookmeta.h"
#include "failure.h"
#include "lookedup.h"

// A reference work (#442, ADR 0026, GLOSSARY): a work about books, which
// Omabook looks the graph's things up in. A plugin knows one work, how to
// read its answers and which books it covers; core keeps the rest: when to
// ask, what leaves the computer, the reveal, the trust order and the limits
// on what comes back (referencelookup.h).
//
// A plugin says it is one in plugin.json, and asks for no `http`: every
// request is core's, to the host it declares, with only a name in it or an
// id an earlier answer held.
//
//   "reference": {"title": "Coppermind", "host": "coppermind.net",
//                 "search": "/w/api.php?action=query&list=search&format=json&srsearch={name}",
//                 "page": "/w/api.php?action=parse&format=json&prop=wikitext&page={id}",
//                 "link": "/wiki/{id}",
//                 "covers": {"authors": ["Brandon Sanderson"], "series": [], "worlds": ["Cosmere"]}}
//
// Its script reads what came back, in two top-level functions:
//   searched(name, answer) -> the ids of the pages that may go by the name
//   read(id, answer)       -> {title, aliases, claims: [claim]} (lookedup.h's claim)
namespace Reference {

// A name as a work's names, its titles and the library's are compared: its
// case, accents and a leading article aside, as Wikidata's are (ADR 0020).
[[nodiscard]] QString compared(const QString &name);

struct Covers {
    QStringList authors, series, worlds;
    // Whether a book is one of these: by an author, in a series, or of a
    // world (its series or one of its tags).
    [[nodiscard]] bool book(const BookMeta &meta) const;
};

struct Declaration {
    QString id; // the plugin's folder name
    QString title, host, search, page, link;
    Covers covers;

    // What of plugin.json's "reference" isn't right, for the manifest to say.
    enum class Wrong : std::uint8_t { Shape, Host, Paths, Covers };
    // plugin.json's "reference"; what is wrong, for what isn't one.
    [[nodiscard]] static std::expected<Declaration, Wrong> parse(const QString &id, const QJsonValue &value);
    // The address of a page, for the reader to open: at the declared host,
    // made from its id, never taken from an answer.
    [[nodiscard]] QString linkTo(const QString &page) const;
};

// A page of the work, as core takes it from the plugin.
struct Candidate {
    LookedUp::Page page;
    QStringList aliases;
    QList<LookedUp::Claim> claims; // those with a citation; the others are left out
};

// The most a plugin may answer, beyond which the answer is refused whole.
constexpr qsizetype mostPages = 10, mostAliases = 40, mostClaims = 100;

// What a plugin said of a page, checked and bounded; nothing when it is out
// of bounds or no page.
[[nodiscard]] std::optional<Candidate> checked(const QString &id, const QJsonValue &said);
// The ids a plugin read out of a search answer, checked: each an id that
// answer holds, so nothing else is asked about. Nothing when out of bounds.
[[nodiscard]] std::optional<QStringList> pagesIn(const QJsonValue &said, const QByteArray &answer);

// One reference work, as core asks it to read what came back.
class Work {
public:
    Work() = default;
    Work(const Work &) = delete;
    Work &operator=(const Work &) = delete;
    Work(Work &&) = delete;
    Work &operator=(Work &&) = delete;
    virtual ~Work() = default;

    [[nodiscard]] virtual const Declaration &declaration() const = 0;
    // Whether it can be asked now: its plugin is running.
    [[nodiscard]] virtual bool here() const = 0;
    [[nodiscard]] virtual std::expected<QJsonValue, Failure> searched(const QString &name, const QByteArray &answer) = 0;
    [[nodiscard]] virtual std::expected<QJsonValue, Failure> read(const QString &id, const QByteArray &answer) = 0;
};

} // namespace Reference
