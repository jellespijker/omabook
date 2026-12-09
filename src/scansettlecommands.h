#pragma once

#include <QStringList>
#include <optional>

class QCommandLineParser;

// omabook scan findings, correct, dismiss and close (#398): a scan's findings
// listed by what became of them, and what waits settled; and moved and
// second, for what waits as moved, or a second copy (#399). They are words of
// `omabook scan` (scancommands), which hands them its parser.
namespace ScanSettleCommands {

// The options these take beside those of every command.
void addOptions(QCommandLineParser &parser);
// Runs the command `words` begin with, when it is one of these: its exit code, or none.
[[nodiscard]] std::optional<int> run(const QCommandLineParser &parser, const QStringList &words);

} // namespace ScanSettleCommands
