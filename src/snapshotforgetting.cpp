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

using AtPlace = SnapshotForgetting::AtPlace;
using Place = SnapshotForgetting::Place;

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

[[nodiscard]] QStringList idsOf(const QList<Restic::Snapshot> &snapshots) {
    return snapshots | std::views::transform(&Restic::Snapshot::id) | std::ranges::to<QStringList>();
}

[[nodiscard]] QString libraryOf(const Restic::Snapshot &snapshot) { return u"library:"_s + snapshot.tagged(u"library:"_s); }

// Who uses a library, as SnapshotForgetting::InUse says.
enum class User {
    Here,    // this computer, or the hub itself
    Hub,     // the person's other computers, through the hub named
    Unasked, // maybe the person's other computers, through a hub that couldn't be asked
    Unknown, // its snapshots don't say which library it is to the hubs asked
};
struct Use {
    User user;
    QString hub;
};

// Who uses the library of `tag`, whose snapshots are `ofIt`; none when nobody does.
[[nodiscard]] std::optional<Use> useOf(const SnapshotForgetting::InUse &inUse, const QString &tag, const QList<Restic::Snapshot> &ofIt) {
    if (inUse.tags.contains(tag))
        return Use{.user = User::Here, .hub = {}};
    // What the hubs know it by: the device its snapshots carry (Snapshots::keep, #436), never its folder.
    QStringList devices;
    for (const Restic::Snapshot &snapshot : ofIt)
        if (const QString device = snapshot.tagged(u"device:"_s); !device.isEmpty())
            devices << device;
    for (const QString &device : std::as_const(devices))
        if (const auto kept = inUse.devices.find(device); kept != inUse.devices.end())
            return Use{.user = User::Hub, .hub = kept.value()};
    if (!inUse.unasked.isEmpty())
        return Use{.user = User::Unasked, .hub = inUse.unasked.first().hub};
    if (devices.isEmpty() && !inUse.hubs.isEmpty())
        return Use{.user = User::Unknown, .hub = {}};
    return std::nullopt;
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

// The destination `name` reached, and the snapshots it holds of `chosen`, matched there.
struct Held {
    ResticRepository repository;
    QList<Restic::Snapshot> chosen;
};
[[nodiscard]] std::expected<Held, Failure> heldAt(const SnapshotDestinations &destinations, const QString &name,
                                                  const QList<Restic::Snapshot> &chosen) {
    const auto repository = destinations.reach(name);
    if (!repository)
        return std::unexpected(repository.error());
    const auto held = Restic::snapshots(*repository, {u"omabook"_s});
    if (!held)
        return std::unexpected(held.error());
    return Held{.repository = *repository, .chosen = matching(*held, chosen)};
}

// What `chosen` takes at the destination `name`, as the dry run shows it.
[[nodiscard]] AtPlace planAt(const SnapshotDestinations &destinations, const QString &name, const QList<Restic::Snapshot> &chosen) {
    const auto held = heldAt(destinations, name, chosen);
    if (!held)
        return {.place = Place::at(name), .snapshots = chosen, .unreached = held.error(), .freed = std::nullopt};
    return {.place = Place::at(name),
            .snapshots = held->chosen,
            .unreached = std::nullopt,
            .freed = Restic::freedByForgetting(held->repository, idsOf(held->chosen))};
}

// Forgets at one place what `at` says: here by their ids, at a destination as they are matched there.
[[nodiscard]] std::expected<void, Failure> forgetThere(const SnapshotPlace &place, const SnapshotDestinations &destinations,
                                                       const AtPlace &at) {
    if (at.place.isHere())
        return Restic::forget(place.repository, idsOf(at.snapshots));
    const auto held = heldAt(destinations, at.place.destination, at.snapshots);
    if (!held)
        return std::unexpected(held.error());
    return Restic::forget(held->repository, idsOf(held->chosen));
}

// The unfinished forgets, kept beside the destinations' state: for each destination, the snapshots still to go there.
class Unfinished {
public:
    explicit Unfinished(const QString &state) : m_file(state + u"/unfinished-forgets.json"_s) {}

    [[nodiscard]] QList<AtPlace> read() const {
        QFile in(m_file);
        const QJsonObject places = in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll()).object() : QJsonObject();
        QList<AtPlace> unfinished;
        for (auto place = places.begin(); place != places.end(); ++place) {
            AtPlace at{.place = Place::at(place.key()), .snapshots = {}, .unreached = std::nullopt, .freed = std::nullopt};
            for (const QJsonValue snapshot : place.value().toArray())
                at.snapshots << snapshotFrom(snapshot.toObject());
            unfinished << at;
        }
        return unfinished;
    }
    // Adds `snapshots` to what is still to go at the destination `place`.
    void keep(const Place &place, const QList<Restic::Snapshot> &snapshots) const {
        QList<AtPlace> unfinished = read();
        auto at = std::ranges::find(unfinished, place, &AtPlace::place);
        if (at == unfinished.end()) {
            unfinished.append({.place = place, .snapshots = {}, .unreached = std::nullopt, .freed = std::nullopt});
            at = std::prev(unfinished.end());
        }
        for (const Restic::Snapshot &snapshot : snapshots)
            if (matching(at->snapshots, {snapshot}).isEmpty())
                at->snapshots << snapshot;
        write(unfinished);
    }
    // Takes `snapshots` off what is still to go at `place`; all of it when none are given.
    void done(const Place &place, const QList<Restic::Snapshot> &snapshots = {}) const {
        QList<AtPlace> unfinished = read();
        for (AtPlace &at : unfinished)
            if (at.place == place)
                at.snapshots.removeIf(
                    [&snapshots](const Restic::Snapshot &one) { return snapshots.isEmpty() || !matching(snapshots, {one}).isEmpty(); });
        unfinished.removeIf([](const AtPlace &at) { return at.snapshots.isEmpty(); });
        write(unfinished);
    }

private:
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
    void write(const QList<AtPlace> &unfinished) const {
        QJsonObject places;
        for (const AtPlace &at : unfinished) {
            QJsonArray snapshots;
            for (const Restic::Snapshot &snapshot : at.snapshots)
                snapshots << QJsonObject{{u"id"_s, snapshot.id},
                                         {u"time"_s, snapshot.time.toString(Qt::ISODateWithMs)},
                                         {u"tags"_s, QJsonArray::fromStringList(snapshot.tags)},
                                         {u"paths"_s, QJsonArray::fromStringList(snapshot.paths)}};
            places.insert(at.place.destination, snapshots);
        }
        QSaveFile out(m_file);
        if (!QDir().mkpath(QFileInfo(m_file).absolutePath()) || !out.open(QIODevice::WriteOnly)
            || out.write(QJsonDocument(places).toJson()) < 0 || !out.commit())
            qCWarning(lcLibrary).noquote() << "The unfinished forgets couldn't be kept in" << m_file;
    }

    QString m_file;
};

} // namespace

QString SnapshotForgetting::Place::name() const { return isHere() ? u"here"_s : destination; }

SnapshotForgetting::SnapshotForgetting(SnapshotPlace place, InUse inUse) : m_place(std::move(place)), m_inUse(std::move(inUse)) {}

std::optional<Failure> SnapshotForgetting::newestInUse(const QList<Restic::Snapshot> &kept, const QList<Restic::Snapshot> &going) const {
    for (const Restic::Snapshot &snapshot : going) {
        const QString tag = libraryOf(snapshot);
        const QList<Restic::Snapshot> ofIt =
            kept | std::views::filter([&tag](const Restic::Snapshot &one) { return one.tags.contains(tag); }) | std::ranges::to<QList>();
        // `kept` is oldest first: is this the library's newest?
        if (ofIt.isEmpty() || ofIt.last().id != snapshot.id)
            continue;
        const auto use = useOf(m_inUse, tag, ofIt);
        // A library whose snapshots say nothing to the hubs is the person's to choose by id.
        if (!use || use->user == User::Unknown)
            continue;
        if (use->user == User::Unasked)
            return Failure(Failure::Code::SnapshotLibraryHubUnasked, {use->hub});
        // A library in use always has one to go back to.
        return Failure(Failure::Code::SnapshotNewestInUse, {snapshot.shortId()});
    }
    return std::nullopt;
}

std::expected<SnapshotForgetting::Plan, Failure> SnapshotForgetting::plan(const Chosen &chosen) const {
    const Snapshots snapshots(m_place, {});
    if (!snapshots.ready())
        return std::unexpected(snapshots.unready());
    const auto kept = Restic::snapshots(m_place.repository, {u"omabook"_s});
    if (!kept)
        return std::unexpected(kept.error());
    AtPlace here{.place = Place::here(), .snapshots = {}, .unreached = std::nullopt, .freed = std::nullopt};
    for (const QString &id : chosen.ids) {
        const auto one = only(*kept, id);
        if (!one)
            return std::unexpected(one.error());
        if (!std::ranges::contains(here.snapshots, one->id, &Restic::Snapshot::id))
            here.snapshots << *one;
    }
    if (const auto refused = newestInUse(*kept, here.snapshots))
        return std::unexpected(*refused);
    here.freed = Restic::freedByForgetting(m_place.repository, idsOf(here.snapshots));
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
    if (m_inUse.tags.contains(tag))
        return std::unexpected(Failure(Failure::Code::SnapshotLibraryInUse, {library.folder}));
    const Snapshots snapshots(m_place, {});
    if (!snapshots.ready())
        return std::unexpected(snapshots.unready());
    const auto kept = Restic::snapshots(m_place.repository, {u"omabook"_s, tag});
    if (!kept)
        return std::unexpected(kept.error());
    if (kept->isEmpty())
        return std::unexpected(Failure(Failure::Code::SnapshotLibraryNone, {library.folder}));
    if (const auto use = useOf(m_inUse, tag, *kept)) {
        if (use->user == User::Unasked)
            return std::unexpected(Failure(Failure::Code::SnapshotLibraryHubUnasked, {use->hub}));
        if (use->user == User::Unknown)
            return std::unexpected(Failure(Failure::Code::SnapshotLibraryUnknown, {library.folder}));
        return std::unexpected(Failure(Failure::Code::SnapshotLibraryOnHub, {library.folder, use->hub}));
    }
    // Each by its whole id, as the person would choose them one by one.
    return plan(Chosen{.ids = idsOf(*kept)});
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
            if (!at.place.isHere())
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
        // A destination forgotten since: what it keeps stays there (ADR 0025), and that is said.
        if (!destinations.find(at.place.destination)) {
            forgotten.letGo << at.place.destination;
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
    return AtPlace{.place = Place::at(destination),
                   .snapshots = *kept,
                   .unreached = std::nullopt,
                   .freed = Restic::freedByForgetting(*repository, idsOf(*kept))};
}

std::expected<void, Failure> SnapshotForgetting::forgetAt(const AtPlace &at, const std::function<void()> &waiting) const {
    const auto repository = destinationRepository(m_place, at.place.destination);
    if (!repository)
        return std::unexpected(repository.error());
    // After a snapshot being taken, as here.
    const auto turn = SnapshotTurn::take(m_place.state, waiting);
    if (!turn)
        return std::unexpected(turn.error());
    return Restic::forget(*repository, idsOf(at.snapshots));
}

QJsonArray SnapshotForgetting::toJson(const QList<AtPlace> &places, const Wording &worded) {
    QJsonArray json;
    for (const AtPlace &at : places) {
        QJsonArray snapshots;
        for (const Restic::Snapshot &snapshot : at.snapshots)
            snapshots << SnapshotRestore::toJson(snapshot);
        QJsonObject place{
            {u"place"_s, at.place.name()}, {u"here"_s, at.place.isHere()}, {u"snapshots"_s, snapshots}, {u"reached"_s, !at.unreached}};
        if (const std::optional<Failure> &why = at.unreached; why.has_value())
            place.insert(u"error"_s, worded(*why));
        if (const std::optional<qint64> freed = at.freed; freed.has_value())
            place.insert(u"freed"_s, *freed);
        json << place;
    }
    return json;
}

QJsonObject SnapshotForgetting::toJson(const Plan &plan) { return {{u"dry_run"_s, true}, {u"places"_s, toJson(plan.places)}}; }

QJsonObject SnapshotForgetting::toJson(const Plan &plan, const Forgotten &forgotten) {
    QJsonArray notReached;
    for (const NotReached &one : forgotten.notReached)
        notReached << QJsonObject{{u"place"_s, one.place.name()}, {u"here"_s, one.place.isHere()}, {u"error"_s, one.why.english()}};
    QJsonObject answer = toJson(plan);
    answer.insert(u"dry_run"_s, false);
    answer.insert(u"forgotten"_s,
                  QJsonArray::fromStringList(forgotten.reached | std::views::transform(&Place::name) | std::ranges::to<QStringList>()));
    answer.insert(u"not_reached"_s, notReached);
    return answer;
}
