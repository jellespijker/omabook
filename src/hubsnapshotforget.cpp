#include "hubsnapshotforget.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <optional>
#include <span>
#include <tuple>

#include "hubkeeper.h"
#include "library.h"
#include "log.h"
#include "snapshotforgetting.h"
#include "snapshotrestore.h"

using namespace Qt::StringLiterals;

namespace {

// The tags of the libraries the hub keeps: each in use, so its newest snapshot stays.
[[nodiscard]] QStringList inUse(HubKeeper &keeper) {
    QStringList tags;
    std::ignore = keeper.whole([&tags](std::span<Library *const> libraries) -> std::expected<void, Failure> {
        for (const Library *library : libraries)
            tags << Snapshots::libraryTag(*library);
        return {};
    });
    return tags;
}

[[nodiscard]] QJsonArray placesJson(const SnapshotForgetting::Plan &plan) {
    QJsonArray places;
    for (const SnapshotForgetting::AtPlace &at : plan.places) {
        QJsonArray snapshots;
        for (const Restic::Snapshot &snapshot : at.snapshots)
            snapshots << SnapshotRestore::toJson(snapshot);
        QJsonObject place{{u"place"_s, at.place}, {u"snapshots"_s, snapshots}, {u"reached"_s, !at.unreached}};
        if (const std::optional<Failure> &why = at.unreached; why.has_value())
            place.insert(u"error"_s, why->english());
        places << place;
    }
    return places;
}

[[nodiscard]] QJsonObject forgottenJson(const SnapshotForgetting::Plan &plan, const SnapshotForgetting::Forgotten &forgotten) {
    QJsonArray notReached;
    for (const SnapshotForgetting::NotReached &one : forgotten.notReached)
        notReached << QJsonObject{{u"place"_s, one.place}, {u"error"_s, one.why.english()}};
    return {{u"dry_run"_s, false},
            {u"places"_s, placesJson(plan)},
            {u"forgotten"_s, QJsonArray::fromStringList(forgotten.reached)},
            {u"not_reached"_s, notReached}};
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
            return QJsonObject{{u"dry_run"_s, true}, {u"places"_s, placesJson(*plan)}};
        const auto forgotten = forgetting.forget(
            *plan, [] { qCInfo(lcHub) << "A snapshot is being taken; forgetting the snapshots asked waits until it is done."; });
        if (!forgotten)
            return std::unexpected(forgotten.error());
        qCInfo(lcHub).noquote() << asked.value("computer"_L1).toString() << "had" << ids.size() << "of the hub's snapshots forgotten.";
        for (const SnapshotForgetting::NotReached &one : forgotten->notReached)
            qCWarning(lcHub).noquote() << "Not forgotten at" << one.place << u"yet, until it is reached: "_s + one.why.english();
        return forgottenJson(*plan, *forgotten);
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
    for (const QString &name : finished->reached)
        qCInfo(lcHub).noquote() << "Forgotten at" << name << "too, as was asked.";
    for (const SnapshotForgetting::NotReached &one : finished->notReached)
        qCWarning(lcHub).noquote() << "Still not forgotten at" << one.place << u": "_s + one.why.english();
}
