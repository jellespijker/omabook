#pragma once

#include <QCommandLineParser>
#include <QString>
#include <QStringList>
#include <functional>

#include "hubaiclient.h"

// `omabook hub ai [set|test] [<host>]` (#329): the hub's AI shown, changed and
// tested, of this hub or of the one at <host> through this computer's key.

// The options these take, added to `omabook hub`'s parser.
void addHubAiOptions(QCommandLineParser &parser);
// `words` are those after "ai"; `ask` asks the hub at a host, or this one for an empty host.
[[nodiscard]] int runHubAiCommand(QStringList words, const QCommandLineParser &parser,
                                  const std::function<HubAiClient::Ask(const QString &host)> &ask);
