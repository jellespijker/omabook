#pragma once

#include <QStringList>

// `omabook graph lookup` (#442): the things a reference work found several
// pages of, waiting for the person's word, and that word. The arguments are
// the whole command's, "graph" and "lookup" among them.
int runReferenceCli(const QStringList &arguments);
