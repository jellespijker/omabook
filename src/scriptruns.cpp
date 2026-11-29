// A plugin loaded for the length of one call and checked or run (`omabook
// plugin check` and `run`, and the MCP tools of the same names): ScriptTools'
// part of scripttools.h. Either runs on the person's library or, asked, in a
// throwaway place (scriptscratch.h, #315).
#include "scripttools.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <memory>

#include "formatprovider.h"
#include "library.h"
#include "pluginapproval.h"
#include "scriptapi.h"
#include "scriptplugins.h"
#include "scriptscratch.h"
#include "scriptsession.h"
#include "scriptwarnings.h"

namespace {

QJsonObject registered(const ScriptPlugin &plugin) {
    QJsonArray sources;
    QJsonArray catalogs;
    QJsonArray importers;
    QJsonArray commands;
    QJsonArray panels;
    for (const ScriptPlugin::Source &source : plugin.sources())
        sources << QJsonObject{{"name", source.name}, {"fields", QJsonArray::fromStringList(source.fields)}};
    for (const ScriptPlugin::Catalog &catalog : plugin.catalogs())
        catalogs << QJsonObject{{"format", catalog.format}, {"description", catalog.description}};
    for (const ScriptPlugin::Importer &importer : plugin.importers())
        importers << importer.name;
    for (const ScriptPlugin::Command &command : plugin.commands())
        commands << QJsonObject{{"id", command.id}, {"title", command.title}, {"place", command.place}, {"key", command.key}};
    for (const ScriptPlugin::Panel &panel : plugin.panels())
        panels << QJsonObject{{"place", panel.place}, {"title", panel.title}, {"source", QFileInfo(panel.source).fileName()}};
    QJsonArray launchers;
    for (const ScriptPlugin::Launcher &launcher : plugin.launchers())
        launchers << QJsonObject{{"id", launcher.id},
                                 {"title", launcher.title},
                                 {"author", launcher.author},
                                 {"cover", launcher.cover.isEmpty() ? QString() : QFileInfo(launcher.cover).fileName()}};
    QJsonArray formats;
    for (const ScriptPlugin::Format &format : plugin.formats())
        formats << QJsonObject{
            {"name", format.name}, {"extensions", QJsonArray::fromStringList(format.extensions)}, {"claims", format.claims.isCallable()}};
    return {{"metadata", sources},
            {"catalogs", catalogs},
            {"importers", importers},
            {"commands", commands},
            {"events", QJsonArray::fromStringList(plugin.events())},
            {"panels", panels},
            {"formats", formats},
            {"launchers", launchers}};
}

// One plugin loaded for the length of a call, with what it said and what
// went wrong in it gathered up.
struct Loaded {
    std::unique_ptr<ScriptPlugin> plugin;
    QStringList said, failures;
    QString error; // why it didn't load

    Loaded(ScriptSession &session, const QString &name) {
        const ScriptManifest manifest = ScriptManifest::read(session.folder() + "/" + name);
        if (!ScriptTools::validName(name) || !QFileInfo(manifest.folder).isDir()) {
            error = "There is no plugin " + name + " in " + session.folder() + ".";
            return;
        }
        if (manifest.problem.isEmpty() && !manifest.isScript()) {
            error = name + " is not a script plugin: its plugin.json names no \"script\".";
            return;
        }
        // With what it asks for only once it was allowed (#316), except in a
        // throwaway place.
        if (const QStringList waits = session.contained()
                                          ? QStringList()
                                          : PluginApproval::scriptWaits(*session.settings(), session.folder(), name, manifest.permissions);
            !waits.isEmpty()) {
            error = Failure(Failure::Code::PluginWaitsForApproval, {name, waits.join(", ")}).text()
                    + " Until then it runs on a throwaway library: omabook plugin run --scratch.";
            return;
        }
        plugin = std::make_unique<ScriptPlugin>(manifest, session.services());
        QObject::connect(plugin.get(), &ScriptPlugin::said, plugin.get(), [this](const QString &text) { said << text; });
        QObject::connect(plugin.get(), &ScriptPlugin::failed, plugin.get(), [this](const QString &why) { failures << why; });
        if (!plugin->load(&error))
            return;
        settle(10000);
        // The book formats it registers are Omabook's for as long as it is
        // loaded here, wherever its folder is and whether or not it is
        // switched on: what it makes or opens in this run is in a format
        // of its own. What had those names before has them again after.
        const QList<FormatProvider> before = Formats::providers();
        for (const ScriptPlugin::Format &format : plugin->formats()) {
            const FormatProvider provider = plugin->provider(format);
            for (const FormatProvider &known : before)
                if (known.id == provider.id)
                    replaced << known;
            formats << provider.id;
            Formats::addProvider(provider);
        }
    }

    ~Loaded() {
        for (const QString &id : std::as_const(formats))
            Formats::removeProvider(id);
        for (const FormatProvider &provider : std::as_const(replaced))
            Formats::addProvider(provider);
    }
    Loaded(const Loaded &) = delete;
    Loaded &operator=(const Loaded &) = delete;
    Loaded(Loaded &&) = delete;
    Loaded &operator=(Loaded &&) = delete;

    // Lets what the script was asked, and what it asked to be waited for,
    // finish. A timer it set or a request it merely started is not waited
    // for: a command that ran one thing is done when that thing is.
    bool settle(int milliseconds) {
        return ScriptPlugins::waitFor([this] { return plugin->answered(); }, milliseconds);
    }

    QStringList formats;
    QList<FormatProvider> replaced;
};

QJsonObject checked(const ScriptTools::Context &context, const QString &name) {
    ScriptSession session(context);
    Loaded loaded(session, name);
    if (!loaded.plugin)
        return ScriptTools::problem(loaded.error);
    QStringList errors = loaded.failures;
    if (!loaded.error.isEmpty())
        errors.prepend(loaded.error);
    QJsonArray list;
    for (const QString &error : std::as_const(errors))
        list << ScriptTools::located(error);
    const ScriptManifest &manifest = loaded.plugin->manifest();
    // What loads and yet won't do what it says (#317): said, and no error.
    QJsonArray warnings;
    for (const ScriptWarnings::Warning &warning : ScriptWarnings::inFolder(manifest.folder))
        warnings << QJsonObject{{"file", warning.file}, {"line", warning.line}, {"message", warning.message}};
    QJsonObject answer{{"name", name},
                       {"ok", errors.isEmpty()},
                       {"errors", list},
                       {"warnings", warnings},
                       {"permissions", QJsonArray::fromStringList(manifest.permissions)},
                       {"registered", registered(*loaded.plugin)},
                       {"said", QJsonArray::fromStringList(loaded.said)},
                       {"log", QJsonArray::fromStringList(loaded.plugin->takeLog())}};
    if (!errors.isEmpty())
        answer.insert("error", errors.first());
    return answer;
}

// A function's arguments: a list of them; one that isn't a list is the only one.
[[nodiscard]] QJsonArray listed(const QJsonValue &arguments) {
    if (arguments.isArray())
        return arguments.toArray();
    return arguments.isNull() || arguments.isUndefined() ? QJsonArray() : QJsonArray{arguments};
}

// Calls what the plugin registered as `kind`:`target`; false for no such kind.
[[nodiscard]] bool startRegistered(ScriptPlugin &plugin, const QString &kind, const QString &target, const QJsonObject &object,
                                   const ScriptPlugin::Done &done) {
    if (kind == "metadata") {
        plugin.search(target, object, done);
    } else if (kind == "command") {
        QJsonObject where{{"book", 0}, {"place", "library"}};
        for (auto it = object.begin(); it != object.end(); ++it)
            where.insert(it.key(), it.value());
        plugin.runCommand(target, where, done);
    } else if (kind == "importer") {
        plugin.imported(target, object, done);
    } else if (kind == "launcher") {
        // Opening it, as the shelf does: there is no window to put a form
        // in, so a form it shows is answered null.
        plugin.launch(target, done);
    } else {
        return false;
    }
    return true;
}

// Calls the one thing `what` names. Why not, when it names nothing.
[[nodiscard]] QString start(ScriptSession &session, ScriptPlugin &plugin, const QString &what, const QJsonValue &arguments,
                            const ScriptPlugin::Done &done) {
    if (!what.contains(':')) {
        plugin.callFunction(what, listed(arguments), done);
        return {};
    }
    const QString kind = what.section(':', 0, 0);
    const QString target = what.section(':', 1);
    const QJsonObject object = arguments.toObject();
    if (startRegistered(plugin, kind, target, object, done))
        return {};
    if (kind == "catalog") {
        QJsonArray books = arguments.toArray();
        if (!arguments.isArray())
            if (const Library *library = session.library())
                for (const Book &book : library->books())
                    books << book.toJson();
        plugin.makeCatalog(target, books, done);
    } else if (kind == "format") {
        // The book at a path (a file, a folder or an archive), as the
        // script's open answers it.
        const BookSource source(arguments.isString() ? arguments.toString() : object.value("path").toString());
        QString why;
        const QJsonObject book = plugin.openBook(target, source, &why);
        done(book, why);
    } else if (kind == "event") {
        if (!ScriptApi::eventNames().contains(target))
            return "There is no event " + target + "; there are: " + ScriptApi::eventNames().join(", ") + ".";
        plugin.emitEvent(target, object);
        done({}, {});
    } else {
        return "\"" + what
               + "\" is not something to run: name a top-level function, or metadata:<source>, "
                 "command:<id>, catalog:<format>, importer:<name>, launcher:<id> or event:<name>.";
    }
    return {};
}

QJsonObject ran(const ScriptTools::Context &context, const QString &name, const QString &what, const QJsonValue &arguments) {
    ScriptSession session(context);
    Loaded loaded(session, name);
    if (!loaded.plugin || !loaded.error.isEmpty())
        return ScriptTools::problem(loaded.error);
    ScriptPlugin &plugin = *loaded.plugin;

    bool answered = false;
    QJsonValue result;
    QString error;
    const ScriptPlugin::Done done = [&](const QJsonValue &value, const QString &why) {
        answered = true;
        result = value;
        error = why;
    };
    if (const QString why = start(session, plugin, what, arguments, done); !why.isEmpty())
        return ScriptTools::problem(why);
    const double minutes = qBound(0.001, context.waitMinutes, 24.0 * 60);
    const bool finished = ScriptPlugins::waitFor([&] { return answered && plugin.answered(); }, static_cast<int>(minutes * 60000));
    if (error.isEmpty() && !loaded.failures.isEmpty())
        error = loaded.failures.first();
    if (error.isEmpty() && !finished)
        error = QString("It was still running after %1 minutes and this command has stopped waiting. A command's plugin ends with "
                        "the command, so what it had not finished is dropped; what it already kept (omabook.settings, files "
                        "under data/, books in the library) stays. Run it again to go on from there, with --wait <minutes> "
                        "to allow longer; in the window (omabook open) a plugin runs for as long as the window does.")
                    .arg(minutes);
    QJsonObject answer{{"name", name},
                       {"ran", what},
                       {"result", result},
                       {"said", QJsonArray::fromStringList(loaded.said)},
                       {"log", QJsonArray::fromStringList(plugin.takeLog())}};
    if (!error.isEmpty())
        answer.insert("error", error);
    return answer;
}

// `call` where the context asks: as it is, or in a throwaway place made for
// this one call and gone after it, which the answer then says.
template <typename Call> [[nodiscard]] QJsonObject placed(const ScriptTools::Context &context, const QString &name, const Call &call) {
    if (!context.throwaway)
        return call(context);
    const auto scratch = ScriptScratch::make(context, name);
    if (!scratch)
        return ScriptTools::problem(scratch.error().text());
    QJsonObject answer = call((*scratch)->context());
    answer.insert("scratch", true);
    return answer;
}

} // namespace

QJsonObject ScriptTools::problem(const QString &why) { return {{"error", why}}; }

QJsonObject ScriptTools::check(const Context &context, const QString &name) {
    // One that waits to be allowed what it asks for is checked in a throwaway place (#316).
    const ScriptSession session(context);
    const QStringList waits =
        validName(name) && !context.contained
            ? PluginApproval::waiting(*session.settings(), session.folder(), name, PluginApproval::asked(session.folder() + "/" + name))
            : QStringList();
    Context asked = context;
    asked.throwaway = context.throwaway || !waits.isEmpty();
    QJsonObject answer = placed(asked, name, [&name](const Context &where) { return checked(where, name); });
    if (!waits.isEmpty()) {
        answer.insert("waits", QJsonArray::fromStringList(waits));
        answer.insert("next", Failure(Failure::Code::PluginWaitsForApproval, {name, waits.join(", ")}).text());
    }
    return answer;
}

QJsonObject ScriptTools::run(const Context &context, const QString &name, const QString &what, const QJsonValue &arguments) {
    return placed(context, name, [&](const Context &where) { return ran(where, name, what, arguments); });
}
