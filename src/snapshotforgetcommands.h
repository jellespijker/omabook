#pragma once

#include <QStringList>

#include "snapshotforgetting.h"

// `omabook snapshot forget <id…>` (#434, ADR 0023): the snapshots the person
// chooses, shown first as what would go at each place, and forgotten only
// with --yes. runSnapshotCli hands it here.
int runSnapshotForgetCli(const QStringList &arguments);

// Prints a dry run as `omabook snapshot forget` does: each place, and the
// snapshots that would go there (#437).
void printForgetPlan(const SnapshotForgetting::Plan &plan);
