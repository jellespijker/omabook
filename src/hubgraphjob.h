#pragma once

#include <QString>
#include <atomic>
#include <expected>
#include <functional>
#include <optional>
#include <utility>

#include "failure.h"
#include "graphbuilder.h"

class Document;
class Library;
class Settings;

// What one job of the hub's work (#192) does with a library and its model, on
// the worker over the copy and again as its answers are laid in.
namespace HubGraphJob {

struct Built {
    int requests = 0, nodes = 0, edges = 0;
    bool complete = false;
};

// One request answered by the model the settings give quick work, waited
// for, unless `stop` comes first: then it is let go of, unanswered.
[[nodiscard]] std::expected<QString, Failure> asked(const Settings &settings, const AiRequest &request, const std::atomic_bool &stop);

// The graph of a book built whole in `library`, then compared with the other
// books: the same for the copy the model is asked over and for the library
// its answers are laid into, so both ask the same things in the same order.
[[nodiscard]] Built buildWhole(Library &library, const Document &document, qint64 book, const GraphBuild::Asker &ask,
                               const std::function<void(int requests)> &said = {});

// Then the chapters of it read are described, as the hub's setting says (#342).
// Last, so that a description that fails, or asks otherwise when its answers are
// laid in, costs the graph nothing; the next build asks again. How many requests.
[[nodiscard]] int describe(const Library &library, const Document &document, qint64 book, const GraphBuild::Asker &ask, bool describes);

// The file a book is read from, and its hash; nothing for a book with none Omabook reads.
[[nodiscard]] std::optional<std::pair<QString, QString>> fileOf(const Library &library, qint64 book);

} // namespace HubGraphJob
