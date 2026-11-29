// The entries plugins put on the shelf (omabook.ui.launcher), as ScriptPlugins
// (scriptplugins.h) shows, opens and takes away.

#include <QUrl>

#include "scriptplugin.h"
#include "scriptplugins.h"

qint64 ScriptPlugins::launcherNumber(const QString &plugin, const QString &id) {
    const QString key = plugin + ":" + id;
    if (!m_launcherNumbers.contains(key))
        m_launcherNumbers.insert(key, -1 - static_cast<qint64>(m_launcherNumbers.size()));
    return m_launcherNumbers.value(key);
}

QVariantList ScriptPlugins::launchers() {
    QVariantList list;
    for (const auto &[id, plugin] : m_plugins) {
        for (const ScriptPlugin::Launcher &launcher : plugin->launchers()) {
            list << QVariantMap{{"bookId", launcherNumber(id, launcher.id)},
                                {"plugin", id},
                                {"pluginName", plugin->manifest().name},
                                {"launcher", launcher.id},
                                {"title", launcher.title},
                                {"authors", launcher.author},
                                {"description", launcher.description},
                                {"cover", launcher.cover.isEmpty() ? QUrl() : QUrl::fromLocalFile(launcher.cover)}};
        }
    }
    return list;
}

QVariantMap ScriptPlugins::launcher(qint64 number) {
    for (const QVariant &one : launchers())
        if (one.toMap().value("bookId").toLongLong() == number)
            return one.toMap();
    return {};
}

bool ScriptPlugins::launch(qint64 number) {
    const QVariantMap found = launcher(number);
    ScriptPlugin *owner = found.isEmpty() ? nullptr : plugin(found.value("plugin").toString());
    if (!owner)
        return false;
    // What goes wrong in it is the plugin's, said as a command's would be.
    owner->launch(found.value("launcher").toString());
    return true;
}

bool ScriptPlugins::removeLauncher(qint64 number) {
    const QVariantMap found = launcher(number);
    ScriptPlugin *owner = found.isEmpty() ? nullptr : plugin(found.value("plugin").toString());
    if (!owner)
        return false;
    owner->dropLauncher(found.value("launcher").toString());
    return true;
}
