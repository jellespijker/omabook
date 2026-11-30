#pragma once

#include <QString>

// The folders that are Omabook's own: its config (with the views in ui/ and
// the panels in mods/, which the window runs without asking, the plugins and
// config.json, which holds what they were allowed), its data (where a Calibre
// bridge of the person's own is looked for first), its cache (where the
// replaced views are put together and loaded from) and its state.
//
// The threat closed (#338): a tool of `omabook mcp` writing a file where it is
// told, told one of these, and so making code that runs with nobody's
// approval. Whatever such a tool writes at a place of the agent's choosing
// stays out of them (Mcp::destination). Whoever can run a shell or write the
// person's files some other way is not held by this (pluginapproval.h).
namespace OwnFolders {

// Whether writing at `place` would write in one of them: the folder itself or
// below it, as the system would follow the path (relative to the current
// folder, links and ".." in the order they come, what doesn't exist yet
// included), and where a link of the person's own leads out of the config
// folder. True too for a path that can't be followed.
[[nodiscard]] bool holds(const QString &place);

} // namespace OwnFolders
