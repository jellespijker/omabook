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

// Whether `given` is an observer's key's command, `omabook hub observe ...`.
// It is run alone, before anything the program otherwise starts with: nothing
// is written or said but the report or its refusal.
[[nodiscard]] bool isHubObserveAlone(const QStringList &given);
[[nodiscard]] int runHubObserveAlone(int &argc, char **argv, const QStringList &given);

// What forgetting a computer says of the observers it added, which stay; empty
// when it added none. `host` is empty on the hub itself.
[[nodiscard]] QString observersLeftNote(const QStringList &fingerprints, const QString &host);
