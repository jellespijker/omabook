#pragma once

#include <expected>

#include "failure.h"

// What asks a program that runs until it is stopped to stop: SIGTERM, as
// systemd and docker send it, and SIGINT. Left to themselves they end the
// process where it stands, with whatever it holds left behind (#307).
namespace StopSignals {

// From now on the first of them quits the application's event loop, so that
// exec() returns and what was made before it is let go of; a second one ends
// the process at once, as before. Called once, with the application made.
[[nodiscard]] std::expected<void, Failure> quitOnStop();

} // namespace StopSignals
