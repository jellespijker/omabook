#pragma once

#include <QProcess>
#include <QString>

// Why a process that should be running isn't, or isn't ready: what state it is
// in, how it ended and what it said (#340).
[[nodiscard]] inline QString howItIs(QProcess &process) {
    using namespace Qt::StringLiterals;
    QString state;
    if (process.state() == QProcess::Running)
        state = u"running, but not ready"_s;
    else if (process.state() == QProcess::Starting)
        state = u"still starting"_s;
    else if (process.error() == QProcess::FailedToStart)
        state = u"it couldn't be started"_s;
    else if (process.exitStatus() == QProcess::CrashExit)
        state = u"it was killed by signal %1"_s.arg(process.exitCode());
    else
        state = u"it ended with status %1"_s.arg(process.exitCode());
    return u"%1 (%2). It said: %3"_s.arg(state, process.errorString(), QString::fromUtf8(process.readAll()));
}
