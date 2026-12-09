// Forgetting snapshots the person chooses (#434, ADR 0023), with the real
// restic in folders of the test's own: what would go is shown first and
// nothing changes until it is forgotten, an id that names none or more than
// one is refused, the newest snapshot of a library in use is kept, and a
// forget asked while a snapshot is being taken waits for it, saying so;
// and `omabook snapshot forget`, run as the built omabook, does the same.
// A forgotten snapshot goes from every destination that holds a copy too
// (#435), matched there by its library and time: a second disk (a folder) and
// one away (FakeResticServer, which stopped is the one not reached); what
// isn't reached stays to do, over a restart, until the nightly run does it.

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <atomic>
#include <chrono>
#include <memory>
#include <thread>
#include <utility>

#include "bookmeta.h"
#include "fakeresticserver.h"
#include "fixtures.h"
#include "library.h"
#include "restic.h"
#include "snapshotdestinations.h"
#include "snapshotforgetting.h"
#include "snapshots.h"
#include "snapshotturn.h"
#include "spaces.h"

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

// A computer of the test's own: its snapshots' state and repository, and a library.
struct Computer {
    QTemporaryDir dir;
    QString library = dir.filePath(u"Library"_s);
    QString state = dir.filePath(u"state/omabook/snapshots"_s);
    QString repository = dir.filePath(u"repository"_s);
    SnapshotContents contents{.settingsFile = dir.filePath(u"config/omabook/config.json"_s),
                              .pluginsFolder = dir.filePath(u"config/omabook/plugins"_s)};

    [[nodiscard]] Snapshots snapshots() const { return Snapshots(SnapshotPlace::in(state), contents); }
    [[nodiscard]] bool setUp() const {
        Snapshots made = snapshots();
        return made.setUp(repository).has_value();
    }
    // A snapshot of the library in `folder` with a book more in it, and its id.
    [[nodiscard]] QString snapshotWith(const QString &title, const QString &folder = {}) const {
        Library opened(folder.isEmpty() ? library : folder);
        if (!opened.open())
            return {};
        BookMeta meta;
        meta.title = title;
        std::ignore = opened.addEntry(meta, true); // Only that the library changed matters here.
        const auto taken = snapshots().take(opened, SnapshotReason::Asked);
        return taken ? taken->id : QString();
    }
    // The ids of the snapshots kept here, oldest first.
    [[nodiscard]] QStringList kept() const {
        QStringList ids;
        for (const Restic::Snapshot &snapshot : Restic::snapshots(snapshots().place().repository, {}).value_or(QList<Restic::Snapshot>{}))
            ids << snapshot.id;
        return ids;
    }
    [[nodiscard]] SnapshotDestinations destinations() const { return SnapshotDestinations(SnapshotPlace::in(state)); }
    // The times of the snapshots a destination holds, oldest first; empty when it can't be read.
    [[nodiscard]] QList<QDateTime> keptAt(const QString &name) const {
        QList<QDateTime> times;
        const auto destination = destinations().find(name);
        if (!destination)
            return times;
        const auto repository = destinations().repositoryOf(*destination);
        if (!repository)
            return times;
        for (const Restic::Snapshot &snapshot : Restic::snapshots(*repository, {}).value_or(QList<Restic::Snapshot>{}))
            times << snapshot.time;
        return times;
    }
    [[nodiscard]] QDateTime timeOf(const QString &id) const {
        for (const Restic::Snapshot &snapshot : Restic::snapshots(snapshots().place().repository, {}).value_or(QList<Restic::Snapshot>{}))
            if (snapshot.id == id)
                return snapshot.time;
        return {};
    }
    // The forgetting of this computer's snapshots, with the library in use.
    [[nodiscard]] SnapshotForgetting forgetting() const {
        return SnapshotForgetting(SnapshotPlace::in(state),
                                  {.tags = {Snapshots::libraryTagOf(library)}, .devices = {}, .hubs = {}, .unasked = {}});
    }
};

[[nodiscard]] QStringList placesOf(const QList<SnapshotForgetting::AtPlace> &places) {
    QStringList names;
    for (const SnapshotForgetting::AtPlace &at : places)
        names << at.place.name();
    return names;
}

[[nodiscard]] QStringList namesOf(const QList<SnapshotForgetting::Place> &places) {
    QStringList names;
    for (const SnapshotForgetting::Place &place : places)
        names << place.name();
    return names;
}

[[nodiscard]] QStringList idsOf(const QList<Restic::Snapshot> &snapshots) {
    QStringList ids;
    for (const Restic::Snapshot &snapshot : snapshots)
        ids << snapshot.id;
    return ids;
}

// This build's omabook, run in a home of the test's own with one library in use.
struct Cli {
    QTemporaryDir dir;
    QString library = dir.filePath(u"Library"_s);
    QProcessEnvironment environment = environmentIn(dir);

    [[nodiscard]] static QProcessEnvironment environmentIn(const QTemporaryDir &dir) {
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        for (const auto &[name, folder] : {std::pair{"HOME", "home"},
                                           {"XDG_CONFIG_HOME", "home/.config"},
                                           {"XDG_CACHE_HOME", "home/.cache"},
                                           {"XDG_DATA_HOME", "home/.local/share"},
                                           {"XDG_STATE_HOME", "home/.local/state"}})
            environment.insert(QString::fromLatin1(name), dir.filePath(QString::fromLatin1(folder)));
        environment.insert(u"QT_QPA_PLATFORM"_s, u"offscreen"_s);
        environment.remove(u"CREDENTIALS_DIRECTORY"_s);
        return environment;
    }
    // The library is the one in use.
    [[nodiscard]] bool configured() const {
        const QJsonObject config{{u"ai_provider"_s, u"off"_s}, {u"library"_s, library}};
        return QDir().mkpath(dir.filePath(u"home/.config/omabook"_s))
               && Fixtures::write(dir.filePath(u"home/.config/omabook/config.json"_s), QJsonDocument(config).toJson());
    }
    // Its exit code, and what it said.
    [[nodiscard]] std::pair<int, QString> run(const QStringList &arguments) const {
        QProcess process;
        process.setProcessEnvironment(environment);
        process.start(QStringLiteral(OMABOOK_BINARY), arguments);
        process.closeWriteChannel();
        process.waitForFinished(180000);
        return std::pair{process.exitCode(), QString::fromUtf8(process.readAllStandardOutput() + process.readAllStandardError())};
    }
    [[nodiscard]] QJsonObject json(const QStringList &arguments) const {
        return QJsonDocument::fromJson(run(arguments + QStringList{u"--json"_s}).second.toUtf8()).object();
    }
    [[nodiscard]] bool snapshotWith(const QString &title) const {
        {
            Library made(library);
            if (!made.open())
                return false;
            BookMeta meta;
            meta.title = title;
            std::ignore = made.addEntry(meta, true); // Only that the library changed matters here.
        }
        return run({u"snapshot"_s, u"now"_s}).first == 0;
    }
    [[nodiscard]] QStringList kept() const {
        QStringList ids;
        for (const QJsonValue snapshot : json({u"snapshot"_s, u"list"_s})["snapshots"_L1].toArray())
            ids << snapshot["id"_L1].toString();
        return ids;
    }
};

} // namespace

class SnapshotForgettingTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY2(!QStandardPaths::findExecutable(u"restic"_s).isEmpty(), "restic is one of Omabook's dependencies"); }

    void aDryRunListsWhatWouldGoAndChangesNothingUntilItIsForgotten() {
        const Computer computer;
        QVERIFY(computer.setUp());
        const QString first = computer.snapshotWith(u"First"_s);
        const QString second = computer.snapshotWith(u"Second"_s);
        const QString third = computer.snapshotWith(u"Third"_s);
        QCOMPARE(computer.kept(), (QStringList{first, second, third}));
        const auto before = Restic::size(computer.snapshots().place().repository);
        QVERIFY(before);

        const auto plan = computer.forgetting().plan({.ids = {second.left(8)}});
        QVERIFY2(plan, qPrintable(Fixtures::whyNot(plan)));
        QCOMPARE(plan->places.size(), 1);
        QVERIFY(plan->places.first().place.isHere());
        QCOMPARE(idsOf(plan->places.first().snapshots), QStringList{second});
        // Roughly the room it gives back, as restic's own dry run says.
        QVERIFY(plan->places.first().freed.has_value());
        QVERIFY2(*plan->places.first().freed > 0, qPrintable(QString::number(*plan->places.first().freed)));
        QCOMPARE(computer.kept(), (QStringList{first, second, third}));

        const auto done = computer.forgetting().forget(*plan);
        QVERIFY2(done, qPrintable(Fixtures::whyNot(done)));
        QCOMPARE(namesOf(done->reached), QStringList{u"here"_s});
        QVERIFY(done->notReached.isEmpty());
        QCOMPARE(computer.kept(), (QStringList{first, third}));
        // The room only it took is given back.
        const auto after = Restic::size(computer.snapshots().place().repository);
        QVERIFY(after);
        QVERIFY2(*after < *before, qPrintable(u"%1 then %2"_s.arg(*before).arg(*after)));
    }

    void aForgottenSnapshotGoesFromEveryDestinationThatHoldsACopy() {
        const Computer computer;
        QVERIFY(computer.setUp());
        const FakeResticServer server(computer.dir.filePath(u"away"_s), {}, {});
        QVERIFY(computer.destinations().add({.name = u"usb"_s, .location = computer.dir.filePath(u"usb"_s), .credentials = {}}, {}));
        QVERIFY(computer.destinations().add({.name = u"away"_s, .location = server.location(), .credentials = {}}, {}));
        const QString first = computer.snapshotWith(u"First"_s);
        const QString second = computer.snapshotWith(u"Second"_s);
        QVERIFY(computer.destinations().copyAll(QDateTime::currentDateTime()).failed.isEmpty());
        const QList<QDateTime> both{computer.timeOf(first), computer.timeOf(second)};
        QCOMPARE(computer.keptAt(u"usb"_s), both);
        QCOMPARE(computer.keptAt(u"away"_s), both);

        // The dry run names each place and what goes there, its own snapshot there, and changes nothing.
        const auto plan = computer.forgetting().plan({.ids = {first.left(8)}});
        QVERIFY2(plan, qPrintable(Fixtures::whyNot(plan)));
        QCOMPARE(placesOf(plan->places), (QStringList{u"here"_s, u"usb"_s, u"away"_s}));
        for (const SnapshotForgetting::AtPlace &at : plan->places) {
            QVERIFY2(!at.unreached, qPrintable(at.place.name()));
            QVERIFY2(at.freed.has_value(), qPrintable(at.place.name())); // each place says its own
            QCOMPARE(at.snapshots.size(), 1);
            QCOMPARE(at.snapshots.first().time, both.first());
        }
        QVERIFY(plan->places.at(1).snapshots.first().id != first); // restic's id differs per repository
        QCOMPARE(computer.keptAt(u"usb"_s), both);
        QCOMPARE(computer.keptAt(u"away"_s), both);

        const auto done = computer.forgetting().forget(*plan);
        QVERIFY2(done, qPrintable(Fixtures::whyNot(done)));
        QCOMPARE(namesOf(done->reached), (QStringList{u"here"_s, u"usb"_s, u"away"_s}));
        QVERIFY(done->notReached.isEmpty());
        QCOMPARE(computer.kept(), QStringList{second});
        QCOMPARE(computer.keptAt(u"usb"_s), QList<QDateTime>{both.last()});
        QCOMPARE(computer.keptAt(u"away"_s), QList<QDateTime>{both.last()});
        QVERIFY(computer.forgetting().unfinished().isEmpty());
    }

    void aDestinationNotReachedIsLeftUnfinishedOverARestartAndFinishedOnceReached() {
        const Computer computer;
        QVERIFY(computer.setUp());
        const QString away = computer.dir.filePath(u"away"_s);
        auto server = std::make_unique<FakeResticServer>(away, QByteArray(), QByteArray());
        const quint16 port = server->port();
        QVERIFY(computer.destinations().add({.name = u"away"_s, .location = server->location(), .credentials = {}}, {}));
        const QString first = computer.snapshotWith(u"First"_s);
        const QString second = computer.snapshotWith(u"Second"_s);
        QVERIFY(computer.destinations().copyAll(QDateTime::currentDateTime()).failed.isEmpty());
        const QList<QDateTime> both{computer.timeOf(first), computer.timeOf(second)};
        server.reset(); // and now it can't be reached

        const auto plan = computer.forgetting().plan({.ids = {first.left(8)}});
        QVERIFY2(plan, qPrintable(Fixtures::whyNot(plan)));
        QCOMPARE(placesOf(plan->places), (QStringList{u"here"_s, u"away"_s}));
        QVERIFY(plan->places.at(1).unreached);
        QVERIFY(!plan->places.at(1).freed);                                // unknown where it isn't reached
        QCOMPARE(idsOf(plan->places.at(1).snapshots), QStringList{first}); // as it is here, matched there once reached
        const auto done = computer.forgetting().forget(*plan);
        QVERIFY2(done, qPrintable(Fixtures::whyNot(done)));
        QCOMPARE(namesOf(done->reached), QStringList{u"here"_s});
        QCOMPARE(done->notReached.size(), 1);
        QCOMPARE(done->notReached.first().place, SnapshotForgetting::Place::at(u"away"_s));
        QCOMPARE(computer.kept(), QStringList{second});

        // Kept over a restart: a forgetting made afresh reads it again.
        const auto unfinished = computer.forgetting().unfinished();
        QCOMPARE(placesOf(unfinished), QStringList{u"away"_s});
        QCOMPARE(unfinished.first().snapshots.size(), 1);
        QCOMPARE(unfinished.first().snapshots.first().time, both.first());
        // Still not reached at night: it stays to do.
        const auto stillAway = computer.forgetting().finish();
        QVERIFY(stillAway && stillAway->reached.isEmpty() && stillAway->notReached.size() == 1);
        QCOMPARE(placesOf(computer.forgetting().unfinished()), QStringList{u"away"_s});

        server = std::make_unique<FakeResticServer>(away, QByteArray(), QByteArray(), port);
        const auto finished = computer.forgetting().finish();
        QVERIFY2(finished, qPrintable(Fixtures::whyNot(finished)));
        QCOMPARE(namesOf(finished->reached), QStringList{u"away"_s});
        QVERIFY(finished->notReached.isEmpty());
        QVERIFY(computer.forgetting().unfinished().isEmpty());
        QCOMPARE(computer.keptAt(u"away"_s), QList<QDateTime>{both.last()});
    }

    void anIdThatNamesNoSnapshotOrMoreThanOneIsRefused() {
        const Computer computer;
        QVERIFY(computer.setUp());
        const QString first = computer.snapshotWith(u"First"_s);
        const QString second = computer.snapshotWith(u"Second"_s);
        const QString third = computer.snapshotWith(u"Third"_s);
        // A typo in one of several refuses them all.
        const auto unknown = computer.forgetting().plan({.ids = {first.left(8), u"0000zzzz"_s}});
        QVERIFY(!unknown);
        QCOMPARE(unknown.error().code(), Failure::Code::SnapshotForgetUnknown);
        QCOMPARE(unknown.error().arguments().value(0), u"0000zzzz"_s);
        // Too little of an id: it begins every one.
        const auto ambiguous = computer.forgetting().plan({.ids = {QString()}});
        QVERIFY(!ambiguous);
        QCOMPARE(ambiguous.error().code(), Failure::Code::SnapshotIdAmbiguous);
        QCOMPARE(computer.kept(), (QStringList{first, second, third}));
        // The same snapshot named twice goes once.
        const auto twice = computer.forgetting().plan({.ids = {first.left(8), first}});
        QVERIFY(twice);
        QCOMPARE(idsOf(twice->places.first().snapshots), QStringList{first});
    }

    void theNewestSnapshotOfALibraryInUseStays() {
        const Computer computer;
        QVERIFY(computer.setUp());
        const QString first = computer.snapshotWith(u"First"_s);
        const QString newest = computer.snapshotWith(u"Second"_s);
        // A library no longer in use, whose snapshots are kept here still.
        const QString old = computer.snapshotWith(u"Old"_s, computer.dir.filePath(u"Old library"_s));
        QVERIFY(!old.isEmpty());

        const auto refused = computer.forgetting().plan({.ids = {first.left(8), newest.left(8)}});
        QVERIFY(!refused);
        QCOMPARE(refused.error().code(), Failure::Code::SnapshotNewestInUse);
        QCOMPARE(refused.error().arguments().value(0), newest.left(8));
        QVERIFY(computer.forgetting().plan({.ids = {first.left(8)}}));
        // Every snapshot of a library not in use may go, its newest too.
        const auto unused = computer.forgetting().plan({.ids = {old.left(8)}});
        QVERIFY(unused);
        QVERIFY(computer.forgetting().forget(*unused));
        QCOMPARE(computer.kept(), (QStringList{first, newest}));
    }

    void aForgetAskedWhileASnapshotIsBeingTakenWaitsSayingSo() {
        const Computer computer;
        QVERIFY(computer.setUp());
        const QString first = computer.snapshotWith(u"First"_s);
        const QString second = computer.snapshotWith(u"Second"_s);
        const auto plan = computer.forgetting().plan({.ids = {first.left(8)}});
        QVERIFY(plan);
        // The turn a snapshot being taken holds.
        auto taking = SnapshotTurn::take(computer.state);
        QVERIFY(taking);
        bool said = false;
        const auto done = computer.forgetting().forget(*plan, [&] {
            said = true;
            taking->reset(); // the snapshot is done
        });
        QVERIFY(said);
        QVERIFY(done && done->notReached.isEmpty());
        QCOMPARE(computer.kept(), QStringList{second});
        // With no snapshot being taken, nothing is said.
        said = false;
        const auto unused = computer.forgetting().plan({.ids = {}});
        QVERIFY(unused);
        QVERIFY(computer.forgetting().forget(*unused, [&] { said = true; }));
        QVERIFY(!said);
    }

    void aSnapshotIsTakenInItsTurnAsAForgetIs() {
        const Computer computer;
        QVERIFY(computer.setUp());
        Library library(computer.library);
        QVERIFY(library.open());
        // How long a snapshot takes here when nothing stands in its way.
        QElapsedTimer alone;
        alone.start();
        QVERIFY(computer.snapshots().take(library, SnapshotReason::Nightly));
        const auto took = std::chrono::milliseconds(alone.elapsed());

        const auto staged = computer.snapshots().stage(library);
        QVERIFY(staged);
        auto forgetting = SnapshotTurn::take(computer.state);
        QVERIFY(forgetting);
        std::atomic<bool> taken = false;
        std::jthread keeping([&] {
            std::ignore = computer.snapshots().keep(*staged, SnapshotReason::Nightly); // Seen in what is kept below.
            taken = true;
        });
        // Let go of the turn however this test ends, before the thread is waited for.
        const auto letGo = qScopeGuard([&forgetting] { forgetting->reset(); });
        std::this_thread::sleep_for(3 * took + 1s);
        QVERIFY(!taken);
        forgetting->reset();
        keeping.join();
        QVERIFY(taken);
        QCOMPARE(computer.kept().size(), 2);
    }
    void theCommandShowsWhatWouldGoAndForgetsItOnlyWhenToldYes() {
        const Cli cli;
        QVERIFY(cli.configured());
        QCOMPARE(cli.run({u"snapshot"_s, u"setup"_s, u"--repository"_s, cli.dir.filePath(u"repository"_s)}).first, 0);
        QVERIFY(cli.snapshotWith(u"First"_s));
        QVERIFY(cli.snapshotWith(u"Second"_s));
        const QStringList both = cli.kept();
        QCOMPARE(both.size(), 2);
        const QString first = both.first(), newest = both.last();

        // A dry run unless told yes.
        const auto [looked, lookSaid] = cli.run({u"snapshot"_s, u"forget"_s, first.left(8)});
        QVERIFY2(looked == 0, qPrintable(lookSaid));
        QVERIFY2(lookSaid.contains(first.left(8)) && lookSaid.contains(u"--yes"_s), qPrintable(lookSaid));
        QVERIFY2(lookSaid.contains(u"here, giving back about "_s), qPrintable(lookSaid));
        QCOMPARE(cli.kept(), both);
        const auto [asked, json] = cli.run({u"snapshot"_s, u"forget"_s, first.left(8), u"--json"_s});
        QCOMPARE(asked, 0);
        const QJsonObject plan = QJsonDocument::fromJson(json.toUtf8()).object();
        QVERIFY2(plan["dry_run"_L1].toBool(), qPrintable(json));
        QCOMPARE(plan["places"_L1][0]["place"_L1].toString(), u"here"_s);
        QCOMPARE(plan["places"_L1][0]["snapshots"_L1][0]["id"_L1].toString(), first);
        QVERIFY2(plan["places"_L1][0]["freed"_L1].toInteger(-1) >= 0, qPrintable(json));

        // The newest of the library in use stays.
        const auto [refused, refusal] = cli.run({u"snapshot"_s, u"forget"_s, newest.left(8), u"--yes"_s});
        QCOMPARE(refused, 1);
        QVERIFY2(refusal.contains(u"newest snapshot of a library in use"_s), qPrintable(refusal));

        const auto [forgot, forgotSaid] = cli.run({u"snapshot"_s, u"forget"_s, first.left(8), u"--yes"_s});
        QVERIFY2(forgot == 0, qPrintable(forgotSaid));
        QCOMPARE(cli.kept(), QStringList{newest});
    }

    void statusSaysWhatIsStillKeptWhereUntilTheNightlyRunForgetsIt() {
        const Cli cli;
        QVERIFY(cli.configured());
        const QString usb = cli.dir.filePath(u"usb"_s);
        QCOMPARE(cli.run({u"snapshot"_s, u"setup"_s, u"--repository"_s, cli.dir.filePath(u"repository"_s)}).first, 0);
        QCOMPARE(cli.run({u"snapshot"_s, u"destination"_s, u"add"_s, u"usb"_s, usb}).first, 0);
        QVERIFY(cli.snapshotWith(u"First"_s));
        QVERIFY(cli.snapshotWith(u"Second"_s));
        QCOMPARE(cli.run({u"snapshot"_s, u"destination"_s, u"copy"_s}).first, 0);
        const QString first = cli.kept().first();
        const auto copies = [&cli] { return cli.json({u"snapshot"_s, u"destination"_s, u"test"_s, u"usb"_s})["snapshots"_L1].toInt(-1); };
        QCOMPARE(copies(), 2);

        // Its disk unplugged: the dry run says so, and the forget is unfinished there.
        QVERIFY(QDir().rename(usb, usb + u"-unplugged"_s));
        const QJsonObject plan = cli.json({u"snapshot"_s, u"forget"_s, first.left(8)});
        QCOMPARE(plan["places"_L1][1]["place"_L1].toString(), u"usb"_s);
        QVERIFY(!plan["places"_L1][1]["reached"_L1].toBool(true));
        const auto [forgot, forgotSaid] = cli.run({u"snapshot"_s, u"forget"_s, first.left(8), u"--yes"_s});
        QVERIFY2(forgot == 1 && forgotSaid.contains(u"Not forgotten usb"_s), qPrintable(forgotSaid));
        QCOMPARE(cli.kept().size(), 1);
        const QString status = cli.run({u"snapshot"_s, u"status"_s}).second;
        QVERIFY2(status.contains(u"usb: "_s) && status.contains(first.left(8)), qPrintable(status));
        const QJsonArray unfinished = cli.json({u"snapshot"_s, u"status"_s})["unfinished_forgets"_L1].toArray();
        QCOMPARE(unfinished.size(), 1);
        QCOMPARE(unfinished[0]["place"_L1].toString(), u"usb"_s);
        QCOMPARE(unfinished[0]["snapshots"_L1][0]["id"_L1].toString(), first);

        // Plugged in again, the nightly run forgets it there.
        QVERIFY(QDir().rename(usb + u"-unplugged"_s, usb));
        const QString nightSaid = cli.run({u"snapshot"_s, u"nightly"_s}).second;
        QVERIFY2(nightSaid.contains(u"Forgotten at usb"_s), qPrintable(nightSaid));
        QVERIFY(cli.json({u"snapshot"_s, u"status"_s})["unfinished_forgets"_L1].toArray().isEmpty());
        QCOMPARE(copies(), static_cast<int>(cli.kept().size())); // what is kept here, and no more
    }

    // A destination may be called "here": it is a destination still, never taken for this computer (#435).
    void aDestinationCalledHereIsADestinationLikeAnyOther() {
        const Computer computer;
        QVERIFY(computer.setUp());
        QVERIFY(computer.destinations().add({.name = u"here"_s, .location = computer.dir.filePath(u"disk"_s), .credentials = {}}, {}));
        const QString first = computer.snapshotWith(u"First"_s);
        const QString second = computer.snapshotWith(u"Second"_s);
        QVERIFY(computer.destinations().copyAll(QDateTime::currentDateTime()).failed.isEmpty());
        QCOMPARE(computer.keptAt(u"here"_s), (QList<QDateTime>{computer.timeOf(first), computer.timeOf(second)}));

        const auto plan = computer.forgetting().plan({.ids = {first.left(8)}});
        QVERIFY2(plan, qPrintable(Fixtures::whyNot(plan)));
        QCOMPARE(plan->places.size(), 2);
        QVERIFY(plan->places.at(0).place.isHere());
        QCOMPARE(plan->places.at(1).place, SnapshotForgetting::Place::at(u"here"_s));
        QVERIFY(!plan->places.at(1).place.isHere());
        const auto done = computer.forgetting().forget(*plan);
        QVERIFY2(done, qPrintable(Fixtures::whyNot(done)));
        QVERIFY(done->notReached.isEmpty());
        QCOMPARE(computer.kept(), QStringList{second});
        QCOMPARE(computer.keptAt(u"here"_s), QList<QDateTime>{computer.timeOf(second)});
        QVERIFY(computer.forgetting().unfinished().isEmpty());
    }

    // A destination forgotten while a forget there was still to do: at night
    // nothing more is forgotten there, and that is said, not dropped unseen.
    void anUnfinishedForgetAtADestinationForgottenSinceIsLetGoAndSaidSo() {
        const Computer computer;
        QVERIFY(computer.setUp());
        auto server = std::make_unique<FakeResticServer>(computer.dir.filePath(u"away"_s), QByteArray(), QByteArray());
        QVERIFY(computer.destinations().add({.name = u"away"_s, .location = server->location(), .credentials = {}}, {}));
        const QString first = computer.snapshotWith(u"First"_s);
        QVERIFY(!computer.snapshotWith(u"Second"_s).isEmpty());
        QVERIFY(computer.destinations().copyAll(QDateTime::currentDateTime()).failed.isEmpty());
        server.reset(); // and now it can't be reached
        const auto plan = computer.forgetting().plan({.ids = {first.left(8)}});
        QVERIFY2(plan, qPrintable(Fixtures::whyNot(plan)));
        QVERIFY(computer.forgetting().forget(*plan));
        QCOMPARE(placesOf(computer.forgetting().unfinished()), QStringList{u"away"_s});

        SnapshotDestinations destinations = computer.destinations();
        QVERIFY(destinations.remove(u"away"_s));
        const auto finished = computer.forgetting().finish();
        QVERIFY2(finished, qPrintable(Fixtures::whyNot(finished)));
        QCOMPARE(finished->letGo, QStringList{u"away"_s});
        QVERIFY(finished->reached.isEmpty() && finished->notReached.isEmpty());
        QVERIFY(computer.forgetting().unfinished().isEmpty());
    }

    // The newest of a library a hub keeps for the person's other computers
    // stays, known by the device its snapshots carry, its folder gone or not
    // (#436); a hub that couldn't be asked might keep it.
    void theNewestOfALibraryTheHubsKeepForThePersonsComputersStays() {
        const Computer computer;
        QVERIFY(computer.setUp());
        const QString old = computer.dir.filePath(u"Old library"_s);
        const QString first = computer.snapshotWith(u"First"_s, old);
        const QString newest = computer.snapshotWith(u"Second"_s, old);
        QVERIFY(!first.isEmpty() && !newest.isEmpty());
        QString device;
        {
            Library opened(old);
            QVERIFY(opened.open());
            device = Spaces::deviceId(opened);
        }
        const auto planned = [&computer, &newest](SnapshotForgetting::InUse inUse) {
            return SnapshotForgetting(SnapshotPlace::in(computer.state), std::move(inUse)).plan({.ids = {newest.left(8)}});
        };

        const auto onHub = planned({.tags = {}, .devices = {{device, u"hub"_s}}, .hubs = {u"hub"_s}, .unasked = {}});
        QVERIFY(!onHub);
        QCOMPARE(onHub.error().code(), Failure::Code::SnapshotNewestInUse);
        QCOMPARE(onHub.error().arguments().value(0), newest.left(8));
        const auto unasked =
            planned({.tags = {},
                     .devices = {},
                     .hubs = {u"hub"_s},
                     .unasked = {{.hub = u"hub"_s, .why = Failure(Failure::Code::HubUnreachable, {u"hub"_s, u"no route"_s})}}});
        QVERIFY(!unasked);
        QCOMPARE(unasked.error().code(), Failure::Code::SnapshotLibraryHubUnasked);
        QCOMPARE(unasked.error().arguments(), QStringList{u"hub"_s});
        // Kept by none of them: it may go, its newest too; and so may an older one of a library in use.
        QVERIFY(planned({.tags = {}, .devices = {{u"another"_s, u"hub"_s}}, .hubs = {u"hub"_s}, .unasked = {}}));
        QVERIFY(
            SnapshotForgetting(SnapshotPlace::in(computer.state), {.tags = {}, .devices = {{device, u"hub"_s}}, .hubs = {}, .unasked = {}})
                .plan({.ids = {first.left(8)}}));
        QCOMPARE(computer.kept().size(), 2);
    }

    // The nightly run says a destination forgotten since a forget there was left to do.
    void theNightlyRunSaysWhatIsLetGo() {
        const Cli cli;
        QVERIFY(cli.configured());
        const QString usb = cli.dir.filePath(u"usb"_s);
        QCOMPARE(cli.run({u"snapshot"_s, u"setup"_s, u"--repository"_s, cli.dir.filePath(u"repository"_s)}).first, 0);
        QCOMPARE(cli.run({u"snapshot"_s, u"destination"_s, u"add"_s, u"usb"_s, usb}).first, 0);
        QVERIFY(cli.snapshotWith(u"First"_s));
        QVERIFY(cli.snapshotWith(u"Second"_s));
        QCOMPARE(cli.run({u"snapshot"_s, u"destination"_s, u"copy"_s}).first, 0);
        QVERIFY(QDir().rename(usb, usb + u"-unplugged"_s));
        QCOMPARE(cli.run({u"snapshot"_s, u"forget"_s, cli.kept().first().left(8), u"--yes"_s}).first, 1);
        const auto [left, leftSaid] = cli.run({u"snapshot"_s, u"destination"_s, u"forget"_s, u"usb"_s, u"--leave-snapshots"_s});
        QVERIFY2(left == 0, qPrintable(leftSaid));

        const QString nightSaid = cli.run({u"snapshot"_s, u"nightly"_s}).second;
        QVERIFY2(nightSaid.contains(u"Not forgotten at usb after all"_s), qPrintable(nightSaid));
        QVERIFY(cli.json({u"snapshot"_s, u"status"_s})["unfinished_forgets"_L1].toArray().isEmpty());
    }
};

QTEST_MAIN(SnapshotForgettingTests)
#include "snapshotforgetting_tests.moc"
