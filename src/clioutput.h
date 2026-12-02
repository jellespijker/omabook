#pragma once

#include <QJsonValue>
#include <QString>
#include <cstdio>

#include "failure.h"

// How the command line says its answers and why it failed.
namespace CliOutput {

// A line, flushed at once.
void print(FILE *stream, const QString &text);
// Says why on standard error; the exit code of a command that failed.
int fail(const QString &why);
void printJson(const QJsonValue &value);
// Says why a command was refused (`hint`, how to put it right, after the
// failure's sentence) on standard error and, with `json`, also as
// {"error": that, "code": the failure's code's name} on standard output, so a
// script tells one refusal from another without reading English (#375); the
// exit code of a command that failed.
int refuse(const Failure &failure, bool json, const QString &hint = {});
// A line from standard input that nobody should see typed: a terminal stops
// echoing for it.
[[nodiscard]] QString readSecretLine();

} // namespace CliOutput
