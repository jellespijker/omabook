#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <expected>
#include <functional>
#include <optional>

#include "failure.h"
#include "restic.h"
#include "snapshots.h"

// Forgetting snapshots the person chooses (ADR 0023, #431): the one way a
// snapshot goes other than by thinning. plan() is the dry run, which changes
// nothing: for each place the snapshots are kept, those that would go there,
// or why the choice is refused. forget() carries a plan out and gives back the
// room only they took. A place is this computer's repository (`here`) or one
// of its destinations (#435), by its name; a snapshot is matched at a
// destination by its library and time (its tags and time), as restic's id
// differs in each repository. What a place not reached still keeps is an
// unfinished forget, kept in the snapshots' state folder over a restart
// (unfinished-forgets.json) until finish(), at night, gets it done.
class SnapshotForgetting {
public:
    // The place that is this computer's own repository.
    static constexpr QLatin1StringView here{"here"};

    // What the person chose to forget: snapshots by their id (a short id will do).
    struct Chosen {
        QStringList ids;
    };
    // Or every snapshot of a library no longer in use (#436), by its folder on this computer.
    struct OfLibrary {
        QString folder;
    };

    // At one place, the snapshots that would go there.
    struct AtPlace {
        QString place;
        // As the place holds them; at a destination not reached, as they are here, matched there once it is.
        QList<Restic::Snapshot> snapshots;
        std::optional<Failure> unreached; // why a destination wasn't reached for the dry run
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
    // The same of every snapshot of the library in `library.folder`, here and
    // at each destination. Refused while it is in use: one whose newest
    // snapshot stays. Whether a linked computer uses it is the caller's to ask
    // first (LibraryUse).
    [[nodiscard]] std::expected<Plan, Failure> plan(const OfLibrary &library) const;

    // Forgets what `plan` says at each place, after a snapshot being taken
    // there, calling `waiting` first when it has to wait for one. What a
    // place not reached keeps is an unfinished forget there.
    [[nodiscard]] std::expected<Forgotten, Failure> forget(const Plan &plan, const std::function<void()> &waiting = {}) const;

    // The unfinished forgets: at each place not reached yet, the snapshots still to go there.
    [[nodiscard]] QList<AtPlace> unfinished() const;
    // Forgets what is still to go at each place, as the nightly run does; a
    // place still not reached stays unfinished, one no longer a destination is let go.
    [[nodiscard]] std::expected<Forgotten, Failure> finish(const std::function<void()> &waiting = {}) const;

    // Every snapshot kept at the destination named `destination`, its place
    // (#437): what forgetting the destination would forget there first. All of
    // them, the newest of a library in use too, which this computer keeps.
    // Refused when it is no destination, or can't be reached.
    [[nodiscard]] std::expected<AtPlace, Failure> keptAt(const QString &destination) const;
    // Forgets them there, in the turn forget() takes.
    [[nodiscard]] std::expected<void, Failure> forgetAt(const AtPlace &at, const std::function<void()> &waiting = {}) const;

    // A plan as JSON, as `omabook snapshot forget --json` prints it and the
    // hub's `snapshots-forget` answers it (#438): {"dry_run": true, "places":
    // [{"place", "snapshots", "reached", "error"?}]}; with what forgetting it
    // did, "dry_run": false, "forgotten" (the places) and "not_reached"
    // ([{"place", "error"}]). Failures in English: it is read by programs and
    // by another computer.
    [[nodiscard]] static QJsonObject toJson(const Plan &plan);
    [[nodiscard]] static QJsonObject toJson(const Plan &plan, const Forgotten &forgotten);

private:
    SnapshotPlace m_place;
    QStringList m_inUse;
};
