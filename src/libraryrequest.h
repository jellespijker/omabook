#pragma once

#include <QString>
#include <QStringList>
#include <expected>
#include <optional>

#include "failure.h"

// A library as a person or an agent asks for one. A mistyped folder is not an
// empty library (#248): one is made only where that is asked for as well, with
// --create on the command line or "create" over MCP.
namespace LibraryRequest {

// The command line `arguments` (the command, if any, first), taken before
// anything opens the library --library names. Without --create no library is
// made there. With it one is made when there is none, and --create is taken
// out for the commands that don't take it themselves.
[[nodiscard]] std::expected<QStringList, Failure> admit(QStringList arguments);

// A folder as it is typed to library_switch: absolute, "~/" being the home
// folder. None where nothing was typed, which is not the folder this runs in.
[[nodiscard]] std::optional<QString> folder(QString typed);

} // namespace LibraryRequest
