#include "hubsnapshots.h"

#include <QDateTime>
#include <QFileInfo>
#include <QJsonArray>
#include <QStringList>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "hubsnapshotforget.h"
#include "library.h"
#include "log.h"
#include "snapshotrestore.h"

namespace {

using namespace Qt::StringLiterals;

[[nodiscard]] QString libraryAsked(const QJsonObject &asked) { return asked.value("library"_L1).toString(); }

[[nodiscard]] HubRequests::Answer listed(const Snapshots &snapshots) {
    return [&snapshots](const QJsonObject &asked, HubKeeper &keeper) {
        return keeper.write(libraryAsked(asked), HubKeeper::Moment::None,
                            [&snapshots](Library &library) -> std::expected<QJsonObject, Failure> {
                                const auto found = snapshots.list(library);
                                if (!found)
                                    return std::unexpected(found.error());
                                QJsonArray array;
                                for (const Restic::Snapshot &snapshot : *found)
                                    array.append(SnapshotRestore::toJson(snapshot));
                                return QJsonObject{{u"snapshots"_s, array}};
                            });
    };
}

[[nodiscard]] HubRequests::Answer diffed(const Snapshots &snapshots) {
    return [&snapshots](const QJsonObject &asked, HubKeeper &keeper) {
        const QString from = asked.value("from"_L1).toString();
        const QString to = asked.value("to"_L1).toString();
        return keeper.write(libraryAsked(asked), HubKeeper::Moment::None,
                            [&snapshots, &from, &to](Library &library) -> std::expected<QJsonObject, Failure> {
                                return SnapshotRestore::compare(snapshots, library, from, to).transform(&SnapshotRestore::Compared::toJson);
                            });
    };
}

[[nodiscard]] HubRequests::Answer restored(const Snapshots &snapshots) {
    return [&snapshots](const QJsonObject &asked, HubKeeper &keeper) -> std::expected<QJsonObject, Failure> {
        const QJsonArray parts = asked.value("parts"_L1).toArray();
        const BookRestore::Parts asking{.details = parts.contains(u"details"_s), .annotations = parts.contains(u"annotations"_s)};
        if (!asking.details && !asking.annotations)
            return std::unexpected(Failure(Failure::Code::RestoreNothingAsked));
        const QString id = asked.value("snapshot"_L1).toString();
        const QString book = asked.value("book"_L1).toString();
        // In the keeper's lock, after its moment snapshot (before()).
        return keeper.write(libraryAsked(asked), HubKeeper::Moment::Restore,
                            [&snapshots, &id, &book, asking](Library &library) -> std::expected<QJsonObject, Failure> {
                                const auto snapshot = SnapshotRestore::find(snapshots, library, id);
                                if (!snapshot)
                                    return std::unexpected(snapshot.error());
                                const auto copy = SnapshotRestore::Copy::open(snapshots, *snapshot);
                                if (!copy)
                                    return std::unexpected(copy.error());
                                return SnapshotRestore::book(snapshots, library, *copy, book, asking, false)
                                    .transform(&SnapshotRestore::BookRestored::toJson);
                            });
    };
}

} // namespace

HubRequests::Answer HubSnapshots::listing(const Snapshots &snapshots) { return listed(snapshots); }

HubRequests::Answer HubSnapshots::restoring(const Snapshots &snapshots) { return restored(snapshots); }

HubRequests::Answer HubSnapshots::diffing(const Snapshots &snapshots) { return diffed(snapshots); }

void HubSnapshots::answer(HubRequests &requests, const Snapshots &snapshots, const SnapshotHealth &health) {
    requests.add(u"snapshots"_s, [list = listed(snapshots), stand = status(health)](const QJsonObject &asked, HubKeeper &keeper) {
        return asked.contains("library"_L1) ? list(asked, keeper) : stand(asked, keeper);
    });
    requests.add(u"snapshot-diff"_s, diffed(snapshots));
    requests.add(u"snapshot-restore"_s, restored(snapshots));
}

namespace {

// The libraries the hub keeps, by their snapshots' tag and their name.
[[nodiscard]] QList<std::pair<QString, QString>> librariesOf(HubKeeper &keeper) {
    QList<std::pair<QString, QString>> libraries;
    std::ignore = keeper.whole([&libraries](std::span<Library *const> kept) -> std::expected<void, Failure> {
        for (const Library *library : kept)
            libraries.append({Snapshots::libraryTag(*library), QFileInfo(library->root()).fileName()});
        return {};
    });
    return libraries;
}

// Each warning new, or standing a week since told, in the journal.
void tell(const SnapshotHealth &health, HubKeeper &keeper, const QDateTime &now) {
    for (const auto &warning : health.toTell(health.warnings(librariesOf(keeper), now), now))
        qCWarning(lcHub).noquote() << "Snapshots:" << warning.why.english();
}

} // namespace

SnapshotReason HubSnapshots::reasonOf(HubKeeper::Moment moment) {
    switch (moment) {
    case HubKeeper::Moment::Sync:
        return SnapshotReason::Sync;
    case HubKeeper::Moment::Import:
        return SnapshotReason::Import;
    case HubKeeper::Moment::Tidy:
        return SnapshotReason::Tidy;
    case HubKeeper::Moment::Merge:
        return SnapshotReason::Merge;
    case HubKeeper::Moment::Restore:
        return SnapshotReason::Restore;
    case HubKeeper::Moment::Upgrade:
        return SnapshotReason::Upgrade;
    case HubKeeper::Moment::Bulk:
        return SnapshotReason::BulkChange;
    case HubKeeper::Moment::None:
    case HubKeeper::Moment::Asked:
        break;
    }
    return SnapshotReason::Asked;
}

HubKeeper::Before HubSnapshots::before(const Snapshots &snapshots) {
    return [&snapshots](Library &library, HubKeeper::Moment moment) -> std::expected<void, Failure> {
        if (moment == HubKeeper::Moment::None)
            return {};
        const auto taken = snapshots.before(library, reasonOf(moment));
        if (!taken)
            return std::unexpected(taken.error());
        return {};
    };
}

HubSchedule::Job HubSnapshots::nightly(const Snapshots &snapshots) {
    return [&snapshots](HubKeeper &keeper) -> std::expected<void, Failure> {
        if (!snapshots.chosen()) {
            qCInfo(lcLibrary) << "No nightly snapshot: snapshots aren't set up on this hub (omabook snapshot setup --hub).";
            return {};
        }
        std::vector<Snapshots::Staged> staged;
        if (const auto copied = keeper.whole([&snapshots, &staged](std::span<Library *const> libraries) -> std::expected<void, Failure> {
                for (const Library *library : libraries) {
                    auto one = snapshots.stage(*library);
                    if (!one)
                        return std::unexpected(one.error());
                    staged.push_back(std::move(*one));
                }
                return {};
            });
            !copied)
            return std::unexpected(copied.error());
        for (const Snapshots::Staged &one : staged)
            if (const auto taken = snapshots.keep(one, SnapshotReason::Nightly); !taken)
                return std::unexpected(taken.error());
        // Every library the repository holds, those no longer on the hub too (#430).
        if (const auto thinned = snapshots.thinAll(QDateTime::currentDateTime()); !thinned)
            return std::unexpected(thinned.error());
        // Then the forgets the owner asked that a destination not reached still keeps (#438).
        HubSnapshotForget::finish(snapshots.place());
        return {};
    };
}

HubSchedule::Job HubSnapshots::destinations(const SnapshotDestinations &destinations) {
    return [&destinations](HubKeeper & /*keeper*/) -> std::expected<void, Failure> {
        const SnapshotDestinations::Round round = destinations.copyAll(QDateTime::currentDateTime());
        if (round.failed.isEmpty())
            return {};
        QStringList names;
        for (const auto &[name, failure] : round.failed)
            names << name;
        return std::unexpected(Failure(Failure::Code::DestinationsNotCopied, {names.join(u", ")}));
    };
}

HubSchedule::Job HubSnapshots::noted(const SnapshotHealth &health, HubSchedule::Job job) {
    return [&health, job = std::move(job)](HubKeeper &keeper) -> std::expected<void, Failure> {
        const auto done = job(keeper);
        if (!health.chosen())
            return done;
        const QDateTime now = QDateTime::currentDateTime();
        health.noteSnapshot(done, now);
        health.look(now);
        tell(health, keeper, now);
        return done;
    };
}

HubSchedule::Job HubSnapshots::looked(const SnapshotHealth &health, HubSchedule::Job job) {
    return [&health, job = std::move(job)](HubKeeper &keeper) -> std::expected<void, Failure> {
        const auto done = job(keeper);
        if (health.chosen()) {
            const QDateTime now = QDateTime::currentDateTime();
            health.look(now);
            tell(health, keeper, now);
        }
        return done;
    };
}

HubSchedule::Job HubSnapshots::check(const SnapshotHealth &health, SnapshotHealth::Depth depth) {
    return [&health, depth](HubKeeper &keeper) -> std::expected<void, Failure> {
        if (!health.chosen())
            return {};
        const QDateTime now = QDateTime::currentDateTime();
        health.check(depth, now);
        health.look(now);
        tell(health, keeper, now);
        return {};
    };
}

HubSchedule::Job HubSnapshots::warn(const SnapshotHealth &health) {
    return [&health](HubKeeper &keeper) -> std::expected<void, Failure> {
        if (health.chosen())
            tell(health, keeper, QDateTime::currentDateTime());
        return {};
    };
}

HubRequests::Answer HubSnapshots::status(const SnapshotHealth &health) {
    return [&health]([[maybe_unused]] const QJsonObject &asked, HubKeeper &keeper) -> std::expected<QJsonObject, Failure> {
        return health.json(health.standing(librariesOf(keeper), QDateTime::currentDateTime()));
    };
}
