// A plugin made from a template, or written a file at a time (ScriptTools,
// scripttools.h). One that asks for a permission waits for the person
// (PluginApproval, #316), and the answer says so.
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QSaveFile>

#include "failure.h"
#include "pluginapproval.h"
#include "scriptapi.h"
#include "scriptsession.h"
#include "scripttools.h"

namespace {

constexpr auto nameRule = "A plugin's name is its folder's: lower-case letters, digits, - and _, such as \"reading-log\".";

// Says in `answer` what the plugin waits to be allowed, if anything.
void sayWaits(const ScriptSession &session, const QString &name, QJsonObject &answer) {
    const QStringList waits =
        PluginApproval::waiting(*session.settings(), session.folder(), name, PluginApproval::asked(session.folder() + "/" + name));
    if (waits.isEmpty())
        return;
    answer.insert("waits", QJsonArray::fromStringList(waits));
    answer.insert("next", Failure(Failure::Code::PluginWaitsForApproval, {name, waits.join(", ")}).text());
}

} // namespace

QJsonObject ScriptTools::create(const Context &context, const QString &name, const QString &templateName) {
    const ScriptSession session(context);
    if (!validName(name))
        return problem(nameRule);
    if (!ScriptApi::templates().contains(templateName))
        return problem("There is no template " + templateName + "; there are: " + ScriptApi::templates().join(", ") + ".");
    const QString folder = session.folder() + "/" + name;
    if (QFileInfo::exists(folder))
        return problem("There already is a " + folder + ".");
    PluginApproval::takeStock(*session.settings(), session.folder());
    PluginApproval::forget(*session.settings(), session.folder(), name);
    if (!QDir().mkpath(folder))
        return problem("The plugin's folder can't be made: " + folder);
    QJsonArray files;
    for (const QString &file : ScriptApi::templateFiles(templateName)) {
        QFile written(folder + "/" + file);
        const QByteArray contents = QString::fromUtf8(ScriptApi::templateFile(templateName, file))
                                        .replace("{{name}}", name)
                                        .replace("{{omabook}}", ScriptApi::hostVersion())
                                        .toUtf8();
        if (!written.open(QIODevice::WriteOnly) || written.write(contents) != contents.size())
            return problem("The plugin can't be written to " + folder + ".");
        files << file;
    }
    QJsonObject answer{{"name", name},
                       {"folder", folder},
                       {"template", templateName},
                       {"files", files},
                       {"next", "Edit " + folder + "/main.js, then run: omabook plugin check " + name}};
    sayWaits(session, name, answer);
    return answer;
}

QJsonObject ScriptTools::write(const Context &context, const QString &name, const QString &file, const QString &contents) {
    const ScriptSession session(context);
    if (!validName(name))
        return problem(nameRule);
    const QString folder = session.folder() + "/" + name;
    // Before anything is written: a new plugin is not one that was there, nor
    // given what one of its name was (PluginApproval).
    PluginApproval::takeStock(*session.settings(), session.folder());
    if (!QFileInfo::exists(folder))
        PluginApproval::forget(*session.settings(), session.folder(), name);
    const QString target = QDir::cleanPath(folder + "/" + file);
    // A file of the plugin's own folder, wherever a link in it may lead.
    const QString parent = QFileInfo(target).absolutePath();
    bool inside = !file.isEmpty() && target.startsWith(folder + "/") && !QFileInfo(target).isSymLink();
    if (inside && QFileInfo::exists(parent))
        inside = (QFileInfo(parent).canonicalFilePath() + "/").startsWith(QFileInfo(folder).canonicalFilePath() + "/");
    if (!inside)
        return problem("\"" + file + "\" is not a file inside the plugin's folder.");
    // Code written for somebody, perhaps an agent: the plugin's interface,
    // which could approve anything, waits for the person again (#331).
    PluginApproval::withdrawInterface(*session.settings(), session.folder(), name);
    QSaveFile written(target);
    written.setDirectWriteFallback(false);
    const QByteArray bytes = contents.toUtf8();
    if (!QDir().mkpath(QFileInfo(target).absolutePath()) || !written.open(QIODevice::WriteOnly) || written.write(bytes) != bytes.size()
        || !written.commit())
        return problem("The file can't be written: " + target);
    QJsonObject answer{{"name", name}, {"file", target}};
    // Half a plugin (a script and no plugin.json yet) is not yet wrong.
    const ScriptManifest manifest = ScriptManifest::read(folder);
    if (QFileInfo::exists(folder + "/plugin.json") && (!manifest.problem.isEmpty() || manifest.isScript()))
        answer.insert("check", check(context, name));
    else
        answer.insert("next", R"(Write plugin.json too, naming the script: {"name": "...", "script": "main.js", "permissions": []})");
    sayWaits(session, name, answer);
    return answer;
}
