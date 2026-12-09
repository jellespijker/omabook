#pragma once

#include <QString>
#include <QStringList>

class QCommandLineParser;

// `omabook hub stores [<host>]` (#439, ADR 0023): the stores a keeping hub
// holds for the person's computers (HubStore), each with its size and when it
// was last written; with `--remove <computer>/<name>`, what removing that one
// whole would take away, and with `--yes` too, removed. Asked from a linked
// computer, over its session with the hub.
[[nodiscard]] bool isHubStoreCommand(const QString &what);
[[nodiscard]] int runHubStoreCommand(const QStringList &words, const QCommandLineParser &parser);
