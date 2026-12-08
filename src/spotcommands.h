#pragma once

#include <QStringList>

// `omabook spots`: the spots paper copies stand in, listed by their paths,
// and `omabook spots add`, one added (#396).
int runSpotsCli(const QStringList &arguments);
