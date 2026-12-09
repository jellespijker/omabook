#pragma once

#include <QStringList>

// `omabook snapshot forget <id…>` (#434, ADR 0023): the snapshots the person
// chooses, shown first as what would go at each place, and forgotten only
// with --yes. runSnapshotCli hands it here.
int runSnapshotForgetCli(const QStringList &arguments);
