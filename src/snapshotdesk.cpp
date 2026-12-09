#include "snapshotdesk.h"

#include <QDateTime>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QtConcurrentRun>
#include <algorithm>
#include <expected>
#include <memory>
#include <optional>
#include <ranges>
#include <tuple>
#include <utility>

#include "destinationforget.h"
#include "library.h"
#include "librarydiff.h"
#include "libraryuse.h"
#include "snapshotdestinations.h"
#include "snapshothealth.h"
#include "snapshotrestore.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] std::expected<std::unique_ptr<Library>, Failure> opened(const QString &root) {
    auto library = std::make_unique<Library>(root);
    if (QString why; !library->open(&why))
        return std::unexpected(Failure(Failure::Code::LibraryUnwritable, {why}));
    return library;
}

// Each place and its snapshots as the window reads them (SnapshotForgetting::toJson), worded in its language.
[[nodiscard]] QVariantList placesJson(const QList<SnapshotForgetting::AtPlace> &places) {
    return SnapshotForgetting::toJson(places, &Failure::text).toVariantList();
}

// A place as a person reads it: this computer, or the destination by its name.
[[nodiscard]] QString placeName(const SnapshotForgetting::Place &place) {
    return place.isHere() ? SnapshotDesk::tr("this computer") : place.destination;
}

} // namespace

struct SnapshotDesk::Listing {
    QVariantList snapshots, destinations, unfinished;
    bool backedUp = false;
    QStringList warnings, otherLibraries;
    QString failure; // why the snapshots couldn't be listed
};

SnapshotDesk::SnapshotDesk(SnapshotPlace place, SnapshotContents contents, Root root, Warnings warnings, InUse inUse, QObject *parent)
    : QObject(parent), m_place(std::move(place)), m_contents(std::move(contents)), m_root(std::move(root)), m_warn(std::move(warnings)),
      m_inUse(std::move(inUse)) {}

SnapshotDesk SnapshotDesk::here(Root root, std::function<QStringList()> libraries) {
    return {SnapshotPlace::here(), SnapshotContents::here(), std::move(root), health(),
            InUse{.libraries = std::move(libraries), .of = &LibraryUse::here}};
}

SnapshotDesk::Warnings SnapshotDesk::health() {
    return [](const Snapshots &snapshots, const Library &library) {
        QStringList said;
        const SnapshotHealth health(snapshots);
        const QList<std::pair<QString, QString>> libraries{{Snapshots::libraryTag(library), QFileInfo(library.root()).fileName()}};
        for (const SnapshotWarnings::Warning &warning : health.warnings(libraries, QDateTime::currentDateTime()))
            said << warning.why.text();
        return said;
    };
}

bool SnapshotDesk::ready() const { return made().ready(); }

QString SnapshotDesk::passwordMissing() const {
    const Snapshots snapshots = made();
    return snapshots.chosen() && !snapshots.ready() ? snapshots.unready().text() : QString();
}

QString SnapshotDesk::repository() const { return ready() ? made().place().repository.location : SnapshotPlace::defaultRepository(); }

void SnapshotDesk::work(const QString &doing, std::function<Outcome()> job) {
    if (!m_doing.isEmpty())
        return;
    m_doing = doing;
    m_status.clear();
    m_failed = false;
    emit changed();
    std::ignore = QtConcurrent::run([this, job = std::move(job)] { // Its end is told through the call below, never waited for.
        const Outcome outcome = job();
        QMetaObject::invokeMethod(this, [this, outcome] {
            m_doing.clear();
            if (outcome.keep)
                outcome.keep(*this);
            m_status = outcome.said;
            m_failed = outcome.failed;
            emit changed();
        });
    });
}

SnapshotDesk::Listing SnapshotDesk::listing(const Snapshots &snapshots, const Library *library) const {
    Listing found;
    const SnapshotDestinations destinations(snapshots.place());
    for (const SnapshotDestination &destination : destinations.list())
        found.destinations << destinations.json(destination).toVariantMap();
    found.backedUp = destinations.backedUp();
    found.unfinished = placesJson(SnapshotForgetting(snapshots.place(), {}).unfinished());
    if (!library || !snapshots.ready())
        return found;
    if (m_warn)
        found.warnings = m_warn(snapshots, *library);
    const auto listed = snapshots.list(*library);
    if (!listed) {
        found.failure = listed.error().text();
        return found;
    }
    for (const Restic::Snapshot &snapshot : *listed | std::views::reverse)
        found.snapshots << SnapshotRestore::toJson(snapshot).toVariantMap();
    if (listed->isEmpty())
        if (const auto others = snapshots.elsewhere(*library))
            for (const Snapshots::Elsewhere &one : *others)
                found.otherLibraries << one.library;
    return found;
}

void SnapshotDesk::keep(const Listing &listing) {
    m_snapshots = listing.snapshots;
    m_destinations = listing.destinations;
    m_otherLibraries = listing.otherLibraries;
    m_backedUp = listing.backedUp;
    m_unfinished = listing.unfinished;
    m_warnings = listing.warnings;
    m_listed = listing.failure.isEmpty();
}

void SnapshotDesk::refresh() {
    work(u"list"_s, [this, root = m_root(), snapshots = made()] {
        const auto library = opened(root);
        const Listing found = listing(snapshots, library ? library->get() : nullptr);
        if (!library)
            return Outcome{.said = library.error().text(), .failed = true, .keep = [found](SnapshotDesk &desk) { desk.keep(found); }};
        return Outcome{
            .said = found.failure, .failed = !found.failure.isEmpty(), .keep = [found](SnapshotDesk &desk) { desk.keep(found); }};
    });
}

void SnapshotDesk::setUp(const QString &repository, const QString &recoveryKey) {
    work(u"setup"_s, [this, root = m_root(), snapshots = made(), repository = repository.trimmed(), typed = recoveryKey.trimmed()] mutable {
        const auto key = snapshots.setUp(repository, typed);
        if (!key)
            return Outcome{.said = key.error().text(), .failed = true, .keep = {}};
        const auto library = opened(root);
        const Listing found = listing(snapshots, library ? library->get() : nullptr);
        // Opened with the key they were made with, there is no new key to show (#292).
        const bool opened = !typed.isEmpty() || snapshots.place().adopted.isValid();
        const QString location = snapshots.place().repository.location;
        return Outcome{.said =
                           opened ? tr("The snapshots in %1 are opened.").arg(location) : tr("Snapshots are set up in %1.").arg(location),
                       .failed = false,
                       .keep = [found, opened, key = *key](SnapshotDesk &desk) {
                           desk.keep(found);
                           if (!opened)
                               desk.m_recoveryKey = {{u"for"_s, QString()}, {u"key"_s, key}};
                       }};
    });
}

void SnapshotDesk::takeNow() {
    work(u"take"_s, [this, root = m_root(), snapshots = made()] {
        const auto library = opened(root);
        if (!library)
            return Outcome{.said = library.error().text(), .failed = true, .keep = {}};
        const auto taken = snapshots.take(**library, SnapshotReason::Asked);
        const Listing found = listing(snapshots, library->get());
        const auto keep = [found](SnapshotDesk &desk) { desk.keep(found); };
        if (!taken)
            return Outcome{.said = taken.error().text(), .failed = true, .keep = keep};
        return Outcome{.said = taken->unchanged ? tr("Nothing changed since snapshot %1, so none was taken.").arg(taken->id.left(8))
                                                : tr("Snapshot %1 taken.").arg(taken->id.left(8)),
                       .failed = false,
                       .keep = keep};
    });
}

void SnapshotDesk::compare(const QString &from, const QString &to) {
    work(u"diff"_s, [root = m_root(), snapshots = made(), from, to] {
        const auto library = opened(root);
        if (!library)
            return Outcome{.said = library.error().text(), .failed = true, .keep = {}};
        const auto compared = SnapshotRestore::compare(snapshots, **library, from, to);
        if (!compared)
            return Outcome{.said = compared.error().text(), .failed = true, .keep = {}};
        return Outcome{.said = {}, .failed = false, .keep = [diff = compared->toJson().toVariantMap()](SnapshotDesk &desk) {
                           desk.m_diff = diff;
                           desk.m_putBack.clear();
                       }};
    });
}

void SnapshotDesk::preview(const QString &snapshot, const QString &book) {
    work(u"preview"_s, [root = m_root(), snapshots = made(), snapshot, book] {
        const auto library = opened(root);
        if (!library)
            return Outcome{.said = library.error().text(), .failed = true, .keep = {}};
        const auto found = SnapshotRestore::find(snapshots, **library, snapshot);
        if (!found)
            return Outcome{.said = found.error().text(), .failed = true, .keep = {}};
        const auto copy = SnapshotRestore::Copy::open(snapshots, *found);
        if (!copy)
            return Outcome{.said = copy.error().text(), .failed = true, .keep = {}};
        const auto change = LibraryDiff::book(**library, copy->library(), book);
        if (!change)
            return Outcome{.said = Failure(Failure::Code::SnapshotBookNotFound, {book}).text(), .failed = true, .keep = {}};
        const QVariantMap putBack{{u"snapshot"_s, SnapshotRestore::toJson(*found).toVariantMap()},
                                  {u"book"_s, change->toJson().toVariantMap()}};
        return Outcome{.said = {}, .failed = false, .keep = [putBack](SnapshotDesk &desk) { desk.m_putBack = putBack; }};
    });
}

void SnapshotDesk::restoreBook(const QString &snapshot, const QString &book, bool details, bool annotations) {
    const QString title = m_putBack.value(u"book"_s).toMap().value(u"title"_s, m_restored.value(u"title"_s)).toString();
    // The comparison shown is made again once the book is back (#297).
    const QString from = m_diff.value(u"from"_s).toMap().value(u"id"_s).toString();
    const QString to = m_diff.value(u"to"_s).toMap().value(u"id"_s).toString();
    work(u"restore"_s, [this, root = m_root(), snapshots = made(), snapshot, book, details, annotations, title, from, to] {
        const auto library = opened(root);
        if (!library)
            return Outcome{.said = library.error().text(), .failed = true, .keep = {}};
        const auto found = SnapshotRestore::find(snapshots, **library, snapshot);
        if (!found)
            return Outcome{.said = found.error().text(), .failed = true, .keep = {}};
        const auto copy = SnapshotRestore::Copy::open(snapshots, *found);
        if (!copy)
            return Outcome{.said = copy.error().text(), .failed = true, .keep = {}};
        const auto done = SnapshotRestore::book(snapshots, **library, *copy, book, {.details = details, .annotations = annotations});
        if (!done)
            return Outcome{.said = done.error().text(), .failed = true, .keep = {}};
        QVariantMap restored = done->toJson().toVariantMap();
        restored.insert(
            {{u"snapshot"_s, found->id}, {u"book"_s, book}, {u"title"_s, title}, {u"details"_s, details}, {u"annotations"_s, annotations}});
        const Listing listed = listing(snapshots, library->get());
        // One that can't be made again is shown no more, rather than as it was.
        QVariantMap diff;
        if (!from.isEmpty())
            if (const auto compared = SnapshotRestore::compare(snapshots, **library, from, to))
                diff = compared->toJson().toVariantMap();
        return Outcome{.said = tr("%1 is put back as snapshot %2 has it. A moment snapshot was taken first: %3, to undo it with.")
                                   .arg(title, found->shortId(), done->undo.left(8)),
                       .failed = false,
                       .keep = [listed, restored, diff](SnapshotDesk &desk) {
                           desk.keep(listed);
                           desk.m_diff = diff;
                           desk.m_restored = restored;
                           desk.m_putBack.clear();
                           emit desk.booksChanged();
                       }};
    });
}

void SnapshotDesk::undoRestore() {
    if (m_restored.isEmpty())
        return;
    restoreBook(m_restored.value(u"undo"_s).toString(), m_restored.value(u"book"_s).toString(), m_restored.value(u"details"_s).toBool(),
                m_restored.value(u"annotations"_s).toBool());
}

void SnapshotDesk::restoreWhole(const QString &snapshot, const QString &folder) {
    work(u"whole"_s, [root = m_root(), snapshots = made(), snapshot, folder = folder.trimmed()] {
        const Library library(root);
        const auto found = SnapshotRestore::find(snapshots, library, snapshot);
        if (!found)
            return Outcome{.said = found.error().text(), .failed = true, .keep = {}};
        if (const auto done = SnapshotRestore::whole(snapshots, *found, folder); !done)
            return Outcome{.said = done.error().text(), .failed = true, .keep = {}};
        return Outcome{.said =
                           tr("The library as snapshot %1 holds it is restored into %2, a library of its own. The one in use is as it was.")
                               .arg(found->shortId(), folder),
                       .failed = false,
                       .keep = [folder](SnapshotDesk &desk) { desk.m_restoredInto = folder; }};
    });
}

void SnapshotDesk::addDestination(const QString &name, const QString &location, const QStringList &credentialNames,
                                  const QStringList &credentialValues) {
    SnapshotDestination asked{.name = name.trimmed(), .location = location.trimmed(), .credentials = {}};
    QList<std::pair<QString, QByteArray>> credentials;
    for (const auto &[credential, value] : std::views::zip(credentialNames, credentialValues)) {
        if (credential.trimmed().isEmpty())
            continue;
        asked.credentials << credential.trimmed();
        credentials.append({credential.trimmed(), value.toUtf8()});
    }
    work(u"add"_s, [this, root = m_root(), snapshots = made(), asked, credentials] {
        SnapshotDestinations destinations(snapshots.place());
        const auto key = destinations.add(asked, credentials);
        if (!key)
            return Outcome{.said = key.error().text(), .failed = true, .keep = {}};
        const auto library = opened(root);
        const Listing found = listing(snapshots, library ? library->get() : nullptr);
        return Outcome{.said = tr("The snapshots are copied to %1 too, every night.").arg(asked.name),
                       .failed = false,
                       .keep = [found, key = *key, name = asked.name](SnapshotDesk &desk) {
                           desk.keep(found);
                           desk.m_recoveryKey = {{u"for"_s, name}, {u"key"_s, key}};
                       }};
    });
}

void SnapshotDesk::testDestination(const QString &name) {
    work(u"test"_s, [snapshots = made(), name] {
        const auto tested = SnapshotDestinations(snapshots.place()).test(name);
        if (!tested)
            return Outcome{.said = tested.error().text(), .failed = true, .keep = [name](SnapshotDesk &desk) {
                               desk.m_tested = {{u"name"_s, name}, {u"reached"_s, false}};
                           }};
        QVariantMap answer{{u"name"_s, name}, {u"reached"_s, true}, {u"snapshots"_s, tested->snapshots}};
        if (tested->latest)
            answer.insert(u"latest"_s, SnapshotRestore::toJson(*tested->latest).toVariantMap());
        return Outcome{.said = tr("%1 answers, and holds %n snapshots.", "", static_cast<int>(tested->snapshots)).arg(name),
                       .failed = false,
                       .keep = [answer](SnapshotDesk &desk) { desk.m_tested = answer; }};
    });
}

void SnapshotDesk::showKeptAt(const QString &name) {
    work(u"kept"_s, [snapshots = made(), name] {
        const auto kept = DestinationForget::kept(snapshots.place(), name);
        // What can't be seen is shown as such: it stays, as it would by default.
        SnapshotForgetting::AtPlace shown{
            .place = SnapshotForgetting::Place::at(name), .snapshots = {}, .unreached = std::nullopt, .freed = std::nullopt};
        if (kept)
            shown = *kept;
        else
            shown.unreached = kept.error();
        const std::optional<SnapshotForgetting::AtPlace> toForget = kept ? std::optional(*kept) : std::nullopt;
        return Outcome{.said = {}, .failed = false, .keep = [json = placesJson({shown}).value(0).toMap(), toForget](SnapshotDesk &desk) {
                           desk.m_keptAt = json;
                           desk.m_kept = toForget;
                       }};
    });
}

void SnapshotDesk::removeDestination(const QString &name, bool forgetKept) {
    // What goes there is what was shown, never more.
    const auto kept = forgetKept && m_kept && m_kept->place.destination == name ? m_kept : std::nullopt;
    if (forgetKept && !kept)
        return;
    work(u"remove"_s, [this, root = m_root(), snapshots = made(), name, kept] {
        const auto forgotten = DestinationForget::forget(snapshots.place(), name, kept);
        const auto clear = [](SnapshotDesk &desk) {
            desk.m_keptAt.clear();
            desk.m_kept.reset();
        };
        if (!forgotten)
            return Outcome{.said = forgotten.error().text(), .failed = true, .keep = clear};
        const auto library = opened(root);
        const Listing found = listing(snapshots, library ? library->get() : nullptr);
        return Outcome{.said =
                           kept ? tr("%1 is no destination any more, and what was kept there is forgotten.").arg(name)
                                : tr("%1 is no destination any more. What is kept there stays: only its recovery key opens it.").arg(name),
                       .failed = false,
                       .keep = [found, clear](SnapshotDesk &desk) {
                           desk.keep(found);
                           clear(desk);
                       }};
    });
}

QStringList SnapshotDesk::inUse() const {
    QStringList folders{m_root()};
    if (m_inUse.libraries)
        folders << m_inUse.libraries();
    return folders;
}

void SnapshotDesk::planForget(const QStringList &ids) {
    work(u"plan"_s, [snapshots = made(), folders = inUse(), of = m_inUse.of, ids] {
        const SnapshotForgetting::InUse inUse = of ? of(folders) : LibraryUse::of(folders, {}, {});
        const auto plan = SnapshotForgetting(snapshots.place(), inUse).plan({.ids = ids});
        if (!plan) {
            QStringList said{plan.error().text()};
            if (plan.error().code() == Failure::Code::SnapshotLibraryHubUnasked)
                for (const SnapshotForgetting::InUse::Unasked &one : inUse.unasked)
                    said << tr("%1: %2").arg(one.hub, one.why.text());
            return Outcome{.said = said.join(u' '), .failed = true, .keep = [](SnapshotDesk &desk) {
                               desk.m_forgetPlan.clear();
                               desk.m_planned.reset();
                           }};
        }
        return Outcome{.said = {}, .failed = false, .keep = [json = placesJson(plan->places), planned = *plan](SnapshotDesk &desk) {
                           desk.m_forgetPlan = json;
                           desk.m_planned = planned;
                       }};
    });
}

void SnapshotDesk::forgetPlanned() {
    if (!m_planned)
        return;
    // What was shown is what goes, as the dry run found it; no newest of a library in use is in it.
    work(u"forgetting"_s, [this, root = m_root(), snapshots = made(), plan = *m_planned] {
        const auto forgotten = SnapshotForgetting(snapshots.place(), {}).forget(plan);
        const auto library = opened(root);
        const Listing found = listing(snapshots, library ? library->get() : nullptr);
        const auto keep = [found](SnapshotDesk &desk) {
            desk.keep(found);
            desk.m_forgetPlan.clear();
            desk.m_planned.reset();
        };
        if (!forgotten)
            return Outcome{.said = forgotten.error().text(), .failed = true, .keep = keep};
        QStringList said;
        if (!forgotten->reached.isEmpty())
            said << tr("Forgotten: %1. The room only they took is given back.")
                        .arg((forgotten->reached | std::views::transform(placeName) | std::ranges::to<QStringList>()).join(u", "_s));
        for (const SnapshotForgetting::NotReached &one : forgotten->notReached)
            said << (one.place.isHere() ? tr("Not forgotten on this computer: %1").arg(one.why.text())
                                        : tr("Not forgotten at %1 yet: %2 They are forgotten there at night once it is reached.")
                                              .arg(one.place.destination, one.why.text()));
        const bool failed = std::ranges::any_of(forgotten->notReached, [](const auto &one) { return one.place.isHere(); });
        return Outcome{.said = said.join(u' '), .failed = failed, .keep = keep};
    });
}

void SnapshotDesk::forget() {
    m_forgetPlan.clear();
    m_planned.reset();
    m_keptAt.clear();
    m_kept.reset();
    m_recoveryKey.clear();
    m_putBack.clear();
    m_tested.clear();
    m_status.clear();
    m_failed = false;
    emit changed();
}
