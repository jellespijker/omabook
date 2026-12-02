#pragma once

#include <QStringList>

// `omabook loans`: the loans of one's paper copies listed, those still out
// or all of them, as of a day; and `omabook loans lend`, a copy lent (#374).
int runLoansCli(const QStringList &arguments);
