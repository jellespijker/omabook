#pragma once

#include <QCommandLineParser>
#include <QStringList>

class Library;

// `omabook chronology lookup` (#321, historyops.h). `words` are those after
// "lookup"; answers the command's exit code.
int runLookup(const Library &library, const QStringList &words, const QCommandLineParser &parser);
