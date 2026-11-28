#pragma once

#include <QString>
#include <QStringList>

// `omabook graph style` (#176): the style profile of a book or an author,
// measured here, and described by the model for quick work on request. The
// arguments are the whole command's, "graph" and "style" among them.
int runStyleCli(const QStringList &arguments);
