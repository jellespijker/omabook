#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QtTypes>
#include <expected>
#include <functional>
#include <optional>

#include "ai.h"
#include "airegistry.h"
#include "document.h"
#include "failure.h"
#include "graphpassages.h"
#include "library.h"
#include "styleprofile.h"

// The second layer of a style profile (#176, ADR 0016): what a model says of
// each chapter's tone, voice, tension, pace, turn and tropes, asked of the
// model for quick work (#143) and only on request. It answers in closed lists
// of words, and only what is in them is kept, so no name, phrase or turn of
// the plot comes with it. Never a page past where the reader is, unless the
// whole book is asked for.
namespace StyleDescribe {

// The most of one chapter that is sent (its start, middle and end), and of one request.
inline constexpr qsizetype chapterSent = 6000, requestSent = 24000;

// The chapters of a book that are wholly at or before `upTo`, as they are
// sent: a flowing book's sections, a paged book's pages put together into
// parts that start where its chapters do. Each is placed at its end.
[[nodiscard]] QList<GraphBuild::Passage> chapters(const Document &document, const GraphPlace &upTo);
// Those chapters as requests, each at most requestSent characters.
[[nodiscard]] QList<QList<GraphBuild::Passage>> requests(const QList<GraphBuild::Passage> &chapters);
[[nodiscard]] AiRequest request(const QList<GraphBuild::Passage> &chapters);
// What an answer says of the chapters sent; nothing when it isn't the JSON asked for.
[[nodiscard]] std::optional<QList<StyleProfile::Chapter>> understood(const QString &answer, const QList<GraphBuild::Passage> &chapters);

// Asks a model one thing and waits for its whole answer.
using Asker = std::function<std::expected<QString, Failure>(const AiRequest &request)>;
// One that asks the window's model, waiting on the thread it is called on, a
// worker's: the factory is copied, as whoever made it may go while it works.
[[nodiscard]] Asker waiting(AiRegistry::Answerer factory);

struct Done {
    int requests = 0;
    int chapters = 0; // described now
    QStringList problems;
    bool nothingRead = false; // the book isn't begun, so there is nothing to send
    [[nodiscard]] QJsonObject toJson() const;
};
// What of a book is described again: those of these sections that end at or
// before `upTo`.
struct Again {
    QList<int> sections;
    GraphPlace upTo;
};
// The requests describing them would take.
[[nodiscard]] std::expected<QList<QList<GraphBuild::Passage>>, Failure> asked(const Library &library, qint64 bookId, const Again &again);
// Describes them, as describe() does: each answer is kept as it comes.
[[nodiscard]] std::expected<Done, Failure> redescribe(const Library &library, qint64 bookId, const Again &again, const Asker &ask,
                                                      const std::function<bool()> &stop = {});

// Describes the chapters of a book not described yet, up to where it was
// read, or all of it with `whole`; `again` describes them anew. Each answer is
// kept as it comes; a call that fails, or `stop`, ends it there.
[[nodiscard]] std::expected<Done, Failure> describe(const Library &library, qint64 bookId, bool whole, bool again, const Asker &ask,
                                                    const std::function<bool()> &stop = {});

} // namespace StyleDescribe
