#pragma once

#include <QString>
#include <functional>

#include "hubai.h"
#include "hubbackups.h"
#include "hublibraries.h"
#include "hubworkchoice.h"

class HubKeeper;
class HubRequests;
class HubSchedule;
class HubWork;
class SecretStore;
class SnapshotDestinations;
class Snapshots;

// What the hub's owner's computers set of it over their sessions (#329, ADR
// 0023), beside its daemon's other requests: its AI (HubAi), its libraries
// (HubLibraries), what its background work covers (HubWorkChoices) and its
// backups (HubBackups), each a few typed requests of its own.
class HubSetup {
public:
    struct Parts {
        QString settings; // the hub's config.json
        QString state;    // its state folder
        std::reference_wrapper<HubKeeper> keeper;
        std::reference_wrapper<HubWork> work;
        std::reference_wrapper<HubSchedule> schedule;
        std::reference_wrapper<Snapshots> snapshots;
        std::reference_wrapper<SnapshotDestinations> destinations;
        std::reference_wrapper<SecretStore> secrets; // where its AI's keys go
    };

    explicit HubSetup(const Parts &parts);

    // Every request of theirs added; the nightly jobs moved to the hour its state holds.
    void addTo(HubRequests &requests);

private:
    HubAi m_ai;
    HubLibraries m_libraries;
    HubWorkChoices m_choices;
    HubBackups m_backups;
};
