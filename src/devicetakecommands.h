#pragma once

#include <QStringList>

// `omabook device take <folder>`: takes back from the e-reader mounted there
// the highlights, notes, bookmarks and places made on it, and says what was
// and wasn't taken (#422).
int runDeviceCli(const QStringList &arguments);
