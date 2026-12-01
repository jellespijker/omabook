#pragma once

#include <QString>
#include <QStringList>
#include <expected>
#include <functional>
#include <memory>

#include "failure.h"

class QLockFile;

// The authorized_keys file a hub writes (ADR 0012, 0019), and what holds it:
// the one place a line goes in or out, for the computers' keys (HubComputers)
// and the observers' (HubObservers). sshd gives a key the forced command of
// the first line that holds it, so a key has one role: whoever writes a line
// holds the lock, looks that the key has no other, and then writes.
namespace HubKeyFile {

// Held while the computers, the observers and authorized_keys are read and
// written again, by whoever does: `hub allow` and a session, each a program of
// its own. Refused when it can't be had: nothing is written then.
[[nodiscard]] std::expected<std::unique_ptr<QLockFile>, Failure> hold(const QString &state);

// The lines of `file`; none when there is no such file. Refused when it is
// there and can't be read.
[[nodiscard]] std::expected<QStringList, Failure> lines(const QString &file);

// A line that lets `key` ("ssh-ed25519 AAAA...") run nothing but
// `<program> hub <what> --key '<fingerprint>'`, with `restrict` (no terminal,
// no forwarding, no ~/.ssh/rc). Refused when a word of the program would end
// its quotes.
struct Line {
    QStringList program;
    QString what; // "session" or "observe"
    QString fingerprint;
    QString key;
};
[[nodiscard]] std::expected<QString, Failure> forced(const QString &file, const Line &line);

// The words every line that runs `hub <what>` holds, before the fingerprint.
// The container's entrypoint and login spell the observers' the same.
[[nodiscard]] QString marker(const QString &what);
// What such a line says, by which the hub knows it again.
[[nodiscard]] QString mark(const QString &what, const QString &fingerprint);

// `file` written again without the lines `drop` says, and with `add` after the
// others when given; its folder and the file its user's alone.
using Drop = std::function<bool(const QString &line)>;
[[nodiscard]] std::expected<void, Failure> rewrite(const QString &file, const Drop &drop, const QString &add);

} // namespace HubKeyFile
