#pragma once

#include <QStringList>

// `omabook ai behind` and `omabook ai update` (#318): which books are behind
// the AI features, what bringing them up to date would send, and doing it once
// the person says yes. The ai_update_estimate and ai_update tools are these.
int runAiUpdateCli(const QStringList &arguments);
