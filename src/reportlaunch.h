#pragma once

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <functional>
#include <memory>

#include "reportconfig.h"
#include "reportscrub.h"
#include "reportsender.h"

// What a start of the program may report (#326): sending is on unless turned
// off, but nothing is sent by the run that first tells the person, so that they
// can turn it off before anything leaves.
namespace Reports {

// Where a start finds itself: the program's own surroundings, or a test's.
struct Ground {
    Build build;
    QString configFile;
    QProcessEnvironment environment; // as the program was started
    QString folder;                  // the Store's
    // Asked only where reporting starts.
    std::function<ReportScrub::Place()> place;
    // The network when empty.
    std::function<std::unique_ptr<Transport>()> transport;
};

// "window", "cli" or "mcp" for these arguments; empty for what reports nothing:
// the hub, and the command about the reports itself.
[[nodiscard]] QString programOf(const QStringList &given, bool command);

class Launch {
public:
    // Reads whether the person had been told before this run began.
    Launch(Ground ground, QString program);
    // Starts reporting where nothing says no, and may again in the same run,
    // once it was switched back on. Turned off in config.json, what waited is
    // thrown away.
    void start() const;
    // The program is ending: says how this run ended, waiting no more than a
    // moment. `terminal` is a command whose person reads what it says: where
    // they have yet to be told, the note to print is returned, and noted as told.
    [[nodiscard]] QString end(bool terminal) const;
    // What a command tells, once.
    [[nodiscard]] static QString note();

private:
    [[nodiscard]] Why why() const;

    Ground m_ground;
    QString m_program;
    bool m_toldBefore;
};

} // namespace Reports
