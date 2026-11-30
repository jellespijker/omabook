#pragma once

#include <QString>
#include <QStringList>

class QCommandLineParser;

// `omabook hub observer` and `omabook hub observe` (#335, ADR 0019): the
// owner's computer adding, listing and removing the observers of a hub it is
// linked to, and, on the hub, the forced command of an observer's key
// (HubObserve).
[[nodiscard]] bool isHubObserverCommand(const QString &what);
[[nodiscard]] int runHubObserverCommand(const QString &what, const QStringList &words, const QCommandLineParser &parser);
