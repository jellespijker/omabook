#include "hubbackups.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QtGlobal>

#include "hubschedule.h"
#include "log.h"
#include "snapshotdestinations.h"
#include "snapshotretention.h"
#include "snapshots.h"

using namespace Qt::StringLiterals;
using Code = Failure::Code;

namespace {

// How many of the changes the status tells of.
constexpr qsizetype told = 5;
constexpr int hoursInADay = 24;

// The kinds of place away from home a computer may name: never a local folder (local:) or one that needs a file of the hub's.
[[nodiscard]] const QStringList &awayPrefixes() {
    static const QStringList prefixes{u"sftp:"_s, u"rest:"_s, u"s3:"_s, u"b2:"_s, u"azure:"_s, u"rclone:"_s, u"hub:"_s};
    return prefixes;
}

[[nodiscard]] QString hourFile(const QString &state) { return QDir(state).filePath(u"backup-hour.json"_s); }

[[nodiscard]] std::expected<void, Failure> onlyThese(const QJsonObject &asked, const QStringList &fields) {
    for (const QString &field : asked.keys())
        if (field != "request"_L1 && field != "computer"_L1 && !fields.contains(field))
            return std::unexpected(Failure(Code::HubSetField, {field.left(32)}));
    return {};
}

[[nodiscard]] bool within(const QString &path, const QString &folder) {
    const QString clean = QDir::cleanPath(path);
    return QDir::isAbsolutePath(path) && clean.startsWith(QDir::cleanPath(folder) + u'/') && !path.contains(u"/../"_s)
           && !path.endsWith(u"/.."_s);
}

// Where a destination given from a computer may be: a folder on the hub's second disk, or a place away it reaches.
[[nodiscard]] std::expected<void, Failure> placeAllowed(const QString &location) {
    if (std::ranges::any_of(awayPrefixes(), [&location](const QString &prefix) { return location.startsWith(prefix); }))
        return {};
    if (!QDir::isAbsolutePath(location) && location.contains(u':'))
        return std::unexpected(Failure(Code::HubSetField, {u"location"_s}));
    if (!within(location, HubBackups::disks()))
        return std::unexpected(Failure(Code::HubDestinationOutside, {HubBackups::disks()}));
    return {};
}

[[nodiscard]] QJsonObject outcomeOf(const HubSchedule &schedule, const QString &job) {
    QJsonObject json{{"due", schedule.due(job).toString(Qt::ISODate)}};
    if (const auto outcome = schedule.outcome(job)) {
        json.insert("ran"_L1, outcome->ran.toString(Qt::ISODate));
        json.insert("done"_L1, outcome->done);
        json.insert("said"_L1, outcome->said);
    }
    return json;
}

} // namespace

HubBackups::HubBackups(Parts parts) : m_parts(std::move(parts)), m_changes(QDir(m_parts.state).filePath(u"backup-changes.json"_s)) {}

QString HubBackups::disks() {
    const QString set = qEnvironmentVariable("OMABOOK_HUB_DESTINATIONS");
    return set.isEmpty() ? u"/destinations"_s : QDir::cleanPath(set);
}

const QStringList &HubBackups::credentialNames() {
    static const QStringList names{u"AWS_ACCESS_KEY_ID"_s, u"AWS_SECRET_ACCESS_KEY"_s, u"AWS_SESSION_TOKEN"_s,   u"AWS_DEFAULT_REGION"_s,
                                   u"B2_ACCOUNT_ID"_s,     u"B2_ACCOUNT_KEY"_s,        u"AZURE_ACCOUNT_NAME"_s,  u"AZURE_ACCOUNT_KEY"_s,
                                   u"AZURE_ACCOUNT_SAS"_s, u"RESTIC_REST_USERNAME"_s,  u"RESTIC_REST_PASSWORD"_s};
    return names;
}

int HubBackups::hourIn(const QString &state) {
    QFile file(hourFile(state));
    const QJsonValue hour =
        file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object().value("hour"_L1) : QJsonValue();
    return hour.isDouble() && hour.toInt(-1) >= 0 && hour.toInt(-1) < hoursInADay ? hour.toInt() : SnapshotRetention::nightHour;
}

std::expected<void, Failure> HubBackups::record(const QJsonObject &asked, const QJsonObject &change) const {
    return m_changes.record(asked.value("computer"_L1).toString(u"this hub"_s), change);
}

QJsonObject HubBackups::status() const {
    const Snapshots &snapshots = m_parts.snapshots.get();
    const SnapshotDestinations &destinations = m_parts.destinations.get();
    QJsonArray kept;
    for (const SnapshotDestination &destination : destinations.list())
        kept.append(destinations.json(destination));
    QJsonObject jobs;
    for (const QString &job : {u"snapshot"_s, u"destinations"_s, u"check"_s, u"check-data"_s})
        jobs.insert(job, outcomeOf(m_parts.schedule.get(), job));
    return {{"set_up", snapshots.ready()},
            {"repository", snapshots.place().repository.location},
            {"hour", hourIn(m_parts.state)},
            {"jobs", jobs},
            {"destinations", kept},
            {"backed_up", destinations.backedUp()},
            {"disks", disks()},
            {"changes", m_changes.latest(told)}};
}

std::expected<QJsonObject, Failure> HubBackups::setUp(const QJsonObject &asked) {
    if (const auto only = onlyThese(asked, {}); !only)
        return std::unexpected(only.error());
    Snapshots &snapshots = m_parts.snapshots.get();
    if (snapshots.ready())
        return std::unexpected(Failure(Code::SnapshotsSetUpAlready, {snapshots.place().repository.location}));
    if (const auto recorded = record(asked, {{"set_up", true}}); !recorded)
        return std::unexpected(recorded.error());
    // In the hub's state, which is kept: a computer names no folder of the hub's.
    const auto key = snapshots.setUp(QDir(m_parts.state).filePath(u"repository"_s));
    if (!key)
        return std::unexpected(key.error());
    m_parts.destinations.get().follow(snapshots.place());
    qCInfo(lcHub).noquote() << asked.value("computer"_L1).toString(u"This hub"_s) << "set up the hub's snapshots in"
                            << snapshots.place().repository.location << "(the recovery key went to it alone).";
    QJsonObject answer = status();
    answer.insert("recovery_key"_L1, *key);
    return answer;
}

std::expected<QJsonObject, Failure> HubBackups::addDestination(const QJsonObject &asked) {
    if (const auto only = onlyThese(asked, {u"name"_s, u"location"_s, u"credentials"_s}); !only)
        return std::unexpected(only.error());
    const QString location = asked.value("location"_L1).toString();
    if (const auto allowed = placeAllowed(location); !allowed)
        return std::unexpected(allowed.error());
    const QJsonObject given = asked.value("credentials"_L1).toObject();
    QList<std::pair<QString, QByteArray>> credentials;
    for (const QString &name : given.keys()) {
        if (!credentialNames().contains(name) || !given.value(name).isString())
            return std::unexpected(Failure(Code::HubSetField, {u"credentials"_s}));
        credentials.append({name, given.value(name).toString().toUtf8()});
    }
    const SnapshotDestination destination{.name = asked.value("name"_L1).toString(), .location = location, .credentials = given.keys()};
    // The names of the credentials are recorded, never their values.
    if (const auto recorded = record(
            asked,
            {{"destination_added", destination.name}, {"location", location}, {"credentials", QJsonArray::fromStringList(given.keys())}});
        !recorded)
        return std::unexpected(recorded.error());
    const auto key = m_parts.destinations.get().add(destination, credentials);
    if (!key)
        return std::unexpected(key.error());
    qCInfo(lcHub).noquote() << asked.value("computer"_L1).toString(u"This hub"_s) << "added the destination" << destination.name << "at"
                            << location << "(its recovery key went to it alone).";
    QJsonObject answer = status();
    answer.insert("recovery_key"_L1, *key);
    return answer;
}

std::expected<QJsonObject, Failure> HubBackups::removeDestination(const QJsonObject &asked) {
    if (const auto only = onlyThese(asked, {u"name"_s}); !only)
        return std::unexpected(only.error());
    const QString name = asked.value("name"_L1).toString();
    if (!m_parts.destinations.get().find(name))
        return std::unexpected(Failure(Code::DestinationUnknown, {name.left(64)}));
    if (const auto recorded = record(asked, {{"destination_removed", name}}); !recorded)
        return std::unexpected(recorded.error());
    if (const auto removed = m_parts.destinations.get().remove(name); !removed)
        return std::unexpected(removed.error());
    qCInfo(lcHub).noquote() << asked.value("computer"_L1).toString(u"This hub"_s) << "removed the destination" << name;
    return status();
}

std::expected<QJsonObject, Failure> HubBackups::setHour(const QJsonObject &asked) {
    if (const auto only = onlyThese(asked, {u"hour"_s}); !only)
        return std::unexpected(only.error());
    const QJsonValue hour = asked.value("hour"_L1);
    if (!hour.isDouble() || hour.toDouble() != hour.toInt(-1) || hour.toInt(-1) < 0 || hour.toInt(-1) >= hoursInADay)
        return std::unexpected(Failure(Code::HubSetField, {u"hour"_s}));
    if (const auto recorded = record(asked, {{"hour", hour.toInt()}}); !recorded)
        return std::unexpected(recorded.error());
    QSaveFile file(hourFile(m_parts.state));
    if (!QDir().mkpath(m_parts.state) || !file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument(QJsonObject{{"hour", hour.toInt()}}).toJson()) < 0 || !file.commit())
        return std::unexpected(Failure(Code::HubChangeUnrecorded, {hourFile(m_parts.state)}));
    m_parts.retime(hour.toInt());
    return status();
}

std::expected<QJsonObject, Failure> HubBackups::restore(const QJsonObject &asked, HubKeeper &keeper) {
    if (const auto only = onlyThese(asked, {u"library"_s, u"snapshot"_s, u"book"_s, u"parts"_s, u"confirmed"_s}); !only)
        return std::unexpected(only.error());
    // A book is put back only after the person saw what would change, and said yes.
    if (asked.value("confirmed"_L1) != QJsonValue(true))
        return std::unexpected(Failure(Code::HubSetField, {u"confirmed"_s}));
    if (const auto recorded = record(asked, {{"restored", asked.value("book"_L1)},
                                             {"library", asked.value("library"_L1)},
                                             {"snapshot", asked.value("snapshot"_L1)},
                                             {"parts", asked.value("parts"_L1)}});
        !recorded)
        return std::unexpected(recorded.error());
    return m_parts.restore(asked, keeper);
}

void HubBackups::addTo(HubRequests &requests) {
    requests.add(u"backups"_s, [this](const QJsonObject &, HubKeeper &) -> std::expected<QJsonObject, Failure> { return status(); });
    requests.add(u"backup-setup"_s, [this](const QJsonObject &asked, HubKeeper &) { return setUp(asked); });
    requests.add(u"destination-add"_s, [this](const QJsonObject &asked, HubKeeper &) { return addDestination(asked); });
    requests.add(u"destination-remove"_s, [this](const QJsonObject &asked, HubKeeper &) { return removeDestination(asked); });
    requests.add(u"backup-hour"_s, [this](const QJsonObject &asked, HubKeeper &) { return setHour(asked); });
    requests.add(u"backup-snapshots"_s, m_parts.listed);
    requests.add(u"backup-diff"_s, m_parts.diffed);
    requests.add(u"backup-restore"_s, [this](const QJsonObject &asked, HubKeeper &keeper) { return restore(asked, keeper); });
}
