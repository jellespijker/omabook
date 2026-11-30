#pragma once

#include <QString>
#include <expected>

// Where a tool of `omabook mcp` may write at a place the agent chooses (#346):
// a new file, or into a folder, in the person's home folder or the system's
// temporary folder, never a hidden file or folder (a name that starts with a
// dot, where autostart entries, systemd units and shell start files are, and
// where a keeper of dotfiles linked those to) and never Omabook's own folders
// (ownfolders.h). The command line a person types is not held to this.
namespace AgentPlaces {

// Whether `place`, the tool's argument `argument`, may be written: judged as it
// is written and as the system would follow it, links and ".." included. Else
// why not, in words for the agent that say what is allowed.
[[nodiscard]] std::expected<void, QString> admit(const QString &argument, const QString &place);

// The same for a folder on another computer, which may be this one, where a
// library is to be started: nothing there can be followed, so it is named from
// the home folder there, or lies in /tmp.
[[nodiscard]] std::expected<void, QString> admitThere(const QString &argument, const QString &folder);

} // namespace AgentPlaces
