#pragma once

#include <QDateTime>
#include <QJsonArray>
#include <QList>
#include <QString>
#include <chrono>
#include <map>
#include <optional>

#include "failure.h"

// What the hub's work has done (#192), a job each by its key, kept in the
// hub's state (work.json): what is not to be done again, what is tried again
// and when, and why one failed: its sentence for the status, and its
// failure's code, which is all of it an observer is told (#335).
class HubWorkLog {
public:
    struct Kept {
        QString library, id, title; // `id` is the book's, the same on every computer
        QString outcome;            // "done", "skipped", "failed" or "cancelled"
        QString said;               // why, in English
        QString code;               // the failure's (Failure::codeName); empty for none, and from before it was kept
        QDateTime at;
    };

    static constexpr std::chrono::hours retry{1};
    // A job cancelled waits this long before it is taken up again.
    static constexpr std::chrono::hours rest{24};

    // Reads what `file` keeps.
    explicit HubWorkLog(QString file);

    // Whether the job of `key` is to be done at `now`.
    [[nodiscard]] bool due(const QString &key, const QDateTime &now) const;
    // Notes how it went, and writes the file.
    void note(const QString &key, Kept kept);

    // The latest `most`, the latest first, as the status tells them.
    [[nodiscard]] QJsonArray latest(qsizetype most) const;
    // Those that failed, in no order.
    [[nodiscard]] QList<Kept> failed() const;

private:
    void write() const;

    QString m_file;
    std::map<QString, Kept> m_kept; // by the job's key
};
