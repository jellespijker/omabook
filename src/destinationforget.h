#pragma once

#include <QString>
#include <expected>
#include <functional>
#include <optional>

#include "failure.h"
#include "snapshotforgetting.h"
#include "snapshots.h"

// Forgetting a destination (#437, ADR 0025), as the command line and the
// window both ask it: what is kept there is shown first, the dry run of
// forgetting it there too, and it is left there unless the person says so;
// left, its recovery key alone opens it, as nothing here keeps its password
// any more. Then the destination and its secrets go.
namespace DestinationForget {

// What forgetting the destination `name` would forget there first, if the
// person says so: every snapshot kept there, and roughly the room that gives
// back. Refused when it is no destination, or can't be reached now.
[[nodiscard]] std::expected<SnapshotForgetting::AtPlace, Failure> kept(const SnapshotPlace &place, const QString &name);

// Forgets the destination `name`, leaving what is kept there; or, with
// `forgetting` (kept()'s, as it was shown), forgetting that there first,
// calling `waiting` when a snapshot being taken is waited for. When that
// fails, the destination stays, with its secrets.
[[nodiscard]] std::expected<void, Failure> forget(const SnapshotPlace &place, const QString &name,
                                                  const std::optional<SnapshotForgetting::AtPlace> &forgetting,
                                                  const std::function<void()> &waiting = {});

} // namespace DestinationForget
