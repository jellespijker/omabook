#pragma once

#include <QByteArray>

// The last thing a crashing Omabook does (#16, ADR 0017): writes the signal,
// what was said about it and the stack's addresses to a file, then lets the
// signal end the process as it would have, so that a core dump is made as
// before. Nothing is sent from here; the next start reads the file
// (crashfile.h). Everything the handler writes is made ready beforehand, as a
// signal handler may allocate nothing and take no lock.
namespace CrashHandler {

// Whether a handler can be installed at all: never under a sanitizer, which
// reports a crash itself.
[[nodiscard]] bool available() noexcept;

// Catches SIGSEGV, SIGBUS, SIGILL, SIGFPE and SIGABRT, writing to `path`, a
// file that begins with `header` (whole lines). False, with nothing changed,
// under a sanitizer or where one of them is handled by someone else.
[[nodiscard]] bool install(const QByteArray &path, const QByteArray &header);
// Back to what there was.
void uninstall() noexcept;
[[nodiscard]] bool installed() noexcept;

// What is known of a crash about to happen: a whole line that goes in the
// file. Qt's fatal message and the type of an exception nothing caught each
// have a place of their own.
enum class Note { Fatal, Exception };
void note(Note kind, const QByteArray &line) noexcept;
// A whole line of what happened before; the newest few are kept.
void addCrumb(const QByteArray &line) noexcept;

// A loaded part of the running program, as the loader has it.
struct Part {
    quint64 start = 0;  // where it was mapped
    QByteArray buildId; // in hex, empty where it has none
};
// The part that holds `address`; one at 0 where none does.
[[nodiscard]] Part partHolding(quint64 address);

} // namespace CrashHandler
