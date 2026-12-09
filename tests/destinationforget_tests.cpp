// Forgetting a destination asks about what is kept there (#437, ADR 0023):
// SnapshotForgetting shows every snapshot kept at one destination and forgets
// them there, leaving this computer's; and `omabook snapshot destination
// forget <name>`, run as the built omabook, leaves them unless told to forget
// them, saying that without its recovery key what stays can't be opened, and
// shows what goes before it goes. With the real restic, in folders of the
// test's own, never the user's library or home.

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <utility>

#include "bookmeta.h"
#include "fixtures.h"
#include "library.h"
#include "restic.h"
#include "snapshotdestinations.h"
#include "snapshotforgetting.h"
#include "snapshots.h"

using namespace Qt::StringLiterals;

namespace {

// A computer of the test's own, its snapshots copied to a second disk called "usb".
struct Computer {
    QTemporaryDir dir;
    QString library = dir.filePath(u"Library"_s);
    QString state = dir.filePath(u"state/omabook/snapshots"_s);
    SnapshotContents contents{.settingsFile = dir.filePath(u"config/omabook/config.json"_s),
                              .pluginsFolder = dir.filePath(u"config/omabook/plugins"_s)};

    [[nodiscard]] Snapshots snapshots() const { return Snapshots(SnapshotPlace::in(state), contents); }
    [[nodiscard]] SnapshotDestinations destinations() const { return SnapshotDestinations(SnapshotPlace::in(state)); }
    [[nodiscard]] SnapshotForgetting forgetting() const {
        return SnapshotForgetting(SnapshotPlace::in(state),
                                  {.tags = {Snapshots::libraryTagOf(library)}, .devices = {}, .hubs = {}, .unasked = {}});
    }

    // Two snapshots, copied to the disk.
    [[nodiscard]] bool setUp() {
        Snapshots made = snapshots();
        if (!made.setUp(dir.filePath(u"repository"_s)) || !snapshotWith(u"First"_s) || !snapshotWith(u"Second"_s))
            return false;
        if (!QDir().mkpath(dir.filePath(u"usb"_s)))
            return false;
        SnapshotDestinations destinations = this->destinations();
        const SnapshotDestination disk{.name = u"usb"_s, .location = dir.filePath(u"usb/omabook"_s), .credentials = {}};
        return destinations.add(disk, {}) && destinations.copy(u"usb"_s, QDateTime::currentDateTime());
    }
    [[nodiscard]] bool snapshotWith(const QString &title) const {
        Library opened(library);
        if (!opened.open())
            return false;
        BookMeta meta;
        meta.title = title;
        std::ignore = opened.addEntry(meta, true); // Only that the library changed matters here.
        return snapshots().take(opened, SnapshotReason::Asked).has_value();
    }
    // How many snapshots are kept here, and at the disk.
    [[nodiscard]] qsizetype keptHere() const {
        return Restic::snapshots(snapshots().place().repository, {}).value_or(QList<Restic::Snapshot>{}).size();
    }
    [[nodiscard]] qsizetype keptOnDisk() const {
        const auto disk = destinations().find(u"usb"_s);
        const auto repository = destinations().repositoryOf(disk.value_or(SnapshotDestination{}));
        return repository ? Restic::snapshots(*repository, {}).value_or(QList<Restic::Snapshot>{}).size() : -1;
    }
};

// A home of the test's own, where the built omabook runs.
struct Home {
    QTemporaryDir dir;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    QString library = dir.filePath(u"Library"_s);
    QString disk = dir.filePath(u"usb/omabook"_s);
    QString key; // the disk's recovery key

    Home() {
        for (const auto &[name, folder] : {std::pair{"HOME", "home"},
                                           {"XDG_CONFIG_HOME", "home/.config"},
                                           {"XDG_CACHE_HOME", "home/.cache"},
                                           {"XDG_DATA_HOME", "home/.local/share"},
                                           {"XDG_STATE_HOME", "home/.local/state"}})
            environment.insert(QString::fromLatin1(name), dir.filePath(QString::fromLatin1(folder)));
        environment.insert(u"QT_QPA_PLATFORM"_s, u"offscreen"_s);
        environment.remove(u"CREDENTIALS_DIRECTORY"_s);
    }

    [[nodiscard]] std::pair<int, QString> omabook(const QStringList &arguments, const QByteArray &typed = {}) const {
        QProcess process;
        process.setProcessEnvironment(environment);
        process.start(QStringLiteral(OMABOOK_BINARY), arguments);
        process.write(typed);
        process.closeWriteChannel();
        process.waitForFinished(120000);
        return std::pair{process.exitCode(), QString::fromUtf8(process.readAllStandardOutput() + process.readAllStandardError())};
    }

    // A snapshot of the library, copied to a second disk called "usb".
    [[nodiscard]] bool setUp() {
        const QJsonObject config{{u"ai_provider"_s, u"off"_s}, {u"library"_s, library}};
        if (!QDir().mkpath(dir.filePath(u"home/.config/omabook"_s)) || !QDir().mkpath(dir.filePath(u"usb"_s))
            || !Fixtures::write(dir.filePath(u"home/.config/omabook/config.json"_s), QJsonDocument(config).toJson()))
            return false;
        if (omabook({u"snapshot"_s, u"setup"_s, u"--repository"_s, dir.filePath(u"repository"_s)}).first != 0)
            return false;
        {
            Library made(library);
            if (!made.open())
                return false;
        }
        if (omabook({u"snapshot"_s, u"now"_s}).first != 0)
            return false;
        const auto [added, said] = omabook({u"snapshot"_s, u"destination"_s, u"add"_s, u"usb"_s, disk, u"--json"_s});
        key = QJsonDocument::fromJson(said.toUtf8()).object().value("recovery_key"_L1).toString();
        return added == 0 && !key.isEmpty() && omabook({u"snapshot"_s, u"destination"_s, u"copy"_s}).first == 0;
    }
    // The ids of the snapshots kept on the disk, opened with its recovery key alone.
    [[nodiscard]] QStringList onDisk() const {
        QProcessEnvironment given = QProcessEnvironment::systemEnvironment();
        given.insert(u"RESTIC_PASSWORD"_s, key);
        QProcess restic;
        restic.setProcessEnvironment(given);
        restic.start(u"restic"_s, {u"--repo"_s, disk, u"snapshots"_s, u"--json"_s});
        restic.waitForFinished(120000);
        QStringList ids;
        for (const QJsonValue snapshot : QJsonDocument::fromJson(restic.readAllStandardOutput()).array())
            ids << snapshot["id"_L1].toString();
        return ids;
    }
    [[nodiscard]] qsizetype destinations() const {
        const auto [listed, list] = omabook({u"snapshot"_s, u"destination"_s, u"list"_s, u"--json"_s});
        return listed == 0 ? QJsonDocument::fromJson(list.toUtf8())["destinations"_L1].toArray().size() : -1;
    }
};

} // namespace

class DestinationForgetTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY2(!QStandardPaths::findExecutable(u"restic"_s).isEmpty(), "restic is one of Omabook's dependencies"); }

    void everySnapshotKeptAtADestinationIsShownThenForgottenThereAlone() {
        Computer computer;
        QVERIFY(computer.setUp());
        QCOMPARE(computer.keptOnDisk(), 2);

        // The newest of the library in use goes too: this computer keeps it still.
        const auto kept = computer.forgetting().keptAt(u"usb"_s);
        QVERIFY2(kept, qPrintable(Fixtures::whyNot(kept)));
        QCOMPARE(kept->place, SnapshotForgetting::Place::at(u"usb"_s));
        QCOMPARE(kept->snapshots.size(), 2);
        QCOMPARE(computer.keptOnDisk(), 2);

        const auto forgotten = computer.forgetting().forgetAt(*kept);
        QVERIFY2(forgotten, qPrintable(Fixtures::whyNot(forgotten)));
        QCOMPARE(computer.keptOnDisk(), 0);
        QCOMPARE(computer.keptHere(), 2);
    }

    void aDestinationThatIsNoneIsRefused() {
        Computer computer;
        QVERIFY(computer.setUp());
        const auto kept = computer.forgetting().keptAt(u"elsewhere"_s);
        QVERIFY(!kept);
        QCOMPARE(kept.error().code(), Failure::Code::DestinationUnknown);
    }

    void forgettingADestinationLeavesWhatIsKeptThereByDefault() {
        Home home;
        QVERIFY(home.setUp());
        const QStringList before = home.onDisk();
        QCOMPARE(before.size(), 1);

        // Enter, or nothing typed, leaves them.
        const auto [left, said] = home.omabook({u"snapshot"_s, u"destination"_s, u"forget"_s, u"usb"_s}, "\n");
        QVERIFY2(left == 0, qPrintable(said));
        QVERIFY2(said.contains(u"[y/N]"_s), qPrintable(said));
        QVERIFY2(said.contains(u"recovery key"_s) && said.contains(u"can't be opened"_s), qPrintable(said));
        QCOMPARE(home.destinations(), 0);
        QCOMPARE(home.onDisk(), before);
    }

    void leavingThemByFlagAsksNothing() {
        Home home;
        QVERIFY(home.setUp());
        const auto [left, said] = home.omabook({u"snapshot"_s, u"destination"_s, u"forget"_s, u"usb"_s, u"--leave-snapshots"_s});
        QVERIFY2(left == 0, qPrintable(said));
        QVERIFY2(!said.contains(u"[y/N]"_s), qPrintable(said));
        QVERIFY2(said.contains(u"can't be opened"_s), qPrintable(said));
        QCOMPARE(home.destinations(), 0);
        QCOMPARE(home.onDisk().size(), 1);
    }

    void forgettingThemShowsWhatGoesThenForgetsThemBeforeTheDestination() {
        Home home;
        QVERIFY(home.setUp());
        const QString id = home.onDisk().value(0);

        // Typed yes.
        const auto [forgot, said] = home.omabook({u"snapshot"_s, u"destination"_s, u"forget"_s, u"usb"_s}, "y\n");
        QVERIFY2(forgot == 0, qPrintable(said));
        QVERIFY2(said.contains(id.left(8)), qPrintable(said));
        QVERIFY2(said.indexOf(id.left(8)) < said.indexOf(u"[y/N]"_s), qPrintable(said));
        QCOMPARE(home.destinations(), 0);
        QVERIFY(home.onDisk().isEmpty());
    }

    void forgettingThemByFlagShowsWhatGoesAndAsksNothing() {
        Home home;
        QVERIFY(home.setUp());
        const QString id = home.onDisk().value(0);
        const auto [forgot, said] = home.omabook({u"snapshot"_s, u"destination"_s, u"forget"_s, u"usb"_s, u"--forget-snapshots"_s});
        QVERIFY2(forgot == 0, qPrintable(said));
        QVERIFY2(said.contains(id.left(8)) && !said.contains(u"[y/N]"_s), qPrintable(said));
        QCOMPARE(home.destinations(), 0);
        QVERIFY(home.onDisk().isEmpty());
        // Here they stay.
        const auto [listed, list] = home.omabook({u"snapshot"_s, u"list"_s, u"--json"_s});
        QCOMPARE(QJsonDocument::fromJson(list.toUtf8())["snapshots"_L1].toArray().size(), 1);
    }

    void aDestinationNotReachedKeepsItsSecretsWhenItsSnapshotsAreToGo() {
        Home home;
        QVERIFY(home.setUp());
        QVERIFY(QDir().rename(home.disk, home.dir.filePath(u"elsewhere"_s)));
        const auto [refused, said] = home.omabook({u"snapshot"_s, u"destination"_s, u"forget"_s, u"usb"_s, u"--forget-snapshots"_s});
        QVERIFY2(refused == 1, qPrintable(said));
        QVERIFY2(said.contains(u"--leave-snapshots"_s), qPrintable(said));
        QCOMPARE(home.destinations(), 1);
    }
};

QTEST_MAIN(DestinationForgetTests)
#include "destinationforget_tests.moc"
