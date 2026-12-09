#pragma once

#include <QCommandLineParser>
#include <QStringList>
#include <optional>

#include "graphcommands.h"
#include "library.h"

// `omabook graph build` of several books after the fact (GraphBatch), named,
// found or all that were read, and `omabook graph jobs`, how many of them are
// built at once (#432).
namespace GraphCommands {

// `build <book> <book>...`, `--read`, `--query`, `--estimate`; `--jobs` for how
// many at once this run. `json` keeps the progress off standard error.
[[nodiscard]] Kept buildBooks(Library &library, const QCommandLineParser &parser, const QStringList &words, bool json);

// `jobs`: how many books are built at once, and why; `jobs <n>` sets it,
// `jobs auto` leaves it to Omabook again. None for any other word, which the
// command answers with its usage.
[[nodiscard]] std::optional<Kept> jobs(const QStringList &words);

} // namespace GraphCommands
