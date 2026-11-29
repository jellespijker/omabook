#pragma once

#include <QByteArray>
#include <optional>

#include "reportevent.h"

// The file a crash leaves (#16): lines the handler writes (crashhandler.h),
// each a word and what it says, read at the next start into the event that is
// sent. Only the lines named here are read, each in its own shape.
namespace CrashFile {

// What the file begins with: whose program it was, on what.
[[nodiscard]] QByteArray header(const Reports::System &system);
// The line of what happened before, of a message that may already be said.
[[nodiscard]] QByteArray crumb(const Reports::Crumb &crumb);
// The lines of Qt's fatal message and of the type of an exception nothing caught.
[[nodiscard]] QByteArray fatal(const QString &message);
[[nodiscard]] QByteArray exception(const QString &type);

struct Read {
    Reports::Event event;
    bool whole = false; // the handler got to the file's end
};
// What a crash's file says; nothing for a file that isn't one, or says too little.
[[nodiscard]] std::optional<Read> read(const QByteArray &contents);

} // namespace CrashFile
