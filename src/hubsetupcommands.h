#pragma once

#include <QCommandLineParser>
#include <QString>
#include <QStringList>
#include <functional>

#include "hubclient.h"

// `omabook hub libraries|work|backups ... [<host>]` (#329, ADR 0023): a hub's
// libraries, what its background work covers and its backups, shown and set,
// of this hub or of the one at <host> through this computer's key.

void addHubSetupOptions(QCommandLineParser &parser);
[[nodiscard]] bool isHubSetupCommand(const QString &what);
// `words` are those after `what`; `ask` asks the hub at a host, or this one for an empty host.
[[nodiscard]] int runHubSetupCommand(const QString &what, QStringList words, const QCommandLineParser &parser,
                                     const std::function<HubClient::Ask(const QString &host)> &ask);
// What the hub's background work covers, as "work" says it (HubWorkChoice::toJson): a line, or none when it covers all of it.
[[nodiscard]] QString workChoiceLine(const QJsonObject &choice);
