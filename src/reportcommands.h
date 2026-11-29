#pragma once

#include <QStringList>

// The `reports` command (#16, #18): whether crash reports are sent, turning
// them on and off, the last report as it was sent, and a new install id.
int runReportsCli(const QStringList &arguments);
