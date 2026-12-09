#pragma once

#include <QStringList>

// `omabook spots`: the spots paper copies stand in, listed by their paths;
// `omabook spots add`, one added (#396); and `spots rename|move|remove`, one
// renamed, moved with all in it, or removed, what stood in it going to the
// spot above (#397).
int runSpotsCli(const QStringList &arguments);
