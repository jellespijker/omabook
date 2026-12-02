#pragma once

#include <QStringList>

// `omabook isbn <isbn>`: a book looked up by its bare ISBN and added on paper.
int runIsbnCli(const QStringList &arguments);
