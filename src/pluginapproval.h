#pragma once

#include <QString>
#include <QStringList>
#include <optional>

class Settings;

// What the person allowed each of the plugins in a plugin folder (#316). A
// plugin that asks for a permission it wasn't given stays off: a script
// plugin's are what its plugin.json lists, and "interface" besides when it has
// QML files of its own (#331); a program plugin asks for "program", being held
// to none. A script plugin with neither runs as it always did.
//
// The threat closed: a plugin written into the folder (by hand, by an agent
// with plugin_write, or by editing plugin.json of one there) giving itself
// permissions nobody saw. QML in the window can do all the window can,
// approving included, and can't be fenced in there: it reaches what the window
// reads by name, and walks from its own item to every other, the button that
// approves among them. So no QML of a plugin's is shown before the person
// allowed it its interface (#331): only a .qml file of the plugin's folder,
// outside data/, can be a panel or a view, and the window is given none of a
// plugin without that approval. A file written with plugin_write takes the
// approval away again, whatever the file. What was allowed is kept in
// config.json ("plugin_approvals", by folder and name), never in the plugin's
// own folder, so nothing a plugin may write counts. Only the plugin manager
// and `--yes` on the command line add to it; no MCP tool does. Until then the
// plugin is neither loaded nor run, and is only tried on a throwaway library
// (ScriptScratch), which starts no programs and asks no AI but does reach the
// network for a plugin asking for "http".
//
// Not covered: whoever can run a shell or write any file of the person's can
// say --yes, edit config.json, change the code of a plugin that was approved
// (which keeps what it was given) or add a mod to the window
// (~/.config/omabook/mods, which asks nothing; no tool of `omabook mcp`
// writes there or anywhere else in Omabook's own folders, ownfolders.h). A plugin allowed its
// interface can do all the window can with it: approve other plugins, and use
// the network without "http". Those with QML files that ran before #331 were
// allowed theirs unasked, whoever had written them. An update from the source
// a plugin was installed from keeps what it was given. plugin_write leaves the
// permissions plugin.json already had, so the script it writes may use them.
namespace PluginApproval {

// What a plugin with QML files asks for, besides what its plugin.json lists.
inline constexpr QLatin1StringView ownInterface{"interface"};

// What the plugin in `plugin` (its own folder) asks to be allowed.
[[nodiscard]] QStringList asked(const QString &plugin);
// The same for a script plugin whose plugin.json, as read, lists `listed`.
[[nodiscard]] QStringList asked(const QString &plugin, QStringList listed);
// Whether `file` of the plugin in `plugin`, links followed, is one that can be
// a panel or a view, and so counts as its interface.
[[nodiscard]] bool isInterfaceFile(const QString &plugin, const QString &file);

// The first look at a plugin folder allows what each plugin there asks for, so
// that those there before there was anything to approve go on working. One that
// had its first look before a plugin's interface was asked for (#331) has a
// second, once, which allows the interface to those waiting for nothing else.
// Made before anything of Omabook's writes into the folder; nothing is done
// once it was, nor while config.json can't be read.
void takeStock(Settings &settings, const QString &folder);

// Of `permissions`, those the plugin `name` of `folder` waits to be allowed.
[[nodiscard]] QStringList waiting(Settings &settings, const QString &folder, const QString &name, const QStringList &permissions);

// What a script plugin waits for, whose plugin.json, as read, lists `listed`.
[[nodiscard]] QStringList scriptWaits(Settings &settings, const QString &folder, const QString &name, const QStringList &listed);

// The person allowed these, besides what they allowed before.
void approve(Settings &settings, const QString &folder, const QString &name, const QStringList &permissions);
// The plugin's code was changed for somebody: its interface waits again (#331).
void withdrawInterface(Settings &settings, const QString &folder, const QString &name);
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
