#include "hubsetup.h"

#include <QTime>

#include "hubkeeper.h"
#include "hubrequests.h"
#include "hubschedule.h"
#include "hubsnapshots.h"
#include "hubwork.h"

using namespace Qt::StringLiterals;

namespace {

constexpr int hoursInADay = 24;

// The nightly snapshot at `hour`, its copies to the destinations an hour on.
void retime(HubSchedule &schedule, int hour) {
    schedule.moveDaily(u"snapshot"_s, QTime(hour, 0));
    schedule.moveDaily(u"destinations"_s, QTime((hour + 1) % hoursInADay, 0));
}

} // namespace

HubSetup::HubSetup(const Parts &parts)
    : m_ai({.settings = parts.settings,
            .state = parts.state,
            .secrets = parts.secrets.get(),
            .waiting = [&work = parts.work.get()] { return work.waiting(); },
            .changing = [&work = parts.work.get()] { work.stopForChange(); },
            .changed = [&work = parts.work.get()] { std::ignore = work.retryNow(); }}),
      m_libraries(parts.keeper.get(), parts.state),
      m_choices({.state = parts.state,
                 .settings = parts.settings,
                 .libraries = [&keeper = parts.keeper.get()] { return keeper.names(); },
                 .waiting = [&work = parts.work.get()](const HubWorkChoice &choice) { return work.waiting(choice); },
                 .changed = [&work = parts.work.get()] { work.reconsider(); }}),
      m_backups({.state = parts.state,
                 .snapshots = parts.snapshots.get(),
                 .destinations = parts.destinations.get(),
                 .schedule = parts.schedule.get(),
                 .retime = [&schedule = parts.schedule.get()](int hour) { retime(schedule, hour); },
                 .restore = HubSnapshots::restoring(parts.snapshots.get()),
                 .listed = HubSnapshots::listing(parts.snapshots.get()),
                 .diffed = HubSnapshots::diffing(parts.snapshots.get())}) {
    parts.work.get().follow([this] { return m_choices.current(); });
    retime(parts.schedule.get(), HubBackups::hourIn(parts.state));
}

void HubSetup::addTo(HubRequests &requests) {
    m_ai.addTo(requests);
    m_libraries.addTo(requests);
    m_choices.addTo(requests);
    m_backups.addTo(requests);
}
