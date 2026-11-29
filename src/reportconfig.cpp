#include "reportconfig.h"

#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>
#include <array>

using namespace Qt::StringLiterals;

// Given to this one file by CMakeLists.txt; empty in a build that was given none.
#ifndef OMABOOK_SENTRY_DSN
#define OMABOOK_SENTRY_DSN ""
#endif
#ifndef OMABOOK_SENTRY_ENVIRONMENT
#define OMABOOK_SENTRY_ENVIRONMENT ""
#endif
#ifndef OMABOOK_SENTRY_RELEASE
#define OMABOOK_SENTRY_RELEASE ""
#endif

namespace {

// Set to anything but nothing or "0".
[[nodiscard]] bool asked(const QProcessEnvironment &environment, const QString &name) {
    const QString value = environment.value(name);
    return !value.isEmpty() && value != "0"_L1;
}

[[nodiscard]] bool testRun(const QProcessEnvironment &environment) {
    constexpr std::array runners{"CTEST_INTERACTIVE_DEBUG_MODE"_L1, "QTEST_FUNCTION_TIMEOUT"_L1, "CI"_L1};
    const QString platform = environment.value(u"QT_QPA_PLATFORM"_s).section(u':', 0, 0);
    return platform == "offscreen"_L1 || platform == "minimal"_L1 || QStandardPaths::isTestModeEnabled()
           || std::ranges::any_of(runners, [&environment](const auto name) { return environment.contains(QString(name)); });
}

} // namespace

QProcessEnvironment Reports::asStarted() {
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    if (const QString desktop = environment.value(u"OMABOOK_DESKTOP_QPA"_s); !desktop.isEmpty())
        environment.insert(u"QT_QPA_PLATFORM"_s, desktop == "-"_L1 ? QString() : desktop);
    return environment;
}

std::optional<Reports::Address> Reports::parseDsn(const QString &dsn) {
    // Matched whole, so nothing a URL parser would read some other way gets by.
    static const QRegularExpression shape(uR"(\Ahttps://([0-9A-Za-z]+)@((?:[0-9a-z-]+\.)+ingest\.de\.sentry\.io)/([0-9]+)\z)"_s);
    const QRegularExpressionMatch match = shape.match(dsn);
    if (!match.hasMatch())
        return std::nullopt;
    return Address{.key = match.captured(1).toLatin1(),
                   .envelope = QUrl(u"https://%1/api/%2/envelope/"_s.arg(match.captured(2), match.captured(3)))};
}

Reports::Build Reports::thisBuild() {
    Build build{.dsn = QStringLiteral(OMABOOK_SENTRY_DSN),
                .environment = QStringLiteral(OMABOOK_SENTRY_ENVIRONMENT),
                .release = QStringLiteral(OMABOOK_SENTRY_RELEASE)};
    if (build.environment.isEmpty())
        build.environment = u"dev"_s;
    if (build.release.isEmpty())
        build.release = u"omabook@" OMABOOK_VERSION ""_s;
    return build;
}

Reports::Why Reports::decide(const Build &build, const QString &configFile, const QProcessEnvironment &environment) {
    if (asked(environment, u"OMABOOK_NO_REPORTS"_s))
        return Why::NoReportsVariable;
    if (asked(environment, u"DO_NOT_TRACK"_s))
        return Why::DoNotTrack;
    // What can't be read may say no.
    const auto held = config(configFile);
    if (!held)
        return Why::ConfigUnreadable;
    // Anything but true is a no, a "false" written as a word too.
    if (const auto chosen = held->constFind("reports"_L1); chosen != held->constEnd() && !(chosen->isBool() && chosen->toBool()))
        return Why::Config;
    if (build.dsn.isEmpty())
        return Why::NoAddress;
    if (!parseDsn(build.dsn))
        return Why::WrongAddress;
    return testRun(environment) ? Why::TestRun : Why::On;
}

std::optional<QJsonObject> Reports::config(const QString &configFile) {
    if (!QFile::exists(configFile))
        return QJsonObject();
    QFile file(configFile);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject())
        return std::nullopt;
    return document.object();
}

bool Reports::told(const QString &configFile) {
    const auto held = config(configFile);
    return held && held->value("reports_told_starts"_L1).toBool(false);
}
