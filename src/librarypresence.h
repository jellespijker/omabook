#pragma once

#include <QString>
#include <optional>

#include "failure.h"

// Whether a library is where it is looked for, and whether one is expected
// there (#221). A drive not connected, a share not mounted or a folder moved
// away leaves nothing at a library's path, or the empty folder it was mounted
// on. Where a library is expected, Library::open makes no new one in its place
// unless that was asked for (Library::createIfMissing): the person would be
// left with two libraries of one name, one of them hidden under a mount.
//
// One is expected where config.json names it (the one in use, or one of the
// list), and where this program opened one before. While config.json can't be
// read, which it names isn't known, so one is expected in any folder: the
// usual one would otherwise take the place of the person's own.
//
// Nor is one made in a folder --library names without --create, whoever knows
// of it: a mistyped name would look like an empty library (#248).
namespace LibraryPresence {

// Whether the folder holds a library now.
[[nodiscard]] bool there(const QString &folder);
// Whether config.json names the folder, or may: it can't be read.
[[nodiscard]] bool configured(const QString &folder);
// Why no library is made in the folder unasked: one is expected there, or the
// folder was named for this run. None where there is one, or one may be made.
[[nodiscard]] std::optional<Failure> refusal(const QString &folder);
// Not there, and not to be made unasked.
[[nodiscard]] bool missing(const QString &folder);
// --library named the folder without asking for a new library in it.
void named(const QString &folder);
// Remembers that a library was opened there. The usual folder, which
// config.json doesn't name until another is chosen, is written down in it, so
// the next program knows of it too.
void opened(const QString &folder);

} // namespace LibraryPresence
