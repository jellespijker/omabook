#pragma once

#include <QByteArray>
#include <QString>

#include "reportevent.h"

// The names of the functions on a crash's stack that fall in Omabook itself
// (#327), taken from the symbols the program exports, which stay in it when it
// is stripped. A build whose debug symbols Sentry never got (omarchy-pkgs',
// the AUR's, one's own) is read by them. Only the program that crashed can say
// them: the one that reads the crash's file asks its own symbols, and only
// where its build id is the crashed one's. Frames of other parts get no name
// here.
namespace CrashNames {

// Fills in `function` for the frames in the part named "omabook". A function
// that isn't exported (one local to its file, one inlined into another) gets
// none, and a frame there is the exported function around it, or nothing.
void add(Reports::Event &event);

// A symbol's name as a report says it: demangled, without its parameters, and a
// lambda as {lambda}. Empty for what isn't a C++ or C name.
[[nodiscard]] QString readable(const QByteArray &symbol);

} // namespace CrashNames
