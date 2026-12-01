#pragma once

#include <expected>

#include "failure.h"

// What asks a program that runs until it is stopped to stop: SIGTERM, as
// systemd, docker and pkill send it, SIGINT, and for a window SIGHUP. Left to
// themselves they end the process where it stands, with whatever it holds left
// behind (#307, #366). One of the two below is called, once, with the
// application made.
namespace StopSignals {

// A daemon's: from now on SIGTERM or SIGINT quits the application's event
// loop, so that exec() returns and what was made before it is let go of. A
// second SIGTERM changes nothing: the hub's container sends one right after
// the first, which must not end the daemon before it has let go. A second
// SIGINT (Ctrl+C again) ends the process at once, as before.
[[nodiscard]] std::expected<void, Failure> quitOnStop();

// A window's, called right before exec(): SIGTERM, SIGINT or SIGHUP quits it
// as the person does (#366). The same signal again ends the process at once,
// so a window that hangs can still be stopped; another of the three doesn't,
// as a session ending may send more than one, and none cuts short what is done
// once exec() has returned. One the program was started ignoring (nohup) stays
// ignored.
[[nodiscard]] std::expected<void, Failure> quitWindowOnStop();

} // namespace StopSignals
