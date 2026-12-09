#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <expected>
#include <functional>

#include "failure.h"
#include "restic.h"
#include "snapshots.h"

// Forgetting snapshots the person chooses (ADR 0023, #431): the one way a
// snapshot goes other than by thinning. plan() is the dry run, which changes
// nothing: for each place the snapshots are kept, those that would go there,
// or why the choice is refused. forget() carries a plan out and gives back the
// room only they took. A place is this computer's repository (`here`) for now;
// the destinations and the hub join the plan as places of their own.
class SnapshotForgetting {
public:
    // The place that is this computer's own repository.
    static constexpr QLatin1StringView here{"here"};

    // What the person chose to forget: snapshots by their id (a short id will do).
    struct Chosen {
        QStringList ids;
    };

    // At one place, the snapshots that would go there.
    struct AtPlace {
        QString place;
        QList<Restic::Snapshot> snapshots;
    };
    struct Plan {
        QList<AtPlace> places;
    };

    // A place that couldn't be reached, which still keeps what was to go there.
    struct NotReached {
        QString place;
        Failure why;
    };
    struct Forgotten {
        QStringList reached;
        QList<NotReached> notReached;
    };

    // `inUse`: the tags (Snapshots::libraryTag) of the libraries in use, whose newest snapshot always stays.
    SnapshotForgetting(SnapshotPlace place, QStringList inUse);

    // The dry run: what `chosen` takes at each place. Refused when an id names
    // no snapshot or more than one, or when it would take the newest snapshot
    // of a library in use.
    [[nodiscard]] std::expected<Plan, Failure> plan(const Chosen &chosen) const;

    // Forgets what `plan` says at each place, after a snapshot being taken
    // there, calling `waiting` first when it has to wait for one.
    [[nodiscard]] std::expected<Forgotten, Failure> forget(const Plan &plan, const std::function<void()> &waiting = {}) const;

    // Every snapshot kept at the destination named `destination`, its place
    // (#437): what forgetting the destination would forget there first. All of
    // them, the newest of a library in use too, which this computer keeps.
    // Refused when it is no destination, or can't be reached.
    [[nodiscard]] std::expected<AtPlace, Failure> keptAt(const QString &destination) const;
    // Forgets them there, in the turn forget() takes.
    [[nodiscard]] std::expected<void, Failure> forgetAt(const AtPlace &at, const std::function<void()> &waiting = {}) const;

private:
    SnapshotPlace m_place;
    QStringList m_inUse;
};
