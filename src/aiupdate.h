#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QtTypes>
#include <functional>
#include <optional>

#include "aiversions.h"
#include "graphbuilder.h"
#include "library.h"

// Bringing books processed before up to date with what the AI features learned
// since (#318, ADR 0018): which books are behind and what they would gain,
// what bringing them up to date would send, and doing it, for the command
// line, the MCP server and the window.
//
// Nothing here starts by itself, and run() does only what a plan said: it is
// given the plan the person said yes to, sends no request more than it counted
// and no page past the place the reader was at then, or is at now. What a
// person added, changed, merged or removed by hand stays so (GraphKeep). Each
// answer is kept as it comes, with how far the book now is (AiVersions), so a
// run stopped goes on there, here or on another computer that synced.
namespace AiUpdate {

// A book that is behind, with something that can be sent for it now.
struct Behind {
    qint64 book = 0;
    QString title;
    QList<AiVersions::Feature> features;
    QStringList gains; // what it would gain, in sentences

    [[nodiscard]] QJsonObject toJson() const;
};
// Of these books, or of every book when none are named.
[[nodiscard]] QList<Behind> behind(const Library &library, const std::optional<QList<qint64>> &books = std::nullopt);

struct Plan {
    struct Item {
        qint64 book = 0;
        QString title;
        QList<AiVersions::Feature> features;
        QStringList gains;
        std::optional<GraphPlace> upTo; // where the reader is: nothing past it is sent
        qsizetype characters = 0;       // of the book's text that would be sent
        int requests = 0;
        int lookups = 0; // requests to the reference works of plugins (#442), not to the model
        QString skipped; // why this book is left out, when it is
    };
    QList<Item> items;
    int books = 0; // the ones that would be worked on
    int requests = 0;
    int lookups = 0;
    qsizetype characters = 0;

    // Tokens, roughly, as GraphBatch::Plan counts them.
    [[nodiscard]] qint64 tokens() const { return characters / 4 + static_cast<qint64>(requests) * 4000; }
    // Tells one plan from another: a yes is to this one.
    [[nodiscard]] QString mark() const;
    [[nodiscard]] QJsonObject toJson() const;
};
// What bringing these books up to date would send. Nothing is sent.
[[nodiscard]] Plan plan(const Library &library, const QList<qint64> &books);

struct Done {
    int books = 0, requests = 0;
    int times = 0, connections = 0, chapters = 0; // events dated, connections made, chapters described
    int lookedUp = 0;                             // events dated from Wikidata (#321)
    QStringList problems;
    bool stopped = false; // it was asked to stop before the end

    [[nodiscard]] QJsonObject toJson() const;
};
// Works through the books of a plan in turn. `stop` is asked before every
// request, and `said` hears of each one answered: which book of how many, and
// the totals so far.
Done run(Library &library, const Plan &plan, const GraphBuild::Asker &ask, const std::function<bool()> &stop = {},
         const std::function<void(int index, int total, const QString &title, const Done &soFar)> &said = {});

} // namespace AiUpdate
