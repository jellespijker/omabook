#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <expected>
#include <functional>

#include "failure.h"
#include "hubai.h"
#include "hubchanges.h"

class HubRequests;

// What the hub's background work (HubWork, #192) does, as its owner chose:
// whether it works at all, on which of its libraries, and a pause until a time.
struct HubWorkChoice {
    bool on = true;
    QStringList libraries; // those it works on; empty for every one
    QDateTime pausedUntil; // while paused

    [[nodiscard]] bool covers(const QString &library) const { return libraries.isEmpty() || libraries.contains(library); }
    // Whether it works at `now`: on, and not paused.
    [[nodiscard]] bool runs(const QDateTime &now) const { return on && !(pausedUntil.isValid() && pausedUntil > now); }
    // {"on", "libraries", "paused_until" (while paused)}.
    [[nodiscard]] QJsonObject toJson(const QDateTime &now) const;
};

// The choices of the hub's background work, as its owner's computers see and
// set them (#329, ADR 0023), kept in the hub's state (work-choice.json):
//   {"request": "work-set", "on", "libraries": [names], "pause_hours": 1 to 720, or 0 to go on,
//    "confirm": {"books"}}, any of them left out staying as it was.
// Where the hub's AI sends its work to someone else's computer and the change
// sets it working on more books than it was, it is made only with "confirm"
// naming at least as many as would wait; without, {"applied": false,
// "confirm": {"books", "requests", "characters", "to"}} says what would be
// sent, and nothing changed. Each change is recorded with the computer that
// asked for it before it is made (work-changes.json).
class HubWorkChoices {
public:
    struct Parts {
        QString state;    // the hub's state folder
        QString settings; // its config.json: where its AI sends the work
        std::function<QStringList()> libraries;
        // What would wait under a choice, and about how much it sends.
        std::function<std::expected<HubAi::Waiting, Failure>(const HubWorkChoice &)> waiting;
        std::function<void()> changed; // the work goes on by the new choice
    };

    static constexpr int longestPause = 24 * 30; // hours

    explicit HubWorkChoices(Parts parts);

    [[nodiscard]] HubWorkChoice current() const;
    // The choice as toJson() has it, with "changes" (the latest, the newest first).
    [[nodiscard]] QJsonObject status() const;
    [[nodiscard]] std::expected<QJsonObject, Failure> set(const QJsonObject &asked);
    // "work-set"; "work" says the choice (HubWork::status).
    void addTo(HubRequests &requests);

private:
    [[nodiscard]] std::expected<HubWorkChoice, Failure> read(const QJsonObject &asked) const;
    [[nodiscard]] std::expected<void, Failure> write(const HubWorkChoice &choice) const;
    // What asks for a yes before `choice` is made: nothing, where it sends nothing more to someone else's computer.
    [[nodiscard]] std::expected<QJsonObject, Failure> toConfirm(const HubWorkChoice &choice, qint64 confirmed) const;

    Parts m_parts;
    QString m_file;
    HubChanges m_changes;
};
