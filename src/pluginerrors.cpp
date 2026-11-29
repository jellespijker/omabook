// The last error of a script plugin, kept in <name>.error beside its folder
// (PluginTools, plugintools.h).

#include <QFile>

#include "plugintools.h"

QJsonObject PluginTools::lastError(const QString &pluginFolder, const QString &name) {
    QFile file(pluginFolder + "/" + name + ".error");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QString text = QString::fromUtf8(file.readAll()).trimmed();
    if (text.isEmpty())
        return {};
    // ScriptPlugins adds a line when the version before still runs.
    static const QString keptLine = "Omabook is using the last version that worked.";
    const bool kept = text.endsWith(keptLine);
    QJsonObject error = ScriptTools::located(kept ? text.chopped(keptLine.size()).trimmed() : text);
    error.insert("kept", kept);
    return error;
}

bool PluginTools::dismissError(const QString &pluginFolder, const QString &name) {
    return ScriptTools::validName(name) && QFile::remove(pluginFolder + "/" + name + ".error");
}
