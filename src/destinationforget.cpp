#include "destinationforget.h"

#include "snapshotdestinations.h"

std::expected<SnapshotForgetting::AtPlace, Failure> DestinationForget::kept(const SnapshotPlace &place, const QString &name) {
    return SnapshotForgetting(place, {}).keptAt(name);
}

std::expected<void, Failure> DestinationForget::forget(const SnapshotPlace &place, const QString &name,
                                                       const std::optional<SnapshotForgetting::AtPlace> &forgetting,
                                                       const std::function<void()> &waiting) {
    SnapshotDestinations destinations(place);
    if (!destinations.find(name))
        return std::unexpected(Failure(Failure::Code::DestinationUnknown, {name}));
    if (forgetting && !forgetting->snapshots.isEmpty())
        if (const auto done = SnapshotForgetting(place, {}).forgetAt(*forgetting, waiting); !done)
            return std::unexpected(done.error());
    return destinations.remove(name);
}
