#include "reportsetup.h"

#ifdef OMABOOK_REPORTS

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlContext>
#include <QQmlEngine>
#include <QTimer>
#include <chrono>

#include "reportdesk.h"
#include "reports.h"
#include "settings.h"

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

// The libraries config.json names, and where one is when it names none.
[[nodiscard]] QStringList libraries(const QString &configFile) {
    const QJsonObject config = Reports::config(configFile).value_or(QJsonObject());
    QStringList folders{config.value("library"_L1).toString(), QDir::homePath() + u"/Books"_s};
    for (const QJsonValue folder : config.value("libraries"_L1).toArray())
        folders << folder.toString();
    folders.removeAll(QString());
    folders.removeDuplicates();
    return folders;
}

// The plugins of the registry built in, whose names a report may say.
[[nodiscard]] QStringList shippedPlugins() {
    QFile file(u":/plugins.json"_s);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QStringList names;
    for (const QJsonValue plugin : QJsonDocument::fromJson(file.readAll()).object().value("plugins"_L1).toArray())
        names << plugin["name"_L1].toString();
    return names;
}

// "window", "cli" or "mcp"; empty for what reports nothing: the hub, and the
// command about the reports itself.
[[nodiscard]] QString program(const QStringList &given, bool command) {
    if (!command)
        return u"window"_s;
    const QString first = given.value(1);
    const QString second = given.value(2);
    if (first == "reports"_L1 || (first == "hub"_L1 && (second == "run"_L1 || second == "session"_L1)))
        return {};
    return first == "mcp"_L1 && second != "install"_L1 ? u"mcp"_s : u"cli"_s;
}

// Kept for the window's desk, which may turn them on again while it runs.
[[nodiscard]] QString &running() {
    static QString program;
    return program;
}

// Starts them where nothing says no.
void start() {
    const QString configFile = Settings::defaultFile();
    const Reports::Build build = Reports::thisBuild();
    const QProcessEnvironment environment = Reports::asStarted();
    if (running().isEmpty() || Reports::decide(build, configFile, environment) != Reports::Why::On)
        return;
    const auto allowed = [build, configFile, environment] {
        return Reports::decide(build, configFile, environment) == Reports::Why::On && Reports::told(configFile);
    };
    Reports::start({.build = build,
                    .program = running(),
                    .folder = Reports::Store::usualFolder(),
                    .place = ReportScrub::here(libraries(configFile), shippedPlugins()),
                    .allowed = allowed,
                    .transport = {}});
}

} // namespace

void ReportSetup::arm(const QStringList &given, bool command) {
    running() = program(given, command);
    start();
}

ReportSetup::Session::~Session() {
    if (m_command)
        Reports::flush(2s);
    Reports::end();
}

void ReportSetup::window(QQmlEngine &engine, Settings &settings) {
    const auto apply = [](bool on) {
        if (!on) {
            Reports::stop();
            return;
        }
        start();
        Reports::deliver();
    };
    auto *desk = new ReportDesk(&settings,
                                {.build = Reports::thisBuild(),
                                 .configFile = settings.file(),
                                 .environment = Reports::asStarted(),
                                 .folder = Reports::Store::usualFolder(),
                                 .apply = apply},
                                &engine);
    engine.rootContext()->setContextProperty(u"reportsDesk"_s, desk);
    // Once the window is up, what waits from before is sent.
    QTimer::singleShot(2s, desk, [] { Reports::deliver(); });
}

#else // a build without reports (ADR 0017): nothing to set up

void ReportSetup::arm(const QStringList &, bool) {}
ReportSetup::Session::~Session() = default;
void ReportSetup::window(QQmlEngine &, Settings &) {}

#endif
