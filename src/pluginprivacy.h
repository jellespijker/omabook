#pragma once

#include <QList>
#include <QString>
#include <expected>

#include "failure.h"
#include "privatebooks.h"

class Library;

// What the plugins in a folder say of the books they keep private (#127),
// in their plugin.json:
//
//   {"name": "Notebooks", ..., "private": ["omanotebook"]}
//
// each the extension of a format of the plugin's own, read whether the
// plugin is switched on or not, and said once in the library's change log
// (PrivateBooks::declare), where it stays after the plugin is removed.
namespace PluginPrivacy {

// Says in the library each kind the plugins in `folder` keep private that
// wasn't said yet. How many were news; or, logged too, why one of them may not
// be known there: the folder or a plugin's manifest can't be read or says it
// wrongly, a name no kind can be kept by, a library that didn't take it. All
// that could be said is said either way. A sync gives nothing while this
// fails (HubRemote, #335), as those books would go as any other.
std::expected<qsizetype, Failure> record(const Library &library, const QString &folder);

} // namespace PluginPrivacy
