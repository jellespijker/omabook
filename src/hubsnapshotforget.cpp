#include "hubsnapshotforget.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <span>
#include <tuple>

#include "hubkeeper.h"
#include "library.h"
#include "libraryuse.h"
#include "log.h"
#include "snapshotforgetting.h"

using namespace Qt::StringLiterals;

namespace {

// The libraries in use: the hub's, and those of the computers each is paired with (LibraryUse), so the newest of each stays.
[[nodiscard]] SnapshotForgetting::InUse inUse(HubKeeper &keeper) {
    SnapshotForgetting::InUse used;
    std::ignore = keeper.whole([&used](std::span<Library *const> libraries) -> std::expected<void, Failure> {
        used = LibraryUse::ofHub(libraries);
        return {};
    });
    return used;
}

[[nodiscard]] HubRequests::Answer forgetting(const Snapshots &snapshots) {
    return [&snapshots](const QJsonObject &asked, HubKeeper &keeper) -> std::expected<QJsonObject, Failure> {
        QStringList ids;
        for (const auto &id : asked.value("snapshots"_L1).toArray())
            ids << id.toString();
        const SnapshotForgetting forgetting(snapshots.place(), inUse(keeper));
        const auto plan = forgetting.plan({.ids = ids});
        if (!plan)
            return std::unexpected(plan.error());
        // Nothing goes unless the request says so.
        if (asked.value("dry_run"_L1).toBool(true))
            return SnapshotForgetting::toJson(*plan);
        const auto forgotten = forgetting.forget(
            *plan, [] { qCInfo(lcHub) << "A snapshot is being taken; forgetting the snapshots asked waits until it is done."; });
        if (!forgotten)
            return std::unexpected(forgotten.error());
        qCInfo(lcHub).noquote() << asked.value("computer"_L1).toString() << "had" << ids.size() << "of the hub's snapshots forgotten.";
        for (const SnapshotForgetting::NotReached &one : forgotten->notReached)
            qCWarning(lcHub).noquote() << "Not forgotten at" << one.place.name() << u"yet, until it is reached: "_s + one.why.english();
        return SnapshotForgetting::toJson(*plan, *forgotten);
    };
}

} // namespace

void HubSnapshotForget::addTo(HubRequests &requests, const Snapshots &snapshots) {
    requests.add(u"snapshots-forget"_s, forgetting(snapshots));
}

void HubSnapshotForget::finish(const SnapshotPlace &place) {
    const auto finished = SnapshotForgetting(place, {}).finish();
    if (!finished) {
        qCWarning(lcHub).noquote() << "The unfinished forgets of snapshots weren't tried:" << finished.error().english();
        return;
    }
    for (const SnapshotForgetting::Place &at : finished->reached)
        qCInfo(lcHub).noquote() << "Forgotten at" << at.name() << "too, as was asked.";
    for (const SnapshotForgetting::NotReached &one : finished->notReached)
        qCWarning(lcHub).noquote() << "Still not forgotten at" << one.place.name() << u": "_s + one.why.english();
    for (const QString &name : finished->letGo)
        qCWarning(lcHub).noquote() << "Not forgotten at" << name
                                   << "after all: it is no destination any more, and what it keeps stays there.";
}
