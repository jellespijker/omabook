#include "snapshotforgetting.h"

#include <algorithm>
#include <ranges>
#include <utility>

#include "snapshotdestinations.h"
#include "snapshotturn.h"

using namespace Qt::StringLiterals;

namespace {

// The one snapshot of `kept` whose id begins with `id`: refused when none
// does, or more than one, so a typo never forgets another than was meant.
[[nodiscard]] std::expected<Restic::Snapshot, Failure> only(const QList<Restic::Snapshot> &kept, const QString &id) {
    const auto begins = [&id](const Restic::Snapshot &snapshot) { return snapshot.id.startsWith(id); };
    const auto found = std::ranges::find_if(kept, begins);
    if (found == kept.end())
        return std::unexpected(Failure(Failure::Code::SnapshotForgetUnknown, {id}));
    if (std::ranges::count_if(kept, begins) > 1)
        return std::unexpected(Failure(Failure::Code::SnapshotIdAmbiguous, {id}));
    return *found;
}

// The id of a snapshot of `going` that is the newest of `kept` (oldest
// first) of one of the libraries `inUse`; empty when none is.
[[nodiscard]] QString newestInUse(const QList<Restic::Snapshot> &kept, const QList<Restic::Snapshot> &going, const QStringList &inUse) {
    for (const QString &library : inUse) {
        const auto newest = std::ranges::find_if(std::views::reverse(kept),
                                                 [&library](const Restic::Snapshot &snapshot) { return snapshot.tags.contains(library); });
        if (newest != std::views::reverse(kept).end() && std::ranges::contains(going, newest->id, &Restic::Snapshot::id))
            return newest->id;
    }
    return {};
}

} // namespace

SnapshotForgetting::SnapshotForgetting(SnapshotPlace place, QStringList inUse) : m_place(std::move(place)), m_inUse(std::move(inUse)) {}

std::expected<SnapshotForgetting::Plan, Failure> SnapshotForgetting::plan(const Chosen &chosen) const {
    const Snapshots snapshots(m_place, {});
    if (!snapshots.ready())
        return std::unexpected(snapshots.unready());
    const auto kept = Restic::snapshots(m_place.repository, {u"omabook"_s});
    if (!kept)
        return std::unexpected(kept.error());
    AtPlace here{.place = SnapshotForgetting::here, .snapshots = {}};
    for (const QString &id : chosen.ids) {
        const auto one = only(*kept, id);
        if (!one)
            return std::unexpected(one.error());
        if (!std::ranges::contains(here.snapshots, one->id, &Restic::Snapshot::id))
            here.snapshots << *one;
    }
    // A library in use always has one to go back to.
    if (const QString newest = newestInUse(*kept, here.snapshots, m_inUse); !newest.isEmpty())
        return std::unexpected(Failure(Failure::Code::SnapshotNewestInUse, {newest.left(8)}));
    return Plan{.places = {here}};
}

std::expected<SnapshotForgetting::Forgotten, Failure> SnapshotForgetting::forget(const Plan &plan,
                                                                                 const std::function<void()> &waiting) const {
    // Here, after a snapshot being taken, never during one.
    const auto turn = SnapshotTurn::take(m_place.state, waiting);
    if (!turn)
        return std::unexpected(turn.error());
    Forgotten forgotten;
    for (const AtPlace &at : plan.places) {
        QStringList ids;
        for (const Restic::Snapshot &snapshot : at.snapshots)
            ids << snapshot.id;
        if (const auto done = Restic::forget(m_place.repository, ids); !done)
            forgotten.notReached << NotReached{.place = at.place, .why = done.error()};
        else
            forgotten.reached << at.place;
    }
    return forgotten;
}

namespace {

// The repository of the destination named `name`, with its password.
[[nodiscard]] std::expected<ResticRepository, Failure> destinationRepository(const SnapshotPlace &place, const QString &name) {
    const SnapshotDestinations destinations(place);
    const auto destination = destinations.find(name);
    if (!destination)
        return std::unexpected(Failure(Failure::Code::DestinationUnknown, {name}));
    return destinations.repositoryOf(*destination);
}

} // namespace

std::expected<SnapshotForgetting::AtPlace, Failure> SnapshotForgetting::keptAt(const QString &destination) const {
    const auto repository = destinationRepository(m_place, destination);
    if (!repository)
        return std::unexpected(repository.error());
    const auto kept = Restic::snapshots(*repository, {u"omabook"_s});
    if (!kept)
        return std::unexpected(kept.error());
    return AtPlace{.place = destination, .snapshots = *kept};
}

std::expected<void, Failure> SnapshotForgetting::forgetAt(const AtPlace &at, const std::function<void()> &waiting) const {
    const auto repository = destinationRepository(m_place, at.place);
    if (!repository)
        return std::unexpected(repository.error());
    // After a snapshot being taken, as here.
    const auto turn = SnapshotTurn::take(m_place.state, waiting);
    if (!turn)
        return std::unexpected(turn.error());
    QStringList ids;
    for (const Restic::Snapshot &snapshot : at.snapshots)
        ids << snapshot.id;
    return Restic::forget(*repository, ids);
}
