#pragma once

#include <QStringList>

// A start of Omabook that only asks what it is: its help, a command's, or its
// version. Such a start writes nothing (#337): no settings or plugin approvals,
// no log, no reports, no library, no snapshot and no view in the file manager.
namespace HelpRequest {

// Whether the command line `given` (the program's name first, then the command,
// if any) asks only that: nothing at all, the command `help`, or an option
// asking for help or the version anywhere before "--".
[[nodiscard]] bool asked(const QStringList &given);

} // namespace HelpRequest
