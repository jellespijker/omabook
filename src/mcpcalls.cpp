// A tool as the MCP server calls it (Mcp::call, mcp.h), and one that is one of
// Omabook's commands, run as one (Mcp::command).
#include "mcp.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <algorithm>

#include "agentplaces.h"
#include "library.h"
#include "libraryrequest.h"
#include "ownfolders.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

// What a destination's schema says besides that it is a string.
constexpr QLatin1StringView writes{"x-omabook-writes"};
constexpr QLatin1StringView knownLibrary{"x-omabook-known-library"};
constexpr QLatin1StringView computerArgument{"x-omabook-computer"};
constexpr QLatin1StringView extensionArgument{"x-omabook-extension"};

// Whether `place` is a library Omabook knows, there as it was left: switching
// to it writes nowhere of the agent's choosing.
[[nodiscard]] bool knows(const QString &place) {
    const auto folder = LibraryRequest::folder(place);
    if (!folder || OwnFolders::holds(place) || OwnFolders::holds(*folder) || !QFileInfo::exists(*folder + u"/omabook.db"_s))
        return false;
    const Settings settings;
    const QStringList known = settings.libraries() << settings.libraryPath();
    return std::ranges::any_of(known, [&](const QString &one) { return QDir(one).absolutePath() == *folder; });
}

// Why the place `argument` has the tool write to is refused; empty when it is
// not. "~/" in it is made the home folder, for the tool too.
[[nodiscard]] QString refusedDestination(const QJsonObject &schema, const QString &name, QJsonValueRef argument) {
    QString place = argument.toString();
    if (place.isEmpty())
        return {};
    if (place == "~"_L1 || place.startsWith("~/"_L1)) {
        place = QDir::homePath() + place.mid(1);
        argument = place;
    }
    if (schema.value(knownLibrary).toBool() && knows(place))
        return {};
    const auto admitted = AgentPlaces::admit(name, place);
    return admitted ? QString() : admitted.error();
}

// Why a library isn't started at `target`, a computer and its folder, when
// `create` asks for one. The person's own sync target is theirs to choose.
[[nodiscard]] QString refusedStart(const QString &name, const QString &target, bool create) {
    const QString there = target.section(u':', 1).trimmed();
    if (!create || there.isEmpty() || target.trimmed() == Settings().syncTarget())
        return {};
    const auto admitted = AgentPlaces::admitThere(name, there);
    return admitted ? QString() : admitted.error();
}

[[nodiscard]] bool isExtension(const QString &text) {
    return std::ranges::all_of(text, [](QChar c) { return c.isLetterOrNumber(); });
}

// Why one of `arguments` would have the tool write where an agent doesn't
// (#338, #346); empty when none would.
[[nodiscard]] QString refusal(const Mcp::Tool &tool, QJsonObject &arguments) {
    const QJsonObject properties = tool.inputSchema.value("properties"_L1).toObject();
    const bool create = arguments.value("create"_L1).toBool();
    for (auto argument = arguments.begin(); argument != arguments.end(); ++argument) {
        const QJsonObject schema = properties.value(argument.key()).toObject();
        const QString text = argument.value().toString();
        QString why;
        if (schema.value(writes).toBool())
            why = refusedDestination(schema, argument.key(), argument.value());
        else if (schema.value(computerArgument).toBool())
            why = refusedStart(argument.key(), text, create);
        else if (schema.value(extensionArgument).toBool() && !isExtension(text))
            why = u"\"%1\" is a format, as an extension such as epub or pdf, not %2."_s.arg(argument.key(), text);
        if (!why.isEmpty())
            return why;
    }
    return {};
}

// A command with the library it is for, and --json when asked: before a "--",
// after which every word is one of the command's own.
[[nodiscard]] QStringList onLibrary(QStringList asked, const QString &library, bool json) {
    const qsizetype dashes = asked.indexOf("--"_L1);
    qsizetype at = dashes < 0 ? asked.size() : dashes;
    asked.insert(at++, u"--library"_s);
    asked.insert(at++, library);
    if (json)
        asked.insert(at, u"--json"_s);
    return asked;
}

} // namespace

QJsonObject Mcp::destination(const QString &description) {
    QJsonObject schema =
        string(description + u" In the home or the temporary folder, no hidden name, and never over a file that is there."_s);
    schema.insert(writes, true);
    return schema;
}

QJsonObject Mcp::libraryDestination(const QString &description) {
    QJsonObject schema = destination(description + u" A library library_list gives may be anywhere."_s);
    schema.insert(knownLibrary, true);
    return schema;
}

QJsonObject Mcp::otherComputer(const QString &description) {
    QJsonObject schema = string(description
                                + u" With create, a computer you name takes a folder named from the home folder there "
                                  "(laptop:Books/New) or under /tmp, with no hidden name."_s);
    schema.insert(computerArgument, true);
    return schema;
}

QJsonObject Mcp::extension(const QString &description) {
    QJsonObject schema = string(description);
    schema.insert(extensionArgument, true);
    return schema;
}

Mcp::Result Mcp::call(const Tool &tool, const QJsonObject &arguments) {
    QJsonObject asked = arguments;
    if (const QString why = refusal(tool, asked); !why.isEmpty())
        return Result::fail(why);
    const int unsaved = Settings::unsaved();
    Result result = tool.handler(asked);
    if (!result.failed() && Settings::unsaved() > unsaved)
        return Result::fail(Settings::unsavedNote() + ' ' + Settings().problem());
    return result;
}

Mcp::Result Mcp::command(const QStringList &arguments, bool json) {
    QString error;
    const auto library = Mcp::library(&error);
    if (!library)
        return Result::fail(error);
    QProcess process;
    process.start(QCoreApplication::applicationFilePath(), onLibrary(arguments, library->root(), json));
    // A sync or an import of a large library takes minutes, not seconds.
    if (!process.waitForStarted() || !process.waitForFinished(15 * 60 * 1000)) {
        process.kill();
        process.waitForFinished(2000);
        return Result::fail("omabook " + arguments.value(0) + " didn't finish.");
    }
    const QByteArray output = process.readAllStandardOutput();
    const QString said = QString::fromUtf8(process.readAllStandardError()).trimmed();
    if (process.exitStatus() != QProcess::NormalExit || (process.exitCode() != 0 && output.trimmed().isEmpty()))
        return Result::fail(said.isEmpty() ? "omabook " + arguments.value(0) + " failed." : said);
    // A command that couldn't save a setting fails, whatever else it printed (#275).
    if (process.exitCode() != 0 && said.contains(u"omabook: "_s + Settings::unsavedNote()))
        return Result::fail(Settings::unsavedNote() + ' ' + Settings().problem());
    if (!json)
        return Result::ok({{"output", QString::fromUtf8(output)}});
    const QJsonDocument document = QJsonDocument::fromJson(output);
    QJsonObject data = document.isObject() ? document.object() : QJsonObject{{"result", document.array()}};
    // What the command complained of while still answering is passed on.
    if (!said.isEmpty())
        data.insert("notes", said);
    return Result::ok(data);
}
