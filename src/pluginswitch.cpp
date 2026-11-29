// A script plugin switched on or off (ScriptTools::enable, scripttools.h), as
// `omabook plugin enable` and the MCP tool do it.
#include <QFileInfo>
#include <QJsonArray>

#include "failure.h"
#include "pluginapproval.h"
#include "scriptsession.h"
#include "scripttools.h"
#include "settings.h"

QJsonObject ScriptTools::enable(const Context &context, const QString &name, bool enabled, Approval approval) {
    const ScriptSession session(context);
    const ScriptManifest manifest = ScriptManifest::read(session.folder() + "/" + name);
    const QStringList asked = PluginApproval::asked(manifest.folder);
    // A program plugin is switched here too, so that it can be approved.
    if (!validName(name) || !QFileInfo(manifest.folder).isDir() || (!manifest.isScript() && asked.isEmpty()))
        return {{"error", "There is no script plugin " + name + " in " + session.folder() + "."}};
    // One that can't load is not said to be on (#289).
    if (const auto why = enabled ? manifest.whyNotLoaded() : std::nullopt)
        return {{"error", Failure(Failure::Code::PluginNotSwitchedOn, {name, *why}).text()}};
    const QStringList waits =
        enabled ? PluginApproval::waiting(*session.settings(), session.folder(), name, asked) : QStringList();
    if (!waits.isEmpty() && approval == Approval::NotGiven)
        return {{"error", Failure(Failure::Code::PluginWaitsForApproval, {name, waits.join(", ")}).text()},
                {"waits", QJsonArray::fromStringList(waits)}};
    PluginApproval::approve(*session.settings(), session.folder(), name, waits);
    session.settings()->setPluginEnabled("folder:" + name, enabled);
    QJsonObject answer{{"name", name}, {"id", "folder:" + name}, {"enabled", enabled}};
    if (!waits.isEmpty())
        answer.insert("approved", QJsonArray::fromStringList(waits));
    return answer;
}
