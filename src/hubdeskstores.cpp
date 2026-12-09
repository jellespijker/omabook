// The window's side of the snapshots a keeping hub holds for the person's
// computers (#439, ADR 0025): HubDesk's part for removing one store whole from
// the Hubs panel's page of the hub's computers, asked over the hub's session.

#include "hubdesk.h"
#include "hubstanding.h"
#include "hubstore.h"

using namespace Qt::StringLiterals;

void HubDesk::removeStore(const QString &host, const QString &store) {
    const auto named = HubStore::Named::parse(store);
    if (!named)
        return;
    work(u"store"_s, host, [hubs = m_hubs.get(), host, store = *named] {
        const auto removed = hubs->ask(host, {{"request", "store-remove"}, {"computer", store.computer}, {"name", store.name}});
        Outcome outcome{.said = removed ? tr("The snapshots the hub at %1 kept as %2 are removed.").arg(host, store.shown())
                                        : removed.error().text(),
                        .failed = !removed,
                        .states = {{host, HubStanding::of(*hubs, host)}},
                        .synced = {},
                        .unpaired = {},
                        .automatic = {},
                        .byHand = {}};
        return outcome;
    });
}
