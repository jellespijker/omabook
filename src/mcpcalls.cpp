// A tool as the MCP server calls it (Mcp::call, mcp.h), and one that is one of
// Omabook's commands, run as one (Mcp::command).
#include "mcp.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QProcess>

#include "library.h"
#include "libraryrequest.h"
#include "ownfolders.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

// What a destination's schema says besides that it is a string.
constexpr QLatin1StringView writes{"x-omabook-writes"};

// Why one of the places `arguments` has the tool write to is refused; empty
// when none is. "~/" is read as the home folder too, as library_switch does.
[[nodiscard]] QString refusedPlace(const Mcp::Tool &tool, const QJsonObject &arguments) {
    const QJsonObject properties = tool.inputSchema.value("properties"_L1).toObject();
    for (auto argument = arguments.begin(); argument != arguments.end(); ++argument) {
        const QString place = argument.value().toString();
        if (!properties.value(argument.key()).toObject().value(writes).toBool() || place.isEmpty())
            continue;
        const auto expanded = LibraryRequest::folder(place);
        if (OwnFolders::holds(place) || (expanded && OwnFolders::holds(*expanded)))
            return u"\"%1\" is in Omabook's own folders (its settings, plugins, views and data), which no tool writes to, "
                   "since what lies there can run without being approved: %2. Choose another place."_s.arg(argument.key(), place);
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
    QJsonObject schema = string(description);
    schema.insert(writes, true);
    return schema;
}

Mcp::Result Mcp::call(const Tool &tool, const QJsonObject &arguments) {
    if (const QString why = refusedPlace(tool, arguments); !why.isEmpty())
        return Result::fail(why);
    const int unsaved = Settings::unsaved();
    Result result = tool.handler(arguments);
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
