#pragma once

#include <QString>
#include <QStringList>
#include <optional>

class Settings;

// What the person allowed each of the plugins in a plugin folder (#316). A
// plugin that asks for a permission it wasn't given stays off: a script
// plugin's are what its plugin.json lists, and a program plugin asks for
// "program", being held to none. One that asks for nothing runs as it always
// did.
//
// The threat closed: a plugin written into the folder (by hand, by an agent
// with plugin_write, or by editing plugin.json of one there) giving itself
// permissions nobody saw. What was allowed is kept in config.json
// ("plugin_approvals", by folder and name), never in the plugin's own folder,
// so nothing a plugin may write counts. Only the plugin manager and
// `--yes` on the command line add to it; no MCP tool does. Until then the
// plugin is neither loaded nor run, and is only tried on a throwaway library
// (ScriptScratch), which starts no programs and asks no AI but does reach the
// network for a plugin asking for "http".
//
// Not covered: whoever can run a shell or write any file of the person's can
// say --yes or edit config.json; the code of a plugin that was approved can be
// changed (plugin_write included) and keeps what it was given; and a QML file
// of any plugin that runs, asking for nothing too, runs in the window with all
// the window can do, approving included.
namespace PluginApproval {

// What the plugin.json in `plugin` (its own folder) asks to be allowed.
[[nodiscard]] QStringList asked(const QString &plugin);

// The first look at a plugin folder allows what each plugin there asks for, so
// that those there before there was anything to approve go on working. Made
// before anything of Omabook's writes into the folder; nothing is done once
// it was, nor while config.json can't be read.
void takeStock(Settings &settings, const QString &folder);

// Of `permissions`, those the plugin `name` of `folder` waits to be allowed.
[[nodiscard]] QStringList waiting(Settings &settings, const QString &folder, const QString &name, const QStringList &permissions);

// The person allowed these, besides what they allowed before.
void approve(Settings &settings, const QString &folder, const QString &name, const QStringList &permissions);
// Nothing is allowed any more: the plugin is gone, or another took its name.
void forget(Settings &settings, const QString &folder, const QString &name);

// A package being put in the folder: under which name, and the one it was
// installed as before; what it asks for, and what of that the person was shown
// and said yes to, when anybody was asked.
struct Package {
    QString name, formerly;
    QStringList asked;
    std::optional<QStringList> approved;
    bool update = false; // of the plugin there, from where it came from
};
// What is allowed once it is there, and what it then waits for. Another
// package under a name gets nothing of what the one before was allowed; an
// update keeps that, and gets no more unless the person said so.
[[nodiscard]] QStringList installed(Settings &settings, const QString &folder, const Package &package);

} // namespace PluginApproval
