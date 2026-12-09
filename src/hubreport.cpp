#include "hubreport.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonValue>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <map>
#include <optional>
#include <utility>

#include "hubkeeper.h"
#include "hubreportreading.h"
#include "hubrequests.h"
#include "library.h"
#include "privatebooks.h"
#include "snapshotforgetting.h"
#include "snapshothealth.h"
#include "snapshots.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

constexpr auto window = std::chrono::seconds(60);

// One of the hub's libraries, and the books of it that nothing is told of.
struct Shelf {
    const Library *library = nullptr;
    QSet<qint64> hidden; // of a private kind
    QSet<qint64> told;   // all the others it has
};
using Shelves = std::map<QString, Shelf>; // by the library's name

// Every library with its books sorted into the two: a kind any of them knows
// as private is private in each, as it may be said in one and not yet another.
[[nodiscard]] Shelves shelved(std::span<Library *const> libraries) {
    QStringList formats;
    for (const Library *library : libraries)
        for (const PrivateBooks::Kind &kind : PrivateBooks::kinds(*library))
            formats << kind.format;
    Shelves shelves;
    for (const Library *library : libraries) {
        Shelf shelf{.library = library, .hidden = {}, .told = {}};
        for (const Book &book : library->books()) {
            const bool kept = std::ranges::any_of(formats, [&book](const QString &format) { return book.formats.contains(format); });
            (kept ? shelf.hidden : shelf.told).insert(book.id);
        }
        shelves.emplace(QFileInfo(library->root()).fileName(), std::move(shelf));
    }
    return shelves;
}

// Whether the work on this book may be told: it is there, and not private.
[[nodiscard]] bool told(const Shelves &shelves, const QString &library, qint64 book) {
    const auto shelf = shelves.find(library);
    return shelf != shelves.end() && shelf->second.told.contains(book);
}

[[nodiscard]] QJsonObject workJson(const HubWork::Standing &work, const Shelves &shelves, bool titles) {
    const auto waiting =
        std::ranges::count_if(work.waiting, [&shelves](const HubWork::Subject &job) { return told(shelves, job.library, job.book); });
    QJsonObject json{{"state", work.unavailable ? "unavailable" : "idle"}, {"waiting", static_cast<qint64>(waiting)}};
    if (work.running && told(shelves, work.running->job.library, work.running->job.book)) {
        json.insert("state"_L1, u"running"_s);
        json.insert("kind"_L1, u"graph"_s);
        json.insert("done"_L1, work.running->done);
        json.insert("total"_L1, work.running->total);
        if (titles)
            json.insert("title"_L1, work.running->job.title);
    }
    return json;
}

[[nodiscard]] QJsonArray failuresJson(QList<HubWorkLog::Kept> failed, const Shelves &shelves, bool titles, const QDateTime &now) {
    const QDateTime since = now.addSecs(-std::chrono::duration_cast<std::chrono::seconds>(HubReport::recent).count());
    std::ranges::sort(failed, std::ranges::greater{}, &HubWorkLog::Kept::at);
    QJsonArray json;
    for (const HubWorkLog::Kept &kept : std::as_const(failed)) {
        const auto shelf = shelves.find(kept.library);
        if (json.size() >= HubReport::mostFailures || kept.at < since || shelf == shelves.end()
            || !shelf->second.told.contains(Spaces::localId(*shelf->second.library, u"book"_s, kept.id)))
            continue;
        // A code's name and nothing else of the failure: its words name books and files.
        static const QRegularExpression name(u"^[A-Za-z0-9]{1,64}$"_s);
        QJsonObject failure{{"kind", "graph"},
                            {"code", name.match(kept.code).hasMatch() ? kept.code : u"Unknown"_s},
                            {"at", kept.at.toUTC().toString(Qt::ISODate)}};
        if (titles)
            failure.insert("title"_L1, kept.title);
        json.append(failure);
    }
    return json;
}

// The forgets of snapshots not done everywhere yet (#438): at each place, how
// many are still to go there, and its kind of place, never its name.
[[nodiscard]] QJsonArray unfinishedJson(const SnapshotHealth &health, const std::map<QString, QString> &media) {
    QJsonArray unfinished;
    if (!health.chosen())
        return unfinished;
    for (const SnapshotForgetting::AtPlace &at : SnapshotForgetting(health.place(), {}).unfinished()) {
        const auto medium = media.find(at.place == SnapshotForgetting::here ? QString() : at.place);
        unfinished.append(QJsonObject{{"medium", medium == media.end() ? QJsonValue() : QJsonValue(medium->second)},
                                      {"snapshots", static_cast<qint64>(at.snapshots.size())}});
    }
    return unfinished;
}

// The snapshots over all libraries: when the newest was taken, and each kind of
// warning standing, with what kind of place it is of.
[[nodiscard]] QJsonObject backupsJson(const SnapshotHealth &health, const Shelves &shelves, const QDateTime &now) {
    QList<std::pair<QString, QString>> libraries;
    for (const auto &[name, shelf] : shelves)
        libraries.append({Snapshots::libraryTag(*shelf.library), name});
    QDateTime last;
    std::map<QString, QString> media; // by the repository's name, never told
    if (health.chosen())
        for (const SnapshotWarnings::Repository &repository : health.repositories()) {
            media.insert_or_assign(repository.name, SnapshotWarnings::mediumName(repository.medium));
            if (repository.medium == SnapshotWarnings::Medium::Own)
                for (const auto &[tag, at] : repository.newest)
                    last = std::max(last, at);
        }
    QJsonArray warnings;
    for (const SnapshotWarnings::Warning &warning : health.standing(libraries, now)) {
        const auto medium = media.find(warning.repository);
        const QJsonObject json{{"kind", SnapshotWarnings::kindName(warning.kind)},
                               {"medium", medium == media.end() ? QJsonValue() : QJsonValue(medium->second)}};
        if (!warnings.contains(json))
            warnings.append(json);
    }
    return {{"set_up", health.chosen()},
            {"last_snapshot", last.isValid() ? QJsonValue(last.toUTC().toString(Qt::ISODate)) : QJsonValue()},
            {"warnings", warnings},
            {"unfinished_forgets", unfinishedJson(health, media)}};
}

} // namespace

QJsonObject HubReport::envelope(const QString &daemon, const QDateTime &now) {
    return {{"report", version},
            {"generated", now.toUTC().toString(Qt::ISODate)},
            {"hub", QJsonObject{{"version", QString::fromLatin1(OMABOOK_VERSION)}, {"daemon", daemon}}}};
}

void HubReport::addTo(HubRequests &requests) {
    requests.add(u"report"_s, [this](const QJsonObject &asked, HubKeeper &keeper) { return answer(asked, keeper); });
}

std::chrono::seconds HubReport::wait(const QString &observer, const QDateTime &now) {
    QList<QDateTime> &asked = m_asked[observer];
    // Those of the last minute; a clock set back forgets them rather than holding the observer off.
    asked.removeIf([&now](const QDateTime &at) { return at > now || at.secsTo(now) >= window.count(); });
    if (asked.size() >= asksPerMinute)
        return window - std::chrono::seconds(asked.first().secsTo(now));
    asked << now;
    return std::chrono::seconds::zero();
}

std::expected<QJsonObject, Failure> HubReport::answer(const QJsonObject &asked, HubKeeper &keeper) {
    // What the observer may see is what it was added with, never what is asked.
    const auto observer = m_sources.observers.byFingerprint(asked.value("observer"_L1).toString());
    if (!observer)
        return QJsonObject{{"refused", "not-an-observer"}};
    const QDateTime now = m_sources.now();
    if (const auto held = wait(observer->fingerprint, now); held > std::chrono::seconds::zero())
        return QJsonObject{{"refused", "too-often"}, {"retry_after", static_cast<qint64>(held.count())}};
    auto report = made(*observer, keeper, now);
    if (!report)
        return std::unexpected(report.error());
    // The cover the observer has already is not sent again.
    QJsonObject reading = report->value("reading"_L1).toObject();
    QJsonObject current = reading.value("current"_L1).toObject();
    QJsonObject cover = current.value("cover"_L1).toObject();
    if (!cover.isEmpty() && cover.value("id"_L1).toString() == asked.value("cover"_L1).toString()) {
        cover.remove("data"_L1);
        current.insert("cover"_L1, cover);
        reading.insert("current"_L1, current);
        report->insert("reading"_L1, reading);
    }
    return QJsonObject{{"report", *report}};
}

std::expected<QJsonObject, Failure> HubReport::made(const HubObservers::Observer &observer, HubKeeper &keeper, const QDateTime &now) {
    const QString key = (observer.titles ? u"titles/"_s : u"plain/"_s) + observer.library;
    if (const auto kept = m_made.find(key); kept != m_made.end() && kept->second.at <= now && kept->second.at.secsTo(now) < fresh.count()
                                            && kept->second.at.date() == now.date())
        return kept->second.report;
    QJsonObject report = envelope(u"running"_s, now);
    const auto read = keeper.whole([&](std::span<Library *const> libraries) -> std::expected<void, Failure> {
        const Shelves shelves = shelved(libraries);
        const HubWork::Standing work = m_sources.work();
        report.insert("work"_L1, workJson(work, shelves, observer.titles));
        report.insert("failures"_L1, failuresJson(work.failed, shelves, observer.titles, now));
        report.insert("backups"_L1, backupsJson(m_sources.health, shelves, now));
        const auto chosen = shelves.find(observer.library);
        report.insert("reading"_L1,
                      chosen == shelves.end()
                          ? QJsonObject{{"available", false}}
                          : HubReportReading::of(*chosen->second.library,
                                                 {.today = now.date(), .hidden = chosen->second.hidden, .titles = observer.titles}));
        return {};
    });
    if (!read)
        return std::unexpected(read.error());
    m_made.insert_or_assign(key, Made{.at = now, .report = report});
    return report;
}
