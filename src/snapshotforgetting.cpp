#include "snapshotforgetting.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <algorithm>
#include <iterator>
#include <ranges>
#include <utility>

#include "log.h"
#include "snapshotdestinations.h"
#include "snapshotrestore.h"
#include "snapshotturn.h"

using namespace Qt::StringLiterals;

namespace {

// The one snapshot of `kept` whose id begins with `id`: refused when none
// does, or more than one, so a typo never forgets another than was meant.
[[nodiscard]] std::expected<Restic::Snapshot, Failure> only(const QList<Restic::Snapshot> &kept, const QString &id) {
    const auto begins = [&id](const Restic::Snapshot &snapshot) { return snapshot.id.startsWith(id); };
    const auto found = std::ranges::find_if(kept, begins);
    if (found == kept.end())
        return std::unexpected(Failure(Failure::Code::SnapshotForgetUnknown, {id}));
    if (std::ranges::count_if(kept, begins) > 1)
        return std::unexpected(Failure(Failure::Code::SnapshotIdAmbiguous, {id}));
    return *found;
}

// The id of a snapshot of `going` that is the newest of `kept` (oldest
// first) of one of the libraries `inUse`; empty when none is.
[[nodiscard]] QString newestInUse(const QList<Restic::Snapshot> &kept, const QList<Restic::Snapshot> &going, const QStringList &inUse) {
    for (const QString &library : inUse) {
        const auto newest = std::ranges::find_if(std::views::reverse(kept),
                                                 [&library](const Restic::Snapshot &snapshot) { return snapshot.tags.contains(library); });
        if (newest != std::views::reverse(kept).end() && std::ranges::contains(going, newest->id, &Restic::Snapshot::id))
            return newest->id;
    }
    return {};
}

// The same snapshot in another repository: a copy keeps its tags (its library's among them) and its time.
[[nodiscard]] bool same(const Restic::Snapshot &one, const Restic::Snapshot &other) {
    QStringList tags = one.tags;
    QStringList others = other.tags;
    tags.sort();
    others.sort();
    return one.time == other.time && tags == others;
}

// Those of `held` that are one of `chosen`.
[[nodiscard]] QList<Restic::Snapshot> matching(const QList<Restic::Snapshot> &held, const QList<Restic::Snapshot> &chosen) {
    QList<Restic::Snapshot> found;
    for (const Restic::Snapshot &snapshot : held)
        if (std::ranges::any_of(chosen, [&snapshot](const Restic::Snapshot &one) { return same(one, snapshot); }))
            found << snapshot;
    return found;
}

// Forgets those of `chosen` the destination `name` holds, matched there; why not when it isn't reached.
[[nodiscard]] std::expected<void, Failure> forgetMatchedAt(const SnapshotDestinations &destinations, const QString &name,
                                                           const QList<Restic::Snapshot> &chosen) {
    const auto repository = destinations.reach(name);
    if (!repository)
        return std::unexpected(repository.error());
    const auto held = Restic::snapshots(*repository, {u"omabook"_s});
    if (!held)
        return std::unexpected(held.error());
    const QList<Restic::Snapshot> going = matching(*held, chosen);
    if (going.isEmpty())
        return {};
    QStringList ids;
    for (const Restic::Snapshot &snapshot : going)
        ids << snapshot.id;
    return Restic::forget(*repository, ids);
}

// What `chosen` takes at the destination `name`, as the dry run shows it.
[[nodiscard]] SnapshotForgetting::AtPlace planAt(const SnapshotDestinations &destinations, const QString &name,
                                                 const QList<Restic::Snapshot> &chosen) {
    const auto unreached = [&](const Failure &why) {
        return SnapshotForgetting::AtPlace{.place = name, .snapshots = chosen, .unreached = why};
    };
    const auto repository = destinations.reach(name);
    if (!repository)
        return unreached(repository.error());
    const auto held = Restic::snapshots(*repository, {u"omabook"_s});
    if (!held)
        return unreached(held.error());
    return {.place = name, .snapshots = matching(*held, chosen), .unreached = std::nullopt};
}

// Forgets at one place what `at` says: here by their ids, at a destination as they are matched there.
[[nodiscard]] std::expected<void, Failure> forgetThere(const SnapshotPlace &place, const SnapshotDestinations &destinations,
                                                       const SnapshotForgetting::AtPlace &at) {
    if (at.place != SnapshotForgetting::here)
        return forgetMatchedAt(destinations, at.place, at.snapshots);
    QStringList ids;
    for (const Restic::Snapshot &snapshot : at.snapshots)
        ids << snapshot.id;
    return Restic::forget(place.repository, ids);
}

// The unfinished forgets, kept beside the destinations' state: for each place, the snapshots still to go there.
class Unfinished {
public:
    explicit Unfinished(const QString &state) : m_file(state + u"/unfinished-forgets.json"_s) {}

    [[nodiscard]] QList<SnapshotForgetting::AtPlace> read() const {
        QFile in(m_file);
        const QJsonObject places = in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll()).object() : QJsonObject();
        QList<SnapshotForgetting::AtPlace> unfinished;
        for (auto place = places.begin(); place != places.end(); ++place) {
            SnapshotForgetting::AtPlace at{.place = place.key(), .snapshots = {}, .unreached = std::nullopt};
            for (const QJsonValue snapshot : place.value().toArray())
                at.snapshots << snapshotFrom(snapshot.toObject());
            unfinished << at;
        }
        return unfinished;
    }
    // Adds `snapshots` to what is still to go at `place`.
    void keep(const QString &place, const QList<Restic::Snapshot> &snapshots) const {
        QList<SnapshotForgetting::AtPlace> unfinished = read();
        auto at = std::ranges::find(unfinished, place, &SnapshotForgetting::AtPlace::place);
        if (at == unfinished.end()) {
            unfinished.append({.place = place, .snapshots = {}, .unreached = std::nullopt});
            at = std::prev(unfinished.end());
        }
        for (const Restic::Snapshot &snapshot : snapshots)
            if (matching(at->snapshots, {snapshot}).isEmpty())
                at->snapshots << snapshot;
        write(unfinished);
    }
    // Takes `snapshots` off what is still to go at `place`; all of it when none are given.
    void done(const QString &place, const QList<Restic::Snapshot> &snapshots = {}) const {
        QList<SnapshotForgetting::AtPlace> unfinished = read();
        for (SnapshotForgetting::AtPlace &at : unfinished)
            if (at.place == place)
                at.snapshots.removeIf(
                    [&snapshots](const Restic::Snapshot &one) { return snapshots.isEmpty() || !matching(snapshots, {one}).isEmpty(); });
        unfinished.removeIf([](const SnapshotForgetting::AtPlace &at) { return at.snapshots.isEmpty(); });
        write(unfinished);
    }

private:
    [[nodiscard]] static QJsonObject jsonOf(const Restic::Snapshot &snapshot) {
        return {{u"id"_s, snapshot.id},
                {u"time"_s, snapshot.time.toString(Qt::ISODateWithMs)},
                {u"tags"_s, QJsonArray::fromStringList(snapshot.tags)},
                {u"paths"_s, QJsonArray::fromStringList(snapshot.paths)}};
    }
    [[nodiscard]] static Restic::Snapshot snapshotFrom(const QJsonObject &json) {
        const auto strings = [](const QJsonValue &array) {
            QStringList list;
            for (const QJsonValue value : array.toArray())
                list << value.toString();
            return list;
        };
        return {.id = json.value("id"_L1).toString(),
                .time = QDateTime::fromString(json.value("time"_L1).toString(), Qt::ISODateWithMs),
                .tags = strings(json.value("tags"_L1)),
                .paths = strings(json.value("paths"_L1))};
    }
    void write(const QList<SnapshotForgetting::AtPlace> &unfinished) const {
        QJsonObject places;
        for (const SnapshotForgetting::AtPlace &at : unfinished) {
            QJsonArray snapshots;
            for (const Restic::Snapshot &snapshot : at.snapshots)
                snapshots << jsonOf(snapshot);
            places.insert(at.place, snapshots);
        }
        QSaveFile out(m_file);
        if (!QDir().mkpath(QFileInfo(m_file).absolutePath()) || !out.open(QIODevice::WriteOnly)
            || out.write(QJsonDocument(places).toJson()) < 0 || !out.commit())
            qCWarning(lcLibrary).noquote() << "The unfinished forgets couldn't be kept in" << m_file;
    }

    QString m_file;
};

} // namespace

SnapshotForgetting::SnapshotForgetting(SnapshotPlace place, QStringList inUse) : m_place(std::move(place)), m_inUse(std::move(inUse)) {}

std::expected<SnapshotForgetting::Plan, Failure> SnapshotForgetting::plan(const Chosen &chosen) const {
    const Snapshots snapshots(m_place, {});
    if (!snapshots.ready())
        return std::unexpected(snapshots.unready());
    const auto kept = Restic::snapshots(m_place.repository, {u"omabook"_s});
    if (!kept)
        return std::unexpected(kept.error());
    AtPlace here{.place = SnapshotForgetting::here, .snapshots = {}, .unreached = std::nullopt};
    for (const QString &id : chosen.ids) {
        const auto one = only(*kept, id);
        if (!one)
            return std::unexpected(one.error());
        if (!std::ranges::contains(here.snapshots, one->id, &Restic::Snapshot::id))
            here.snapshots << *one;
    }
    // A library in use always has one to go back to.
    if (const QString newest = newestInUse(*kept, here.snapshots, m_inUse); !newest.isEmpty())
        return std::unexpected(Failure(Failure::Code::SnapshotNewestInUse, {newest.left(8)}));
    Plan plan{.places = {here}};
    // Each destination that holds one of them, or might: one not reached now is asked again when they are forgotten.
    const SnapshotDestinations destinations(m_place);
    for (const SnapshotDestination &destination : destinations.list())
        if (const AtPlace at = planAt(destinations, destination.name, here.snapshots); at.unreached || !at.snapshots.isEmpty())
            plan.places << at;
    return plan;
}

std::expected<SnapshotForgetting::Plan, Failure> SnapshotForgetting::plan(const OfLibrary &library) const {
    const QString tag = Snapshots::libraryTagOf(library.folder);
    if (m_inUse.contains(tag))
        return std::unexpected(Failure(Failure::Code::SnapshotLibraryInUse, {library.folder}));
    const Snapshots snapshots(m_place, {});
    if (!snapshots.ready())
        return std::unexpected(snapshots.unready());
    const auto kept = Restic::snapshots(m_place.repository, {u"omabook"_s});
    if (!kept)
        return std::unexpected(kept.error());
    // Each by its whole id, as the person would choose them one by one.
    Chosen all;
    for (const Restic::Snapshot &snapshot : *kept)
        if (snapshot.tags.contains(tag))
            all.ids << snapshot.id;
    if (all.ids.isEmpty())
        return std::unexpected(Failure(Failure::Code::SnapshotLibraryNone, {library.folder}));
    return plan(all);
}

std::expected<SnapshotForgetting::Forgotten, Failure> SnapshotForgetting::forget(const Plan &plan,
                                                                                 const std::function<void()> &waiting) const {
    // Here, after a snapshot being taken, never during one.
    const auto turn = SnapshotTurn::take(m_place.state, waiting);
    if (!turn)
        return std::unexpected(turn.error());
    const SnapshotDestinations destinations(m_place);
    const Unfinished toDo(m_place.state);
    Forgotten forgotten;
    for (const AtPlace &at : plan.places) {
        if (const auto done = forgetThere(m_place, destinations, at); !done) {
            forgotten.notReached << NotReached{.place = at.place, .why = done.error()};
            if (at.place != SnapshotForgetting::here)
                toDo.keep(at.place, at.snapshots);
        } else {
            forgotten.reached << at.place;
            toDo.done(at.place, at.snapshots);
        }
    }
    return forgotten;
}

QList<SnapshotForgetting::AtPlace> SnapshotForgetting::unfinished() const { return Unfinished(m_place.state).read(); }

std::expected<SnapshotForgetting::Forgotten, Failure> SnapshotForgetting::finish(const std::function<void()> &waiting) const {
    const auto turn = SnapshotTurn::take(m_place.state, waiting);
    if (!turn)
        return std::unexpected(turn.error());
    const SnapshotDestinations destinations(m_place);
    const Unfinished toDo(m_place.state);
    Forgotten forgotten;
    for (const AtPlace &at : toDo.read()) {
        // A destination forgotten since: what it keeps stays there (ADR 0023).
        if (!destinations.find(at.place)) {
            toDo.done(at.place);
            continue;
        }
        if (const auto done = forgetThere(m_place, destinations, at); !done) {
            forgotten.notReached << NotReached{.place = at.place, .why = done.error()};
        } else {
            forgotten.reached << at.place;
            toDo.done(at.place);
        }
    }
    return forgotten;
}

namespace {

// The repository of the destination named `name`, with its password.
[[nodiscard]] std::expected<ResticRepository, Failure> destinationRepository(const SnapshotPlace &place, const QString &name) {
    const SnapshotDestinations destinations(place);
    const auto destination = destinations.find(name);
    if (!destination)
        return std::unexpected(Failure(Failure::Code::DestinationUnknown, {name}));
    return destinations.repositoryOf(*destination);
}

} // namespace

std::expected<SnapshotForgetting::AtPlace, Failure> SnapshotForgetting::keptAt(const QString &destination) const {
    const auto repository = destinationRepository(m_place, destination);
    if (!repository)
        return std::unexpected(repository.error());
    const auto kept = Restic::snapshots(*repository, {u"omabook"_s});
    if (!kept)
        return std::unexpected(kept.error());
    return AtPlace{.place = destination, .snapshots = *kept, .unreached = std::nullopt};
}

std::expected<void, Failure> SnapshotForgetting::forgetAt(const AtPlace &at, const std::function<void()> &waiting) const {
    const auto repository = destinationRepository(m_place, at.place);
    if (!repository)
        return std::unexpected(repository.error());
    // After a snapshot being taken, as here.
    const auto turn = SnapshotTurn::take(m_place.state, waiting);
    if (!turn)
        return std::unexpected(turn.error());
    QStringList ids;
    for (const Restic::Snapshot &snapshot : at.snapshots)
        ids << snapshot.id;
    return Restic::forget(*repository, ids);
}

QJsonObject SnapshotForgetting::toJson(const Plan &plan) {
    QJsonArray places;
    for (const AtPlace &at : plan.places) {
        QJsonArray snapshots;
        for (const Restic::Snapshot &snapshot : at.snapshots)
            snapshots << SnapshotRestore::toJson(snapshot);
        QJsonObject place{{u"place"_s, at.place}, {u"snapshots"_s, snapshots}, {u"reached"_s, !at.unreached}};
        if (const std::optional<Failure> &why = at.unreached; why.has_value())
            place.insert(u"error"_s, why->english());
        places << place;
    }
    return {{u"dry_run"_s, true}, {u"places"_s, places}};
}

QJsonObject SnapshotForgetting::toJson(const Plan &plan, const Forgotten &forgotten) {
    QJsonArray notReached;
    for (const NotReached &one : forgotten.notReached)
        notReached << QJsonObject{{u"place"_s, one.place}, {u"error"_s, one.why.english()}};
    QJsonObject answer = toJson(plan);
    answer.insert(u"dry_run"_s, false);
    answer.insert(u"forgotten"_s, QJsonArray::fromStringList(forgotten.reached));
    answer.insert(u"not_reached"_s, notReached);
    return answer;
}
