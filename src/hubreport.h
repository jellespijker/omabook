#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <chrono>
#include <expected>
#include <functional>
#include <map>
#include <span>

#include "failure.h"
#include "hubobservers.h"
#include "hubwork.h"

class HubKeeper;
class HubRequests;
class Library;
class SnapshotHealth;

// The report a hub gives its observers (#335, ADR 0019; its shape is in
// docs/hub-report.md): how the hub, its work and its backups stand, over all
// its libraries, and the owner's reading in the one library the observer was
// added with. The daemon makes it, as it alone reads the libraries (ADR 0013),
// asked over its socket and by nothing else (no computer's session hands it on):
//
//   {"request": "report", "observer": "SHA256:...", "cover": <64 hex digits, or none>}
//     → {"report": {...}}, or {"refused": "not-an-observer" | "too-often", "retry_after": <seconds>}
//
// What leaves is a list of allowed fields, built here: numbers, times, and
// codes (ADR 0005), never a sentence, a path, or a library's or destination's
// name. A book of a kind a plugin keeps private (PrivateBooks), shared or not,
// is left out of everything: the current book, the days, the counts, the goal,
// the work and its failures; a kind any of the hub's libraries knows counts in
// all of them. A book the hub can't find any more is left out of the work too,
// as it can't be told whether it was private. Titles and the current book's
// cover go only to an observer added with them.
//
// A report is made once in `fresh` for each library and choice of titles, and
// an observer is answered at most `asksPerMinute` times a minute.
class HubReport {
public:
    // The report's shape: raised when a field changes its meaning or goes.
    static constexpr int version = 1;
    static constexpr std::chrono::seconds fresh{30};
    static constexpr int asksPerMinute = 10;
    // How long a failure is told as recent, and how many at most.
    static constexpr std::chrono::days recent{7};
    static constexpr qsizetype mostFailures = 10;
    // The cover's thumbnail fits in this, and is at most this long.
    static constexpr int coverWidth = 240, coverHeight = 360;
    static constexpr qsizetype coverBytes = qsizetype{48} * 1024;

    struct Sources {
        HubObservers observers;
        std::function<HubWork::Standing()> work;
        std::reference_wrapper<const SnapshotHealth> health; // outlives this
        std::function<QDateTime()> now = [] { return QDateTime::currentDateTime(); };
    };

    explicit HubReport(Sources sources) : m_sources(std::move(sources)) {}

    // Adds the request `report` to `requests`, answered by this, which outlives them.
    void addTo(HubRequests &requests);

    [[nodiscard]] std::expected<QJsonObject, Failure> answer(const QJsonObject &asked, HubKeeper &keeper);

    // The envelope every report has: its version, when it was made, and the
    // hub's Omabook and how its daemon stands ("running", "down",
    // "not-answering").
    [[nodiscard]] static QJsonObject envelope(const QString &daemon, const QDateTime &now);

private:
    struct Made {
        QDateTime at;
        QJsonObject report;
    };

    // How long until `observer` may ask again; none when it may now, which counts as asked.
    [[nodiscard]] std::chrono::seconds wait(const QString &observer, const QDateTime &now);
    [[nodiscard]] std::expected<QJsonObject, Failure> made(const HubObservers::Observer &observer, HubKeeper &keeper, const QDateTime &now);

    Sources m_sources;
    std::map<QString, Made> m_made;              // by library and whether with titles
    std::map<QString, QList<QDateTime>> m_asked; // by observer, the last minute's
};
