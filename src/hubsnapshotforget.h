#pragma once

#include "hubrequests.h"
#include "snapshots.h"

// Forgetting the hub's own snapshots (#438, ADR 0023), asked by the owner's
// computers over the session and carried out by the hub's daemon, its one
// writer (ADR 0013), through SnapshotForgetting:
//
//   {"request": "snapshots-forget", "snapshots": [<id, a short one will do>, ...], "dry_run": true}
//     → {"dry_run": true, "places": [{"place": "here" | <destination>, "snapshots": [...], "reached": bool, "error"?}]}
//   the same with "dry_run": false
//     → the same with "dry_run": false, "forgotten": [<place>, ...], "not_reached": [{"place", "error"}]
//
// Without "dry_run" it is a dry run: nothing goes unless the request says so.
// The libraries the hub keeps are in use: the newest snapshot of each stays.
namespace HubSnapshotForget {

// Adds `snapshots-forget` to `requests`; `snapshots` outlives them.
void addTo(HubRequests &requests, const Snapshots &snapshots);

// The forgets not done everywhere yet, done where they are reached now, as
// the hub's nightly run does after its snapshots; one still not reached stays
// to do, said in the hub's log.
void finish(const SnapshotPlace &place);

} // namespace HubSnapshotForget
