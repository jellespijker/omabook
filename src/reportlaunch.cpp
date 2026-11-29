#include "reportlaunch.h"

#include <chrono>

#include "reports.h"
#include "settings.h"

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

QString Reports::programOf(const QStringList &given, bool command) {
    if (!command)
        return u"window"_s;
    const QString first = given.value(1);
    const QString second = given.value(2);
    if (first == "reports"_L1 || (first == "hub"_L1 && (second == "run"_L1 || second == "session"_L1)))
        return {};
    return first == "mcp"_L1 && second != "install"_L1 ? u"mcp"_s : u"cli"_s;
}

Reports::Launch::Launch(Ground ground, QString program)
    : m_ground(std::move(ground)), m_program(std::move(program)), m_toldBefore(told(m_ground.configFile)) {}

Reports::Why Reports::Launch::why() const { return decide(m_ground.build, m_ground.configFile, m_ground.environment); }

void Reports::Launch::start() const {
    if (m_program.isEmpty())
        return;
    const Why now = why();
    if (now == Why::Config || now == Why::ConfigUnreadable)
        Store(m_ground.folder).forget();
    if (now != Why::On)
        return;
    const auto allowed = [ground = m_ground, toldBefore = m_toldBefore] {
        return toldBefore && decide(ground.build, ground.configFile, ground.environment) == Why::On;
    };
    Reports::start({.build = m_ground.build,
                    .program = m_program,
                    .folder = m_ground.folder,
                    .place = m_ground.place(),
                    .allowed = allowed,
                    .transport = m_ground.transport,
                    .counted = m_toldBefore});
}

QString Reports::Launch::end(bool terminal) const {
    finish();
    flush(2s);
    Reports::end();
    if (!terminal || m_program.isEmpty() || why() != Why::On || told(m_ground.configFile))
        return {};
    Settings(m_ground.configFile).setReportsTold(true);
    return note();
}

QString Reports::Launch::note() {
    return u"Note: Omabook sends reports of its crashes and errors, and counts its starts (when, how long, how they ended, the "
           "version and a random id of this install), to Sentry, in the EU. This is on unless you turn it off: omabook reports off. "
           "Nothing was sent by this run. omabook help reports says what is sent and what never is."_s;
}
