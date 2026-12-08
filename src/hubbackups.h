#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <expected>
#include <functional>

#include "failure.h"
#include "hubchanges.h"
#include "hubrequests.h"

class HubSchedule;
class SnapshotDestinations;
class Snapshots;

// The hub's backups as its owner's computers see and set them (#329, ADR
// 0023): its snapshots, their destinations and the time of night they are
// taken. Each change is recorded with the computer that asked for it
// (backup-changes.json in the hub's state) before it is made.
//   {"request": "backups"}: {"set_up", "repository", "hour" (of the nightly snapshot), "jobs": {name: {"ran",
//    "done", "said", "due"}}, "destinations": [SnapshotDestinations::json], "backed_up", "disks", "changes"};
//   {"request": "backup-setup"}: the snapshots set up in the hub's state (repository/), answered with "recovery_key",
//    this once: the hub keeps it as their password, and logs and records none of it;
//   {"request": "destination-add", "name", "location", "credentials": {NAME: value}}: a destination, answered
//    with its "recovery_key" the same way. On the hub's own disks only a folder in disks(); away from home
//    only what restic reaches over the network (sftp:, rest:, s3:, b2:, azure:, rclone:) or another hub
//    (hub:), and only the credentials those take;
//   {"request": "destination-remove", "name"};
//   {"request": "backup-hour", "hour"}: the nightly snapshot at that hour from now on, the copies an hour on;
//   {"request": "backup-snapshots", "library"}: its snapshots, oldest first;
//   {"request": "backup-diff", "library", "from", "to"?}: what changed since one of them, as "snapshot-diff";
//   {"request": "backup-restore", "library", "snapshot", "book", "parts", "confirmed": true}: one book put back,
//    as "snapshot-restore" does, once the person said yes to what snapshot-diff showed.
class HubBackups {
public:
    struct Parts {
        QString state;
        std::reference_wrapper<Snapshots> snapshots;
        std::reference_wrapper<SnapshotDestinations> destinations;
        std::reference_wrapper<const HubSchedule> schedule;
        std::function<void(int hour)> retime; // the nightly jobs at that hour from now on
        HubRequests::Answer restore;          // snapshot-restore's
        HubRequests::Answer listed;           // the snapshots of a library
        HubRequests::Answer diffed;           // snapshot-diff's
    };

    explicit HubBackups(Parts parts);

    // The folder of the hub's second disk, where a destination on its own disks
    // goes: $OMABOOK_HUB_DESTINATIONS, else /destinations (as its container has it).
    [[nodiscard]] static QString disks();
    // The credentials a destination may be given from a computer: those restic's backends read, none naming a file or a program.
    [[nodiscard]] static const QStringList &credentialNames();
    // The hour of the nightly snapshot the hub's state holds, else SnapshotRetention::nightHour.
    [[nodiscard]] static int hourIn(const QString &state);

    [[nodiscard]] QJsonObject status() const;
    [[nodiscard]] std::expected<QJsonObject, Failure> setUp(const QJsonObject &asked);
    [[nodiscard]] std::expected<QJsonObject, Failure> addDestination(const QJsonObject &asked);
    [[nodiscard]] std::expected<QJsonObject, Failure> removeDestination(const QJsonObject &asked);
    [[nodiscard]] std::expected<QJsonObject, Failure> setHour(const QJsonObject &asked);
    [[nodiscard]] std::expected<QJsonObject, Failure> restore(const QJsonObject &asked, HubKeeper &keeper);
    void addTo(HubRequests &requests);

private:
    [[nodiscard]] std::expected<void, Failure> record(const QJsonObject &asked, const QJsonObject &change) const;

    Parts m_parts;
    HubChanges m_changes;
};
