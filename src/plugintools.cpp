#include "plugintools.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>
#include <array>
#include <climits>
#include <expected>
#include <memory>
#include <optional>

#include "calibreplugin.h"
#include "log.h"
#include "mcp.h"
#include "pluginapproval.h"
#include "pluginmarks.h"
#include "pluginpackage.h"
#include "plugins.h"
#include "pluginsources.h"
#include "scriptapi.h"
#include "scriptplugins.h"
#include "settings.h"

namespace {

QJsonObject problem(const QString &why) { return {{"error", why}}; }

// The plugin folder and the settings of a call: the caller's when it brought
// them, the user's otherwise.
struct Where {
    QString folder;
    Settings *settings = nullptr;
    std::unique_ptr<Settings> own;

    explicit Where(const PluginTools::Context &context) : folder(context.folder), settings(context.settings) {
        if (!settings) {
            own = std::make_unique<Settings>();
            settings = own.get();
        }
        if (folder.isEmpty())
            folder = ScriptPlugins::defaultFolder();
    }
};

constexpr auto calibreOff = "The Calibre plugin is switched off.";

using PluginPackage::copyFolder;
using PluginPackage::landsInside;
using PluginPackage::Staged;
using PluginPackage::Tally;

// What a script looks to add, from reading it: the calls that register
// something, in the order the manager lists them. It is not run.
QStringList looksToAdd(const QString &root) {
    // What is added, and the call that adds it.
    static constexpr std::array<std::pair<const char *, const char *>, 7> calls{{
        {"source", "omabook\\s*\\.\\s*metadata\\s*\\.\\s*register"}, {"catalog", "omabook\\s*\\.\\s*catalog\\s*\\.\\s*register"},
        {"format", "omabook\\s*\\.\\s*format\\s*\\.\\s*register"},   {"importer", "omabook\\s*\\.\\s*importer\\s*\\.\\s*register"},
        {"command", "omabook\\s*\\.\\s*commands\\s*\\.\\s*register"}, {"panel", "omabook\\s*\\.\\s*ui\\s*\\.\\s*panel"},
        {"hook", "omabook\\s*\\.\\s*on\\s*\\("}}};
    QString text;
    QDirIterator walk(root, {"*.js"}, QDir::Files, QDirIterator::Subdirectories);
    // The scripts of a plugin are small; a megabyte of them says enough.
    while (walk.hasNext() && text.size() < (1 << 20)) {
        QFile file(walk.next());
        if (file.open(QIODevice::ReadOnly))
            text += QString::fromUtf8(file.read(1 << 20)) + "\n";
    }
    QStringList adds;
    for (const auto &[what, call] : calls)
        if (text.contains(QRegularExpression(call)))
            adds << what;
    return adds;
}

// What a staged package says of itself, or why it can't be a plugin.
QJsonObject describePackage(const Staged &staged) {
    QFile manifest(staged.root + "/plugin.json");
    QJsonParseError parse;
    const QJsonDocument document = manifest.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(manifest.readAll(), &parse)
                                                                      : QJsonDocument();
    if (!document.isObject())
        return problem("Its plugin.json can't be read: "
                       + (parse.error == QJsonParseError::NoError ? QString("it should be a JSON object") : parse.errorString()) + ".");
    const QJsonObject object = document.object();
    // One written for a newer Omabook is not installed: it wouldn't be run.
    bool malformed = false;
    const QString need = ScriptApi::needsNewer(object.value("omabook"), &malformed);
    if (!need.isEmpty()) {
        QJsonObject refused = problem(malformed ? "Its " + need : "It n" + need.mid(1));
        if (!malformed)
            refused.insert("needsOmabook", object.value("omabook").toString());
        return refused;
    }
    const QString script = object.value("script").toString();
    const QStringList command = object.value("command").toVariant().toStringList();
    QStringList permissions = object.value("permissions").toVariant().toStringList();

    QString kind;
    if (!script.isEmpty()) {
        kind = "script";
        if (const auto clean = landsInside(script); !clean || !QFileInfo(staged.root + "/" + *clean).isFile())
            return problem("Its plugin.json names the script \"" + script + "\", which isn't in it.");
        for (const QString &permission : std::as_const(permissions))
            if (!ScriptApi::permissionNames().contains(permission))
                return problem("It asks for the permission \"" + permission + "\", which this Omabook doesn't know; there are: "
                               + ScriptApi::permissionNames().join(", ") + ".");
        // Its QML, which no plugin.json lists (#331).
        permissions = PluginApproval::asked(staged.root, permissions);
    } else if (!command.isEmpty() && !command.first().isEmpty()) {
        kind = "program";
        const QString type = object.value("type").toString("metadata");
        if (type != "metadata")
            return problem("This Omabook doesn't know plugins of type \"" + type + "\".");
        // A program it brings itself has to be there; one it expects on the
        // computer is the manager's to report when it is missing.
        const QString program = command.first();
        const auto inside = [&](const QString &clean) { return QFileInfo(staged.root + "/" + clean).isFile(); };
        if (program.startsWith("./") && !landsInside(program).transform(inside).value_or(false))
            return problem("Its plugin.json runs \"" + program + "\", which isn't in it.");
        // A program is not held to permissions: it can do what the user can.
        permissions = QStringList{"program"};
    } else {
        return problem("Its plugin.json names neither a \"script\" nor a \"command\", so there is nothing in it to run.");
    }
    return {{"title", object.value("name").toString()},
            {"version", object.value("version").toString()},
            {"author", object.value("author").toString()},
            {"description", object.value("description").toString()},
            {"kind", kind},
            {"permissions", QJsonArray::fromStringList(permissions)},
            {"adds", QJsonArray::fromStringList(kind == "script" ? looksToAdd(staged.root) : QStringList())},
            {"files", staged.tally.files},
            {"bytes", staged.tally.bytes}};
}

// The name a package is installed under when nobody gave one: the one a
// repository of it gets (PluginSources::nameFor), so that the folder
// omabook-storyteller, omabook-storyteller.zip and the repository
// someone/omabook-storyteller are all "storyteller".
QString defaultName(const Staged &staged, const PluginTools::InstallOptions &options) {
    PluginSources::Address address;
    address.repo = staged.suggested;
    address.subfolder = options.subfolder;
    return PluginSources::nameFor(address);
}

// The answer of inspect() for a staged package: what it is and what it
// would be called.
QJsonObject inspected(const Staged &staged, const QString &source, const QString &folder, const PluginTools::InstallOptions &options) {
    if (!staged.error.isEmpty())
        return problem(staged.error);
    QJsonObject answer = describePackage(staged);
    if (ScriptTools::failed(answer))
        return answer;
    const QString name = options.name.isEmpty() ? defaultName(staged, options) : options.name;
    if (!ScriptTools::validName(name))
        return problem(options.name.isEmpty()
                           ? "No name for the plugin can be made of \"" + staged.suggested + "\"; give it one."
                           : "\"" + name + "\" can't be a plugin's name: lower-case letters, digits, - and _, such as \"reading-log\".");
    if (answer.value("title").toString().isEmpty())
        answer.insert("title", name);
    if (const auto why = PluginPackage::whyRefused(staged.root, answer.value("title").toString(), options.keepState))
        return problem(why->text());
    answer.insert("name", name);
    answer.insert("source", QFileInfo(source).absoluteFilePath());
    // A folder or an archive used to keep its own name ("omabook-storyteller").
    // One installed so is the one this replaces, so that it isn't there twice.
    const QString former = options.name.isEmpty() ? PluginTools::folderName(staged.suggested) : QString();
    const bool renames =
        !former.isEmpty() && former != name && QFileInfo::exists(folder + "/" + former) && !QFileInfo::exists(folder + "/" + name);
    if (renames)
        answer.insert("formerly", former);
    answer.insert("installed", renames || QFileInfo::exists(folder + "/" + name));
    return answer;
}

// To the trash, where a mistake can be undone; a filesystem with no trash
// gets it deleted, since the user asked for it to go.
enum class Discarded { No, Trashed, Deleted };

[[nodiscard]] Discarded discard(const QString &path) {
    if (QFile::moveToTrash(path))
        return Discarded::Trashed;
    return QDir(path).removeRecursively() ? Discarded::Deleted : Discarded::No;
}

bool copyTree(const QString &from, const QString &into) {
    Tally unlimited;
    unlimited.limits = {INT_MAX, Q_INT64_C(1) << 60, Q_INT64_C(1) << 60};
    return copyFolder(from, into, unlimited).has_value();
}

// Moves the plugin at `replaced` out of the way of the one staged at `root`,
// which takes what it kept of its own (its data folder). It goes to
// `previous` when there is one, for one step back, and to the trash otherwise.
[[nodiscard]] std::expected<void, QString> moveAside(const QString &replaced, const QString &root, const QString &previous) {
    if (QFileInfo(replaced + "/data").isDir() && !QFileInfo::exists(root + "/data"))
        copyTree(replaced + "/data", root + "/data");
    bool moved = false;
    if (!previous.isEmpty()) {
        // Kept for one step back; the one kept before it has had its turn.
        QDir(previous).removeRecursively();
        moved = QDir().mkpath(QFileInfo(previous).absolutePath()) && QDir().rename(replaced, previous);
    }
    if (!moved && discard(replaced) == Discarded::No)
        return std::unexpected("The plugin that is there, " + replaced + ", can't be moved out of the way.");
    QFile::remove(replaced + ".error");
    return {};
}

} // namespace

QStringList PluginTools::groups() { return {"metadata", "reading", "script", "program", "calibre", "format", "catalog", "ai"}; }

QString PluginTools::group(const PluginInfo &plugin) {
    if (plugin.kind == "script")
        return "script";
    // A program of the user's that answers look-ups stands among the
    // sources; one that can't be used as it is stands apart.
    if (plugin.origin == "folder")
        return plugin.kind == "metadata" && plugin.problem.isEmpty() ? "metadata" : "program";
    if (plugin.id == CalibrePlugin::id || plugin.kind == "calibre")
        return "calibre";
    if (plugin.kind == "conversion" || plugin.kind == "import")
        return "format";
    return groups().contains(plugin.kind) ? plugin.kind : "format";
}

QString PluginTools::missingProgram(const PluginInfo &plugin) {
    if (plugin.origin != "folder" || !plugin.script.isEmpty() || plugin.command.isEmpty() || !plugin.problem.isEmpty())
        return {};
    const QString program = plugin.command.first();
    if (!program.contains('/'))
        return QStandardPaths::findExecutable(program).isEmpty() ? program : QString();
    const QFileInfo file(QDir(plugin.folder).absoluteFilePath(program));
    return file.isFile() && file.isExecutable() ? QString() : program;
}

QString PluginTools::state(const PluginInfo &plugin) {
    // Nothing is wrong with one that asks for a newer Omabook: it waits for it.
    if (!plugin.needs.isEmpty())
        return plugin.enabled || plugin.held ? "needs" : "off";
    // Switched on, it would run once the person allows what it asks for.
    if (plugin.held)
        return "needs";
    if (plugin.kind == "script")
        return !plugin.enabled ? "off" : plugin.problem.isEmpty() ? "on" : "broken";
    if (plugin.origin == "folder") {
        if (!plugin.problem.isEmpty())
            return "broken";
        if (!plugin.enabled)
            return "off";
        return missingProgram(plugin).isEmpty() ? "on" : "needs";
    }
    if (!plugin.enabled || plugin.problem == calibreOff)
        return "off";
    return plugin.problem.isEmpty() ? "on" : "needs";
}

QJsonArray PluginTools::overview(const QList<PluginInfo> &plugins, const ScriptPlugins *scripts) {
    const auto sources = int(std::ranges::count(plugins, QString("metadata"), &PluginInfo::kind));

    QList<QPair<qsizetype, QJsonObject>> rows;
    int position = 0;
    for (const PluginInfo &plugin : plugins) {
        const QString inGroup = group(plugin), is = state(plugin);
        QJsonObject row{{"id", plugin.id},
                        {"name", plugin.name},
                        {"kind", plugin.kind},
                        {"origin", plugin.origin},
                        {"version", plugin.version},
                        {"author", plugin.author},
                        {"description", plugin.description},
                        {"fields", QJsonArray::fromStringList(plugin.fields)},
                        {"enabled", plugin.enabled},
                        {"switchable", plugin.switchable},
                        {"problem", plugin.problem},
                        {"permissions", QJsonArray::fromStringList(plugin.permissions)},
                        {"waits", QJsonArray::fromStringList(plugin.waits)},
                        {"folder", plugin.folder},
                        {"group", inGroup},
                        {"state", is},
                        {"removable", plugin.origin == "folder"},
                        {"tryable", plugin.kind == "metadata" && is == "on"}};
        const QString missing = missingProgram(plugin);
        if (!plugin.needs.isEmpty()) {
            row.insert("note", plugin.needs);
            row.insert("needsOmabook", true);
        } else if (!missing.isEmpty())
            row.insert("note", "Its program, " + missing + ", isn't on this computer.");
        else if (is != "on" && !plugin.problem.isEmpty())
            row.insert("note", plugin.problem);
        if (inGroup == "calibre" && plugin.id != CalibrePlugin::id)
            row.insert("beneath", CalibrePlugin::id);
        if (plugin.kind == "metadata") {
            row.insert("position", ++position);
            row.insert("of", sources);
        }
        if (plugin.kind == "script") {
            const QString name = plugin.id.section(':', 1);
            QJsonArray adds;
            const ScriptPlugin *running = scripts ? scripts->plugin(name) : nullptr;
            if (running) {
                for (const ScriptPlugin::Source &source : running->sources())
                    adds << QJsonObject{{"what", "source"}, {"name", source.name}, {"fields", QJsonArray::fromStringList(source.fields)}};
                for (const ScriptPlugin::Catalog &catalog : running->catalogs())
                    adds << QJsonObject{{"what", "catalog"}, {"name", catalog.format}, {"detail", catalog.description}};
                for (const ScriptPlugin::Format &format : running->formats())
                    adds << QJsonObject{{"what", "format"}, {"name", format.name}, {"detail", format.extensions.join(", ")}};
                for (const ScriptPlugin::Importer &importer : running->importers())
                    adds << QJsonObject{{"what", "importer"}, {"name", importer.name}};
                for (const ScriptPlugin::Command &command : running->commands())
                    adds << QJsonObject{{"what", "command"}, {"name", command.title}, {"key", command.key}, {"place", command.place}};
                for (const ScriptPlugin::Panel &panel : running->panels())
                    adds << QJsonObject{{"what", "panel"}, {"name", panel.title}, {"place", panel.place}};
                for (const QString &event : running->events())
                    adds << QJsonObject{{"what", "hook"}, {"name", event}};
                row.insert("tryable", is != "off" && !running->sources().isEmpty());
            }
            row.insert("running", running != nullptr);
            row.insert("adds", adds);
            const QJsonObject error = lastError(QFileInfo(plugin.folder).absolutePath(), name);
            // That it waits for a newer Omabook is no error of its own.
            if (!error.isEmpty() && plugin.needs.isEmpty())
                row.insert("error", error);
        }
        rows.append({groups().indexOf(inGroup), row});
    }
    std::ranges::stable_sort(rows, {}, &QPair<qsizetype, QJsonObject>::first);
    QJsonArray sorted;
    for (const auto &[group, row] : std::as_const(rows))
        sorted << row;
    return sorted;
}

QJsonArray PluginTools::health(const QJsonArray &overview, const CalibrePlugin &calibre) {
    QJsonArray issues;
    for (const QJsonValue &value : overview) {
        const QJsonObject plugin = value.toObject();
        const QString is = plugin.value("state").toString();
        if (is == "needs" && !plugin.value("waits").toArray().isEmpty() && !plugin.value("needsOmabook").toBool())
            issues << QJsonObject{{"id", plugin.value("id")}, {"name", plugin.value("name")}, {"issue", "approval"},
                                  {"permissions", plugin.value("waits")}};
        else if (is == "broken")
            issues << QJsonObject{{"id", plugin.value("id")}, {"name", plugin.value("name")}, {"issue", "broken"}};
        else if (is == "needs" && plugin.value("needsOmabook").toBool())
            issues << QJsonObject{{"id", plugin.value("id")}, {"name", plugin.value("name")}, {"issue", "needs-omabook"},
                                  {"note", plugin.value("note")}};
        else if (is == "needs" && plugin.value("origin").toString() == "folder")
            issues << QJsonObject{{"id", plugin.value("id")}, {"name", plugin.value("name")}, {"issue", "missing"}};
    }
    // Switched off, nothing of Calibre's is read; said only when that
    // leaves a library of Calibre's lying unused.
    if (calibre.switchedOff() && calibre.hasLibraries())
        issues << QJsonObject{{"id", CalibrePlugin::id}, {"name", "Calibre"}, {"issue", "calibre-off"}};
    return issues;
}

QString PluginTools::folderName(const QString &text) {
    static const QRegularExpression other("[^a-z0-9_-]+");
    static const QRegularExpression edges("^[-_]+|-+$");
    // Accents are dropped rather than turned into dashes: "Café" is "cafe".
    QString name;
    for (const QChar c : text.toLower().normalized(QString::NormalizationForm_KD))
        if (c.category() != QChar::Mark_NonSpacing)
            name += c;
    name.replace(other, "-").remove(edges);
    name.truncate(64);
    return ScriptTools::validName(name) ? name : QString();
}

QJsonObject PluginTools::inspect(const Context &context, const QString &source, const InstallOptions &options) {
    const Where where(context);
    // Nothing of it goes near the plugin folder until it is installed.
    const Staged staged(source, QDir::tempPath(), options.limits, options.subfolder);
    return inspected(staged, source, where.folder, options);
}

QJsonObject PluginTools::install(const Context &context, const QString &source, const InstallOptions &options) {
    const Where where(context);
    // Unpacked beside where it will live, so that putting it in place is
    // one rename; a folder whose name starts with a dot is no plugin.
    const Staged staged(source, where.folder, options.limits, options.subfolder);
    QJsonObject answer = inspected(staged, source, where.folder, options);
    if (ScriptTools::failed(answer))
        return answer;
    const QString name = answer.value("name").toString();
    const QString target = where.folder + "/" + name;
    // What it replaces: the one of its name, or the one it was installed as before.
    const QString formerly = answer.value("formerly").toString();
    const QString replaced = formerly.isEmpty() ? target : where.folder + "/" + formerly;
    const bool replaces = QFileInfo::exists(replaced);
    if (replaces && !options.replace)
        return problem("There already is a plugin " + QFileInfo(replaced).fileName()
                       + (formerly.isEmpty() ? QString() : ", which this one replaces as " + name)
                       + ". To put this one in its place (the one there goes to the trash), say so: omabook plugin install "
                         "--replace, or give it another --name.");

    // Decided before it is in place: a running Omabook loads what appears
    // in the folder, and one that wasn't approved must not run even once.
    // An update leaves the switch where the person put it.
    const bool switched = options.keepState ? where.settings->pluginEnabled("folder:" + name, true) : options.enable;
    if (!options.keepState)
        where.settings->setPluginEnabled("folder:" + name, options.enable);
    // A package's permissions are what inspecting it answered, a program's included.
    const QStringList waits = PluginApproval::installed(*where.settings, where.folder,
                                                        {.name = name,
                                                         .formerly = formerly,
                                                         .asked = answer.value("permissions").toVariant().toStringList(),
                                                         .approved = options.approved,
                                                         .update = options.keepState});
    const bool enabled = switched && waits.isEmpty();
    if (replaces) {
        if (const auto aside = moveAside(replaced, staged.root, options.previous); !aside)
            return problem(aside.error());
    }
    QFile::remove(target + ".error");
    if (!QDir().rename(staged.root, target))
        return problem("The plugin can't be put in " + target + ".");

    answer.insert("id", "folder:" + name);
    answer.insert("folder", target);
    answer.insert("enabled", enabled);
    answer.insert("replaced", replaces);
    answer.insert("installed", true);
    answer.insert("waits", QJsonArray::fromStringList(waits));
    if (!waits.isEmpty())
        answer.insert("next", Failure(Failure::Code::PluginWaitsForApproval, {name, waits.join(", ")}).text());
    else if (!enabled)
        answer.insert("next", "It is off until you switch it on: omabook plugins enable folder:" + name);
    return answer;
}

QJsonObject PluginTools::remove(const Context &context, const QString &name) {
    const Where where(context);
    const QString target = where.folder + "/" + name;
    const QFileInfo folder(target);
    PluginApproval::takeStock(*where.settings, where.folder);
    if (!ScriptTools::validName(name) || (!folder.isDir() && !folder.isSymLink()))
        return problem("There is no plugin " + name + " in " + where.folder + ". Only your own plugins can be removed; the "
                       "ones built in and Calibre's can be switched off: omabook plugins disable <id>.");
    // A link is taken away, and what it points at left alone.
    const Discarded gone = !folder.isSymLink() ? discard(target) : QFile::remove(target) ? Discarded::Deleted : Discarded::No;
    if (gone == Discarded::No)
        return problem("The plugin can't be removed: " + target);
    QFile::remove(target + ".error");
    // Its marks in books (#313), its approval and where it came from go with it.
    if (!PluginMarks::forget(where.folder, name)) qCWarning(lcPlugins).noquote() << name + ": what it marked in books can't be deleted";
    PluginApproval::forget(*where.settings, where.folder, name);
    PluginSources({where.folder, where.settings, {}}).forget(name);
    return {{"name", name}, {"id", "folder:" + name}, {"folder", target}, {"trashed", gone == Discarded::Trashed}};
}

// The same, as tools for an agent talking to `omabook mcp`.
namespace {

const bool toolsRegistered = [] {
    bool ok = Mcp::registerTool({
        "plugin_install", "Install a plugin",
        "Installs a plugin from a folder or a .zip on this computer into the plugin folder, after checking it: it "
        "must hold a plugin.json naming a script or a command, ask only for permissions Omabook knows, and stay "
        "inside its own folder and under the size limits. Answers what it is and the permissions it asks for. It "
        "is installed switched off unless `enable` is true; show the user its permissions before enabling it. One that "
        "asks for any permission stays off until the user approves it in the plugin manager or on their command line: "
        "this tool can't approve it (`waits` in the answer).",
        Mcp::schema({{"source", Mcp::string("The folder or .zip to install from.")},
                     {"name", Mcp::string("The folder name to install it under; taken from the package when not given.")},
                     {"enable", Mcp::boolean("Switch it on at once, when it asks for no permission. False when not given.")},
                     {"replace", Mcp::boolean("Replace a plugin of the same name, which goes to the trash. False when not given.")}},
                    {"source"}),
        Mcp::Changes,
        [](const QJsonObject &arguments) {
            PluginTools::InstallOptions options;
            options.name = arguments.value("name").toString();
            options.enable = arguments.value("enable").toBool();
            options.replace = arguments.value("replace").toBool();
            return Mcp::Result::of(PluginTools::install({}, arguments.value("source").toString(), options));
        },
    });
    ok = Mcp::registerTool({
        "plugin_remove", "Remove a plugin",
        "Moves one of the user's own plugins (a folder in the plugin folder, by its name from plugin_list) to the "
        "trash. Built-in plugins and Calibre's can't be removed, only switched off with plugin_set_enabled. Ask the "
        "user first.",
        Mcp::schema({{"name", Mcp::string("The plugin's name, which is its folder's: lower-case letters, digits, - and _.")}},
                    {"name"}),
        Mcp::Destructive,
        [](const QJsonObject &arguments) { return Mcp::Result::of(PluginTools::remove({}, arguments.value("name").toString())); },
    }) && ok;
    return ok;
}();

} // namespace
