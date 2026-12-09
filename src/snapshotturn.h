#pragma once

#include <QLockFile>
#include <QString>
#include <expected>
#include <functional>
#include <memory>

#include "failure.h"

// One at a time on a computer's snapshots (#434): a snapshot being taken, or
// snapshots being forgotten. restic would refuse a forget while a snapshot is
// being taken, after waiting a while; this waits as long as the snapshot
// takes. Held by a lock file in the snapshots' state folder, which the kernel
// lets go of when its holder ends, however it ends.
class SnapshotTurn {
    // Only take() makes one, holding the file by then.
    struct Taking {
        explicit Taking() = default;
    };

public:
    // Takes the turn on the snapshots whose state is in `state`, waiting for
    // whoever has it; `waiting` is called once first when it has to wait.
    [[nodiscard]] static std::expected<std::unique_ptr<SnapshotTurn>, Failure> take(const QString &state,
                                                                                    const std::function<void()> &waiting = {});

    SnapshotTurn([[maybe_unused]] Taking taking, const QString &file);

private:
    QLockFile m_lock;
};
