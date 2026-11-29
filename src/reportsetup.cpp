#include "reportsetup.h"

#ifdef OMABOOK_REPORTS

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlContext>
#include <QQmlEngine>
#include <QTimer>
#include <chrono>
#include <memory>
#include <print>
#include <unistd.h>

#include "reportdesk.h"
#include "reportlaunch.h"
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

// This start of the program, from when it is armed; there for the window's
// desk too, which may turn the reports on again while it runs.
[[nodiscard]] std::unique_ptr<Reports::Launch> &launch() {
    static std::unique_ptr<Reports::Launch> launch;
    return launch;
}

} // namespace

void ReportSetup::arm(const QStringList &given, bool command) {
    const QString configFile = Settings::defaultFile();
    launch() = std::make_unique<Reports::Launch>(
        Reports::Ground{.build = Reports::thisBuild(),
                        .configFile = configFile,
                        .environment = Reports::asStarted(),
                        .folder = Reports::Store::usualFolder(),
                        .place = [configFile] { return ReportScrub::here(libraries(configFile), shippedPlugins()); },
                        .transport = {}},
        Reports::programOf(given, command));
    launch()->start();
}

ReportSetup::Session::~Session() {
    if (!launch())
        return;
    // What is told is told on standard error, and only to someone at a terminal.
    if (const QString note = launch()->end(m_command && ::isatty(STDERR_FILENO) == 1); !note.isEmpty())
        std::println(stderr, "{}", note.toStdString());
}

void ReportSetup::window(QQmlEngine &engine, Settings &settings) {
    const auto apply = [](bool on) {
        if (!on) {
            Reports::stop();
            return;
        }
        if (launch())
            launch()->start();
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
    // A note shown and left unanswered counts as told once the window closes.
    QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, desk, &ReportDesk::ending);
    // Once the window is up, what waits from before is sent.
    QTimer::singleShot(2s, desk, [] { Reports::deliver(); });
}

#else // a build without reports (ADR 0017): nothing to set up

void ReportSetup::arm(const QStringList &, bool) {}
ReportSetup::Session::~Session() = default;
void ReportSetup::window(QQmlEngine &, Settings &) {}

#endif
