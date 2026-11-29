#pragma once

#include <QStringList>

class QQmlEngine;
class Settings;

// How the program reports (#16): armed first of all, before there is an
// application to crash, and only where reports are on (reportconfig.h). The
// hub reports nothing (ADR 0017).
namespace ReportSetup {

// Reads whether reports are on and, if they are, watches from here on.
// `given` are the arguments, `command` whether they name one.
void arm(const QStringList &given, bool command);

// For as long as the application is there: a command sends what waits as it
// ends, waiting no longer than a moment for it.
class Session {
public:
    explicit Session(bool command) : m_command(command) {}
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;
    Session(Session &&) = delete;
    Session &operator=(Session &&) = delete;
    ~Session();

private:
    bool m_command;
};

// The window's: what its settings and its note at the first start show
// ("reportsDesk" to the views), following the choice made there or elsewhere.
void window(QQmlEngine &engine, Settings &settings);

} // namespace ReportSetup
