#pragma once

#include <QString>
#include <chrono>
#include <functional>
#include <memory>

#include "reportconfig.h"
#include "reportscrub.h"
#include "reportsender.h"
#include "reportstore.h"

// Crash and error reports (#13, #16), and the count of runs that Sentry's
// release health is made of (#326, ADR 0017). Nothing here runs unless
// start() is called, which is only where reports are on (reportconfig.h):
// turned off, or in a build with no address, there is no handler, no folder
// and nothing sent.
//
// What becomes a report: a crash (a signal, an exception nothing caught, Qt's
// qFatal), a critical message in the log, and an error of Omabook's own views
// (a TypeError or ReferenceError in qrc:/). Everything else logged is what
// happened before, the newest of which go along.
namespace Reports {

struct Setup {
    Build build;
    QString program; // window, cli or mcp
    QString folder;  // the Store's
    ReportScrub::Place place;
    // Asked before anything is sent: still on, and said what is sent before this run.
    std::function<bool()> allowed;
    // The network when empty.
    std::function<std::unique_ptr<Transport>()> transport;
    // Whether this run may be counted (reportrun.h): the window's and the MCP
    // server's every one, the commands' once a day.
    bool counted = false;
};

// A session sends no more than these from what it logs; the same fault once.
constexpr int aSession = 5;

// Watches the log and catches crashes from here on, and takes up what a crash
// left. False where the build's address isn't one reports are sent to.
bool start(Setup setup);
[[nodiscard]] bool running();
// Sends what waits, without waiting for it; needs the application to be there.
void deliver();
// The same, waiting no longer than `longest`: for a command about to end.
void flush(std::chrono::milliseconds longest);
// This run ended as it should: what is counted of it says so, and for how long.
void finish();
// The program is ending: no more is sent; a crash on the way out is still caught.
void end();
// Turned off: watches nothing, counts nothing and sends nothing, and forgets what waited.
void stop();

} // namespace Reports
