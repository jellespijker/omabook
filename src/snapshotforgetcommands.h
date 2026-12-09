#pragma once

#include <QJsonArray>
#include <QStringList>

// `omabook snapshot forget <id…>` (#434, ADR 0025): the snapshots the person
// chooses, shown first as what would go at each place, and forgotten only
// with --yes; with --hub, the hub's own, asked of it over this computer's
// session (#438). runSnapshotForgetCli hands it here.
int runSnapshotForgetCli(const QStringList &arguments);

// Prints places as `omabook snapshot forget` shows a dry run (#437): each,
// roughly the room forgetting gives back there, and the snapshots that would
// go; from their JSON (SnapshotForgetting::toJson), so what a hub answers is
// printed as this computer's own.
void printForgetPlan(const QJsonArray &places);
// The forgets not done everywhere yet (#435), from the same JSON, as `snapshot
// status` and `hub status` say them: what is still kept at each place.
void printUnfinishedForgets(const QJsonArray &unfinished);
