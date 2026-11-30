#pragma once

#include <QString>
#include <filesystem>
#include <optional>

// The folders that are Omabook's own: its config (with the views in ui/ and
// the panels in mods/, which the window runs without asking, the plugins and
// config.json, which holds what they were allowed), its data (where a Calibre
// bridge of the person's own is looked for first), its cache (where the
// replaced views are put together and loaded from) and its state.
//
// The threat closed (#338): a tool of `omabook mcp` writing a file where it is
// told, told one of these, and so making code that runs with nobody's
// approval. Whatever such a tool writes at a place of the agent's choosing
// stays out of them (Mcp::destination), and out of much more (agentplaces.h).
// Whoever can run a shell or write the person's files some other way is not
// held by this (pluginapproval.h).
namespace OwnFolders {

// Whether writing at `place` would write in one of them: the folder itself or
// below it, as the system would follow the path (relative to the current
// folder, links and ".." in the order they come, what doesn't exist yet
// included), and where a link of the person's own leads out of the config
// folder. True too for a path that can't be followed.
[[nodiscard]] bool holds(const QString &place);

// Where a path leads as the system would follow it: every link followed where
// it stands, so that ".." after one goes up from where it leads. Nothing for a
// loop of links.
[[nodiscard]] std::optional<std::filesystem::path> followed(const std::filesystem::path &given);
// Whether `where`, followed, is `folder` or below it. The same folder by
// another name (a file system that doesn't tell cases apart) counts.
[[nodiscard]] bool within(std::filesystem::path where, const std::filesystem::path &folder);

} // namespace OwnFolders
