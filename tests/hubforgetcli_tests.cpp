// Forgetting the hub's own snapshots from the owner's computer's command line
// (#438, the spec's story 18, ADR 0023): `omabook snapshot forget <id…> --hub`
// asks the hub over this computer's session, a dry run unless told --yes,
// and prints the hub's answer as it prints this computer's own.
//
// The hub's daemon and this computer each run this build's omabook, in homes
// of the test's own, through a stand-in for the hub's sshd (hubreal.h); the
// hub's snapshots are made by restic itself (oldsnapshots.h).

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QtTest>

#include "hubplace.h"
#include "hubreal.h"
#include "oldsnapshots.h"
#include "restic.h"
#include "snapshots.h"

using namespace HubReal;
using namespace Qt::StringLiterals;

class HubForgetCliTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY2(!QStandardPaths::findExecutable(u"restic"_s).isEmpty(), "restic is one of Omabook's dependencies"); }

    void theOwnersComputerForgetsTheHubsSnapshotsAfterADryRun() {
        const Computers computers;
        const auto [linked, why] = computers.omabook(u"here"_s, {u"hub"_s, u"add"_s, u"hub"_s, u"--name"_s, u"laptop"_s});
        QVERIFY2(linked == 0, qPrintable(why));
        const auto [setUp, setUpSaid] = computers.omabook(
            u"there"_s, {u"snapshot"_s, u"setup"_s, u"--hub"_s, u"--repository"_s, computers.hubHome() + u"/repository"_s});
        QVERIFY2(setUp == 0, qPrintable(setUpSaid));
        const HubPlace place(HubPlace::Folders{.state = computers.hubHome() + u"/state/omabook-hub"_s,
                                               .runtime = computers.hubHome() + u"/runtime/omabook-hub"_s,
                                               .credentials = {}});
        const ResticRepository repository = SnapshotPlace::ofHub(place).repository;
        QVERIFY(!repository.password.isEmpty());
        QVERIFY(OldSnapshots::take(repository, computers.dir.filePath(u"gone"_s), u"library:0000aaaa0000aaaa"_s, 2, 1));
        const auto kept = [&repository] {
            QStringList ids;
            for (const Restic::Snapshot &snapshot : Restic::snapshots(repository, {}).value_or(QList<Restic::Snapshot>{}))
                ids << snapshot.id;
            return ids;
        };
        const QStringList both = kept();
        QCOMPARE(both.size(), 2);
        QProcess daemon;
        const QString started = startDaemon(daemon, computers.hubHome());
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const auto stopped = qScopeGuard([&daemon] { stop(daemon); });

        // A dry run unless told yes, printed as this computer's own are.
        const QString first = both.first().left(8);
        const auto [looked, lookSaid] = computers.omabook(u"here"_s, {u"snapshot"_s, u"forget"_s, first, u"--hub"_s});
        QVERIFY2(looked == 0, qPrintable(lookSaid));
        QVERIFY2(lookSaid.contains(u"the hub at hub"_s) && lookSaid.contains(u"here, giving back about"_s) && lookSaid.contains(first)
                     && lookSaid.contains(u"--yes"_s),
                 qPrintable(lookSaid));
        QVERIFY(kept().contains(both.first())); // only shown; the daemon takes its own moment snapshot as it starts
        // The hub named, as JSON.
        const auto [asked, json] = computers.omabook(u"here"_s, {u"snapshot"_s, u"forget"_s, first, u"--hub=hub"_s, u"--json"_s});
        QVERIFY2(asked == 0, qPrintable(json));
        const QJsonObject plan = QJsonDocument::fromJson(json.toUtf8()).object();
        QVERIFY2(plan["dry_run"_L1].toBool(), qPrintable(json));
        QVERIFY(plan["places"_L1][0]["here"_L1].toBool());
        QCOMPARE(plan["places"_L1][0]["snapshots"_L1][0]["id"_L1].toString(), both.first());
        // An id the hub has none of: its refusal, as it said it.
        const auto [unknown, unknownSaid] = computers.omabook(u"here"_s, {u"snapshot"_s, u"forget"_s, u"0000zzzz"_s, u"--hub"_s});
        QVERIFY2(unknown != 0 && unknownSaid.contains(u"0000zzzz"_s), qPrintable(unknownSaid));

        const auto [forgot, forgotSaid] = computers.omabook(u"here"_s, {u"snapshot"_s, u"forget"_s, first, u"--hub"_s, u"--yes"_s});
        QVERIFY2(forgot == 0 && forgotSaid.contains(u"Forgotten here"_s), qPrintable(forgotSaid));
        QVERIFY(!kept().contains(both.first()));
        QVERIFY(kept().contains(both.last()));
    }
};

QTEST_GUILESS_MAIN(HubForgetCliTests)
#include "hubforgetcli_tests.moc"
