#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <cstdio>
#include <optional>

#include "scripttools.h"

class QCommandLineParser;

// What `omabook plugin` prints, and its actions that try a plugin out: check,
// run and test (the rest are in scripttools.cpp).
namespace ScriptCli {

void print(FILE *stream, const QString &text);
// A value as a person reads it: text as it is, a list or an object as JSON.
[[nodiscard]] QString pretty(const QJsonValue &value);
// The answer printed, as JSON when asked, else `text` and why it failed; the
// command's exit code.
int finish(const QJsonObject &answer, const QString &text, bool json);

// The exit code of check, run or test; none when the parsed command line asks
// for another action.
[[nodiscard]] std::optional<int> tryOut(const QCommandLineParser &parser, const ScriptTools::Context &context);

} // namespace ScriptCli
