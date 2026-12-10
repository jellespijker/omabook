#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>

#include "aiupdate.h"
#include "styledescribe.h"

// What is left to do of a book that is behind (aiupdate.h), and doing it.
namespace AiUpdateWork {

// The stretch of one feature's product still made by an older version.
struct Span {
    int from = 0;                  // the version it was made with
    std::optional<BookPlace> done; // up to where the newer one has taken over
    BookPlace until;               // as far as the older product goes
    BookPlace end;                 // as far as may be sent: `until`, or the reader's place before it

    [[nodiscard]] std::optional<GraphPlace> after(qint64 book) const {
        return done ? std::optional(GraphPlace{book, *done}) : std::nullopt;
    }
    [[nodiscard]] GraphPlace cap(qint64 book) const { return {book, end}; }
};

// What can be sent for a book now.
struct Due {
    std::optional<Span> graph, chronology;
    std::optional<GraphPlace> connections; // how far the book is compared
    std::optional<StyleDescribe::Again> style;
    int connectionsFrom = 0;
    std::optional<GraphPlace> reader; // where the reader is, nothing when the book isn't begun
    bool ahead = false;               // more is behind, past the reader's place
    // How far the things met wait to be looked up in a plugin's reference work (#442).
    std::optional<GraphPlace> lookUp;

    [[nodiscard]] bool any() const { return graph || chronology || connections || style || lookUp; }
    [[nodiscard]] QList<AiVersions::Feature> features() const;
    [[nodiscard]] QStringList gains() const;
    // Only what is of these features: what the plan named.
    void keepOnly(const QList<AiVersions::Feature> &named);
};
// How far a book's graph goes: as built here, or as another computer's record says.
[[nodiscard]] std::optional<BookPlace> builtOf(const Library &library, qint64 book);
// With `within`, no further than that place either.
[[nodiscard]] Due dueOf(const Library &library, const Book &book, const std::optional<GraphPlace> &within = std::nullopt);

// One book of a run under way.
struct Run {
    Library &library;                  // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    const AiUpdate::Plan::Item &item;  // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    AiUpdate::Done &done;              // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    const GraphBuild::Asker &ask;      // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    const std::function<bool()> &stop; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): short-lived call context
    std::function<void()> said;
    int sent = 0;       // requests made of this book's
    bool ended = false; // no more is asked for this book
};
void bringUp(Run &run, const Due &due);

} // namespace AiUpdateWork
