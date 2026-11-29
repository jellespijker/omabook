#pragma once

#include <QObject>
#include <QProcessEnvironment>
#include <QString>
#include <functional>

#include "reportconfig.h"

class Settings;

// What the window shows of the reports (#18): the note at the first start,
// and in the settings the switch, the last report and the install's id.
class ReportDesk : public QObject {
    Q_OBJECT
    // Whether this build has an address to send reports to. Without one it sends
    // none, and the window offers nothing to switch.
    Q_PROPERTY(bool available READ available CONSTANT)
    // Why reports are off although the switch is on: said by the environment, in words; empty otherwise.
    Q_PROPERTY(QString heldOff READ heldOff NOTIFY changed)
    // Whether it is still to be said what is sent: this run sends nothing then.
    Q_PROPERTY(bool noticeOffered READ noticeOffered NOTIFY changed)

public:
    struct Ground {
        Reports::Build build;
        QString configFile;
        QProcessEnvironment environment;
        QString folder; // the reports' own
        // Starts reporting and sends what waits, or stops and forgets it.
        std::function<void(bool on)> apply;
    };
    ReportDesk(Settings *settings, Ground ground, QObject *parent = nullptr);

    [[nodiscard]] bool available() const;
    [[nodiscard]] QString heldOff() const;
    [[nodiscard]] bool noticeOffered() const;

    // The note is before the person.
    Q_INVOKABLE void shown() { m_shown = true; }
    // The window is closing: a note it showed has told them.
    void ending();

    // The note's answer: it was said what is sent, and reports are as chosen.
    Q_INVOKABLE void answer(bool send);
    // Exactly what the last report held; empty before the first.
    Q_INVOKABLE QString lastReport() const;
    Q_INVOKABLE void resetId() const;

signals:
    void changed();

private:
    [[nodiscard]] Reports::Why why() const;
    void follow();

    Settings *m_settings;
    Ground m_ground;
    bool m_on = false;
    bool m_shown = false;
};
