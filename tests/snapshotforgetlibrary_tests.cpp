// Forgetting every snapshot of a library no longer in use (#436, ADR 0025),
// with the real restic in folders of the test's own: refused, saying why,
// while this computer uses the library or a hub it is linked to keeps it for
// the person's computers; once none does, the dry run lists every snapshot of
// it at each place, and forgetting takes them from here and every destination
// as chosen snapshots go. `omabook snapshot forget --library`, run as the
// built omabook, does the same.

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>
#include <span>
#include <utility>

#include "bookmeta.h"
#include "fixtures.h"
#include "hubkeeper.h"
#include "hubrequests.h"
#include "library.h"
#include "libraryuse.h"
#include "oldsnapshots.h"
#include "restic.h"
#include "snapshotdestinations.h"
#include "snapshotforgetting.h"
#include "snapshots.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

// A computer of the test's own, with the library in use and one it used before.
struct Computer {
    QTemporaryDir dir;
    QString library = dir.filePath(u"Library"_s);
    QString old = dir.filePath(u"Old library"_s);
    QString state = dir.filePath(u"state/omabook/snapshots"_s);
    SnapshotContents contents{.settingsFile = dir.filePath(u"config/omabook/config.json"_s),
                              .pluginsFolder = dir.filePath(u"config/omabook/plugins"_s)};

    [[nodiscard]] Snapshots snapshots() const { return Snapshots(SnapshotPlace::in(state), contents); }
    [[nodiscard]] bool setUp() const {
        Snapshots made = snapshots();
        return made.setUp(dir.filePath(u"repository"_s)).has_value();
    }
    // A snapshot of the library in `folder` with a book more in it, and its id.
    [[nodiscard]] QString snapshotWith(const QString &title, const QString &folder) const {
        Library opened(folder);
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
    // The forgetting of this computer's snapshots, with `library` the one in use.
    [[nodiscard]] SnapshotForgetting forgetting() const {
        return SnapshotForgetting(SnapshotPlace::in(state),
                                  {.tags = {Snapshots::libraryTagOf(library)}, .devices = {}, .hubs = {}, .unasked = {}});
    }
};

// This build's omabook, run in a home of the test's own, with `library` the one in use.
struct Cli {
    QTemporaryDir dir;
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
    [[nodiscard]] bool use(const QString &library) const {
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
    // A snapshot of the library in `folder`, the one in use, with a book more in it.
    [[nodiscard]] bool snapshotWith(const QString &title, const QString &folder) const {
        {
            Library made(folder);
            if (!made.open())
                return false;
            BookMeta meta;
            meta.title = title;
            std::ignore = made.addEntry(meta, true); // Only that the library changed matters here.
        }
        return run({u"snapshot"_s, u"now"_s}).first == 0;
    }
};

} // namespace

class SnapshotForgetLibraryTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY2(!QStandardPaths::findExecutable(u"restic"_s).isEmpty(), "restic is one of Omabook's dependencies"); }

    void aLibraryThisComputerUsesIsRefusedSayingWhy() {
        const Computer computer;
        QVERIFY(computer.setUp());
        const QString only = computer.snapshotWith(u"First"_s, computer.library);
        QVERIFY(!only.isEmpty());

        const auto refused = computer.forgetting().plan(SnapshotForgetting::OfLibrary{.folder = computer.library});
        QVERIFY(!refused);
        QCOMPARE(refused.error().code(), Failure::Code::SnapshotLibraryInUse);
        QCOMPARE(refused.error().arguments().value(0), computer.library);
        QCOMPARE(computer.kept(), QStringList{only});
    }

    void aLibraryNoLongerInUseGoesEverywhereAfterTheDryRun() {
        const Computer computer;
        QVERIFY(computer.setUp());
        SnapshotDestinations destinations(SnapshotPlace::in(computer.state));
        QVERIFY(destinations.add({.name = u"usb"_s, .location = computer.dir.filePath(u"usb"_s), .credentials = {}}, {}));
        const QString oldFirst = computer.snapshotWith(u"First"_s, computer.old);
        const QString oldNewest = computer.snapshotWith(u"Second"_s, computer.old);
        const QString inUse = computer.snapshotWith(u"Third"_s, computer.library);
        QVERIFY(!oldFirst.isEmpty() && !oldNewest.isEmpty() && !inUse.isEmpty());
        QVERIFY(destinations.copyAll(QDateTime::currentDateTime()).failed.isEmpty());
        const auto atUsb = [&destinations] {
            QList<QDateTime> times;
            const auto repository = destinations.repositoryOf(*destinations.find(u"usb"_s));
            for (const Restic::Snapshot &snapshot : Restic::snapshots(*repository, {}).value_or(QList<Restic::Snapshot>{}))
                times << snapshot.time;
            return times;
        };
        QCOMPARE(atUsb().size(), 3);

        // The dry run: every snapshot of it, its newest too, here and at the destination; nothing goes yet.
        const auto plan = computer.forgetting().plan(SnapshotForgetting::OfLibrary{.folder = computer.old});
        QVERIFY2(plan, qPrintable(Fixtures::whyNot(plan)));
        QCOMPARE(plan->places.size(), 2);
        QVERIFY(plan->places.at(0).place.isHere());
        QCOMPARE(plan->places.at(0).snapshots.size(), 2);
        QCOMPARE(plan->places.at(0).snapshots.at(0).id, oldFirst);
        QCOMPARE(plan->places.at(0).snapshots.at(1).id, oldNewest);
        QCOMPARE(plan->places.at(1).place, SnapshotForgetting::Place::at(u"usb"_s));
        QCOMPARE(plan->places.at(1).snapshots.size(), 2);
        QCOMPARE(computer.kept(), (QStringList{oldFirst, oldNewest, inUse}));

        const auto done = computer.forgetting().forget(*plan);
        QVERIFY2(done, qPrintable(Fixtures::whyNot(done)));
        QCOMPARE(done->reached, (QList{SnapshotForgetting::Place::here(), SnapshotForgetting::Place::at(u"usb"_s)}));
        QCOMPARE(computer.kept(), QStringList{inUse});
        QCOMPARE(atUsb().size(), 1);

        // None is left of it: nothing more to forget.
        const auto again = computer.forgetting().plan(SnapshotForgetting::OfLibrary{.folder = computer.old});
        QVERIFY(!again);
        QCOMPARE(again.error().code(), Failure::Code::SnapshotLibraryNone);
    }

    // Known by the device its snapshots carry, its folder gone or not (#436):
    // refused while a hub keeps it for the person's computers, or one that
    // can't be asked might, which is said with the hub's own reason (ADR 0005).
    void aLibraryAHubKeepsForThePersonsComputersIsRefusedSayingWhich() {
        const Computer computer;
        QVERIFY(computer.setUp());
        QString device;
        {
            Library made(computer.old);
            QVERIFY(made.open());
            device = Spaces::deviceId(made);
        }
        QVERIFY(!computer.snapshotWith(u"First"_s, computer.old).isEmpty());
        QVERIFY(QDir(computer.old).removeRecursively()); // its folder gone: only its snapshots say which it is
        const QTemporaryDir dir;
        {
            Library kept(dir.filePath(u"hub/home"_s));
            QVERIFY(kept.open());
        }
        HubKeeper keeper(dir.filePath(u"hub"_s));
        QVERIFY(keeper.open());
        const HubRequests requests = HubRequests::usual();
        QStringList asked;
        const LibraryUse::Status status = [&](const QString &host) -> std::expected<QJsonObject, Failure> {
            asked << host;
            return requests.answer(QJsonObject{{u"request"_s, u"status"_s}}, keeper);
        };
        const auto planned = [&computer](const SnapshotForgetting::InUse &inUse) {
            return SnapshotForgetting(SnapshotPlace::in(computer.state), inUse).plan(SnapshotForgetting::OfLibrary{.folder = computer.old});
        };

        // The hub keeps a library, but not this one: no computer uses it there.
        QVERIFY2(planned(LibraryUse::of({computer.library}, {u"hub"_s}, status)), "kept by none");
        QCOMPARE(asked, QStringList{u"hub"_s});

        // Once the hub's library is paired with it, the person's computers sync it there.
        const QString space = u"personal:"_s + QUuid::createUuid().toString(QUuid::Id128);
        QVERIFY(keeper.whole([&](std::span<Library *const> libraries) -> std::expected<void, Failure> {
            Spaces::pair(*libraries.front(), space, device, u"laptop"_s);
            return {};
        }));
        const auto kept = planned(LibraryUse::of({computer.library}, {u"hub"_s}, status));
        QVERIFY(!kept);
        QCOMPARE(kept.error().code(), Failure::Code::SnapshotLibraryOnHub);
        QCOMPARE(kept.error().arguments(), (QStringList{computer.old, u"hub"_s}));

        // A hub that can't be asked might keep it: refused too, saying which, and why as the hub's reason.
        const auto unreached =
            LibraryUse::of({computer.library}, {u"hub"_s}, [](const QString &host) -> std::expected<QJsonObject, Failure> {
                return std::unexpected(Failure(Failure::Code::HubUnreachable, {host, u"no route"_s}));
            });
        QCOMPARE(unreached.unasked.size(), 1);
        QCOMPARE(unreached.unasked.first().why, Failure(Failure::Code::HubUnreachable, {u"hub"_s, u"no route"_s}));
        const auto unasked = planned(unreached);
        QVERIFY(!unasked);
        QCOMPARE(unasked.error().code(), Failure::Code::SnapshotLibraryHubUnasked);
        QCOMPARE(unasked.error().arguments(), QStringList{u"hub"_s});
        // One older, which doesn't say whose its libraries are, the same.
        const auto older = LibraryUse::of({computer.library}, {u"hub"_s}, [](const QString &) -> std::expected<QJsonObject, Failure> {
            return QJsonObject{{u"libraries"_s, QJsonArray{QJsonObject{{u"name"_s, u"home"_s}}}}};
        });
        QCOMPARE(older.unasked.size(), 1);
        QCOMPARE(older.unasked.first().why, Failure(Failure::Code::SnapshotLibraryHubOlder, {u"hub"_s}));
        QCOMPARE(planned(older).error().code(), Failure::Code::SnapshotLibraryHubUnasked);

        // With no hub linked, nobody else is asked.
        asked.clear();
        QVERIFY(planned(LibraryUse::of({computer.library}, {}, status)));
        QVERIFY(asked.isEmpty());
    }

    // Snapshots from before they said which library they are, of a folder gone:
    // whether the person's other computers use it can't be told while a hub is linked.
    void aLibraryWhoseSnapshotsDontSayWhichItIsStaysWhileAHubIsLinked() {
        const Computer computer;
        QVERIFY(computer.setUp());
        const QString gone = computer.dir.filePath(u"Gone"_s);
        QVERIFY(OldSnapshots::take(computer.snapshots().place().repository, gone, Snapshots::libraryTagOf(gone), 2, 30));
        const auto planned = [&](const QStringList &hubs) {
            return SnapshotForgetting(SnapshotPlace::in(computer.state), {.tags = {}, .devices = {}, .hubs = hubs, .unasked = {}})
                .plan(SnapshotForgetting::OfLibrary{.folder = gone});
        };
        const auto unknown = planned({u"hub"_s});
        QVERIFY(!unknown);
        QCOMPARE(unknown.error().code(), Failure::Code::SnapshotLibraryUnknown);
        QCOMPARE(unknown.error().arguments(), QStringList{gone});
        // Linked to no hub, no other computer of the person's could use it.
        const auto plan = planned({});
        QVERIFY2(plan, qPrintable(Fixtures::whyNot(plan)));
        QCOMPARE(plan->places.first().snapshots.size(), 2);
    }

    void theCommandForgetsALibraryNoLongerInUseOnlyWhenToldYes() {
        const Cli cli;
        const QString old = cli.dir.filePath(u"Old library"_s), library = cli.dir.filePath(u"Library"_s);
        QVERIFY(cli.use(old));
        QCOMPARE(cli.run({u"snapshot"_s, u"setup"_s, u"--repository"_s, cli.dir.filePath(u"repository"_s)}).first, 0);
        QVERIFY(cli.snapshotWith(u"First"_s, old));
        QVERIFY(cli.snapshotWith(u"Second"_s, old));

        // In use here: refused, saying why.
        const auto [refused, refusal] = cli.run({u"snapshot"_s, u"forget"_s, u"--library"_s, old, u"--yes"_s});
        QCOMPARE(refused, 1);
        QVERIFY2(refusal.contains(u"one of this computer's libraries"_s), qPrintable(refusal));

        // Another library in use instead: a dry run of both of the old one's, unless told yes.
        QVERIFY(cli.use(library));
        QVERIFY(cli.snapshotWith(u"Third"_s, library));
        const auto [looked, json] = cli.run({u"snapshot"_s, u"forget"_s, u"--library"_s, old, u"--json"_s});
        QVERIFY2(looked == 0, qPrintable(json));
        const QJsonObject plan = QJsonDocument::fromJson(json.toUtf8()).object();
        QVERIFY2(plan["dry_run"_L1].toBool(), qPrintable(json));
        QCOMPARE(plan["places"_L1][0]["place"_L1].toString(), u"here"_s);
        QCOMPARE(plan["places"_L1][0]["snapshots"_L1].toArray().size(), 2);
        const auto [lookedAgain, lookSaid] = cli.run({u"snapshot"_s, u"forget"_s, u"--library"_s, old});
        QVERIFY2(lookedAgain == 0 && lookSaid.contains(u"--yes"_s), qPrintable(lookSaid));

        const auto [forgot, forgotSaid] = cli.run({u"snapshot"_s, u"forget"_s, u"--library"_s, old, u"--yes"_s});
        QVERIFY2(forgot == 0, qPrintable(forgotSaid));
        const auto [none, noneSaid] = cli.run({u"snapshot"_s, u"forget"_s, u"--library"_s, old});
        QVERIFY2(none == 1 && noneSaid.contains(u"No snapshot of"_s), qPrintable(noneSaid));
        // The library in use keeps its own.
        const QJsonObject listed = QJsonDocument::fromJson(cli.run({u"snapshot"_s, u"list"_s, u"--json"_s}).second.toUtf8()).object();
        QCOMPARE(listed["snapshots"_L1].toArray().size(), 1);
    }
};

QTEST_MAIN(SnapshotForgetLibraryTests)
#include "snapshotforgetlibrary_tests.moc"
