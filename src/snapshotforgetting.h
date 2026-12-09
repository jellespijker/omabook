#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QtTypes>
#include <expected>
#include <functional>
#include <optional>
#include <utility>

#include "failure.h"
#include "restic.h"
#include "snapshots.h"

// Forgetting snapshots the person chooses (ADR 0023, #431): the one way a
// snapshot goes other than by thinning. plan() is the dry run, which changes
// nothing: for each place the snapshots are kept, those that would go there
// and roughly the room that gives back, or why the choice is refused.
// forget() carries a plan out and gives back the room only they took. A place
// is this computer's repository or one of its destinations (#435); a
// snapshot is matched at a destination by its library and time (its tags and
// time), as restic's id differs in each repository. What a place not reached
// still keeps is an unfinished forget, kept in the snapshots' state folder
// over a restart (unfinished-forgets.json) until finish(), at night, gets it done.
class SnapshotForgetting {
public:
    // A place snapshots are kept: this computer's own repository, or one of
    // its destinations by its name. A destination always has a name, so none
    // is ever taken for this computer's, whatever it is called.
    struct Place {
        QString destination; // empty for this computer's own repository

        [[nodiscard]] static Place here() { return {}; }
        [[nodiscard]] static Place at(QString destination) { return {.destination = std::move(destination)}; }
        [[nodiscard]] bool isHere() const noexcept { return destination.isEmpty(); }
        // As the command line and the JSON name it: "here", or the destination's name.
        [[nodiscard]] QString name() const;
        bool operator==(const Place &) const = default;
    };

    // The libraries in use (#436, ADR 0023), as LibraryUse finds them: the
    // newest snapshot of each always stays, and none is forgotten whole.
    struct InUse {
        // A hub that couldn't be asked, or doesn't say whose libraries it keeps.
        struct Unasked {
            QString hub;
            Failure why;
        };
        QStringList tags;               // this computer's (or the hub's own) libraries, by their tag (Snapshots::libraryTag)
        QMap<QString, QString> devices; // the person's other computers' libraries, by device id: the hub that keeps each for them
        QStringList hubs;               // the hubs asked, which know a library by its device alone
        QList<Unasked> unasked;         // any library not here may be kept on one of these
    };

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
        Place place;
        // As the place holds them; at a destination not reached, as they are here, matched there once it is.
        QList<Restic::Snapshot> snapshots;
        std::optional<Failure> unreached; // why a destination wasn't reached for the dry run
        std::optional<qint64> freed;      // roughly the bytes forgetting them gives back there, when restic could tell
    };
    struct Plan {
        QList<AtPlace> places;
    };

    // A place that couldn't be reached, which still keeps what was to go there.
    struct NotReached {
        Place place;
        Failure why;
    };
    struct Forgotten {
        QList<Place> reached;
        QList<NotReached> notReached;
        // At night: destinations forgotten since a forget there was left unfinished, whose
        // snapshots stay there, for its recovery key alone to open (ADR 0023).
        QStringList letGo;
    };

    SnapshotForgetting(SnapshotPlace place, InUse inUse);

    // The dry run: what `chosen` takes at each place. Refused when an id names
    // no snapshot or more than one, or when it would take the newest snapshot
    // of a library in use, or maybe in use on a hub that couldn't be asked.
    [[nodiscard]] std::expected<Plan, Failure> plan(const Chosen &chosen) const;
    // The same of every snapshot of the library in `library.folder`, here and
    // at each destination, its newest too. Refused while it is in use, here
    // or by the person's other computers, known by the device its snapshots
    // carry; or when that can't be known.
    [[nodiscard]] std::expected<Plan, Failure> plan(const OfLibrary &library) const;

    // Forgets what `plan` says at each place, after a snapshot being taken
    // there, calling `waiting` first when it has to wait for one. What a
    // place not reached keeps is an unfinished forget there.
    [[nodiscard]] std::expected<Forgotten, Failure> forget(const Plan &plan, const std::function<void()> &waiting = {}) const;

    // The unfinished forgets: at each place not reached yet, the snapshots still to go there.
    [[nodiscard]] QList<AtPlace> unfinished() const;
    // Forgets what is still to go at each place, as the nightly run does; a
    // place still not reached stays unfinished, one no longer a destination is
    // let go, and said so.
    [[nodiscard]] std::expected<Forgotten, Failure> finish(const std::function<void()> &waiting = {}) const;

    // Every snapshot kept at the destination named `destination`, its place
    // (#437): what forgetting the destination would forget there first. All of
    // them, the newest of a library in use too, which this computer keeps.
    // Refused when it is no destination, or can't be reached.
    [[nodiscard]] std::expected<AtPlace, Failure> keptAt(const QString &destination) const;
    // Forgets them there, in the turn forget() takes.
    [[nodiscard]] std::expected<void, Failure> forgetAt(const AtPlace &at, const std::function<void()> &waiting = {}) const;

    // How a failure is worded in JSON: in English for programs and another computer, or as the window shows it.
    using Wording = std::function<QString(const Failure &)>;
    // Places as JSON, as `omabook snapshot forget --json` and `snapshot status
    // --json` print them, the hub's `snapshots-forget` answers them and the
    // window reads them: [{"place" ("here" or the destination's name), "here",
    // "snapshots" (SnapshotRestore::toJson), "reached", "error"? (why not),
    // "freed"? (bytes, roughly)}].
    [[nodiscard]] static QJsonArray toJson(const QList<AtPlace> &places, const Wording &worded = &Failure::english);
    // A plan: {"dry_run": true, "places"}; with what forgetting it did,
    // "dry_run": false, "forgotten" (the places' names) and "not_reached"
    // ([{"place", "here", "error"}]). Failures in English.
    [[nodiscard]] static QJsonObject toJson(const Plan &plan);
    [[nodiscard]] static QJsonObject toJson(const Plan &plan, const Forgotten &forgotten);

private:
    // Why `going` may not go: one of them the newest of a library in use.
    [[nodiscard]] std::optional<Failure> newestInUse(const QList<Restic::Snapshot> &kept, const QList<Restic::Snapshot> &going) const;

    SnapshotPlace m_place;
    InUse m_inUse;
};
