#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QString>
#include <QUrl>
#include <optional>

// Whether crash reports are sent at all, and where to (#13, ADR 0017). Read
// before anything else is set up, so that where the answer is no, nothing of
// the reporting is ever started.
namespace Reports {

// Where reports go, as a Sentry DSN says it.
struct Address {
    QByteArray key;
    QUrl envelope; // where an event is posted to
};

// The address in a DSN of Sentry's EU region,
// https://<key>@<organisation>.ingest.de.sentry.io/<project>; nothing for any
// other, which is never sent to.
[[nodiscard]] std::optional<Address> parseDsn(const QString &dsn);

// What this build was given (ADR 0017); the DSN is empty in all but a release.
struct Build {
    QString dsn;
    QString environment; // "release" or "dev"
    QString release;     // omabook@<version>
};
[[nodiscard]] Build thisBuild();

// Why reports are off, the person's own word first; On when they are not.
enum class Why { On, NoReportsVariable, DoNotTrack, ConfigUnreadable, Config, NoAddress, WrongAddress, TestRun };

// The environment the program was started with: a command draws offscreen
// (main.cpp keeps what was there in OMABOOK_DESKTOP_QPA), a test run is
// started so.
[[nodiscard]] QProcessEnvironment asStarted();

// `environment` is that one.
[[nodiscard]] Why decide(const Build &build, const QString &configFile, const QProcessEnvironment &environment);

// What config.json holds, for what is read before the log is there: nothing
// where it can't be read, an empty object where there is none. It says nothing
// of a mistake, which Settings does once the log can keep it.
[[nodiscard]] std::optional<QJsonObject> config(const QString &configFile);

// Whether the person was told what reports hold, starts among it
// ("reports_told_starts" in config.json): the run that tells sends nothing.
[[nodiscard]] bool told(const QString &configFile);

} // namespace Reports
