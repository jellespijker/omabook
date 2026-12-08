#pragma once

#include <QStringList>

// `omabook catalog`: the library, or the books a search finds, written as one
// file: csv, bibtex, or a format a script plugin writes.
int runCatalogCli(const QStringList &arguments);
