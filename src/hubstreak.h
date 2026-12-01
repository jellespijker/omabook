#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <chrono>
#include <optional>

#include "failure.h"

// When the hub's background work stops (#329): jobs failing one after another
// for the same reason, a reason that is the hub's rather than one book's (no AI
// server answering, a refused key, no such model), would fail for every book
// left. After `attempts` of them no more are started: the stop is said once,
// with why and what to do, and kept in the hub's state (work-stopped.json). One
// job is tried again every `probe`, so a server that is back is found by
// itself; the work goes on at once when one succeeds, when the hub's settings
// change, or when a person says to try again.
class HubStreak {
public:
    static constexpr int attempts = 3;
    static constexpr std::chrono::hours probe{6};

    // Why no more jobs are started.
    struct Stop {
        QString code;      // the failure's (Failure::codeName)
        QStringList words; // its arguments, for a computer to word in its own language
        QString said;      // why, in English
        QDateTime since;   // when it stopped
        QDateTime tried;   // when it last failed that way
    };

    // Whether a failure of this code says that jobs would go on failing, whatever the book.
    [[nodiscard]] static bool stopsAll(Failure::Code code);
    // Whether it may be the one book's: a book failing so `attempts` times is left alone.
    [[nodiscard]] static bool mayBeTheBooks(Failure::Code code);

    // Reads what `file` keeps.
    explicit HubStreak(QString file);

    // A job failed: true when this stops the work, or gives a stopped one another reason.
    [[nodiscard]] bool failed(const Failure &why, const QByteArray &settings, const QDateTime &now);
    // A job went through: whatever was counted or stopped is over. The code it was stopped by, if it was.
    std::optional<QString> succeeded();
    // The work goes on: a person said so, or the settings changed.
    void resume();
    // Whether the settings (a digest of them) aren't those it stopped with.
    [[nodiscard]] bool settingsChanged(const QByteArray &settings) const;
    // Whether a job may be started now: not stopped, or time for one try.
    [[nodiscard]] bool mayStart(const QDateTime &now) const;

    [[nodiscard]] const std::optional<Stop> &stopped() const noexcept { return m_stop; }
    // {"code", "words", "said", "since", "next": when one job is tried again}; empty while it isn't stopped.
    [[nodiscard]] QJsonObject toJson() const;

    // What a computer makes of that, worded in its own language: why, and what
    // to do about it. A code it doesn't know (a newer hub's) is told in the hub's words.
    struct Told {
        QString why, todo;
    };
    [[nodiscard]] static Told told(const QJsonObject &stopped);
    // What to do about a failure of this code.
    [[nodiscard]] static Failure advice(Failure::Code code);

private:
    void write() const;

    QString m_file;
    QString m_last; // the code counted
    int m_count = 0;
    QByteArray m_settings;
    std::optional<Stop> m_stop;
};
