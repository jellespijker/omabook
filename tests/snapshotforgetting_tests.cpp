// Forgetting snapshots the person chooses (#434, ADR 0023), with the real
// restic in folders of the test's own: what would go is shown first and
// nothing changes until it is forgotten, an id that names none or more than
// one is refused, the newest snapshot of a library in use is kept, and a
// forget asked while a snapshot is being taken waits for it, saying so.

#include <QElapsedTimer>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <atomic>
#include <chrono>
#include <thread>

#include "bookmeta.h"
#include "fixtures.h"
#include "library.h"
#include "restic.h"
#include "snapshotforgetting.h"
#include "snapshots.h"
#include "snapshotturn.h"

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
    // The forgetting of this computer's snapshots, with the library in use.
    [[nodiscard]] SnapshotForgetting forgetting() const {
        return SnapshotForgetting(SnapshotPlace::in(state), {Snapshots::libraryTagOf(library)});
    }
};

[[nodiscard]] QStringList idsOf(const QList<Restic::Snapshot> &snapshots) {
    QStringList ids;
    for (const Restic::Snapshot &snapshot : snapshots)
        ids << snapshot.id;
    return ids;
}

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
        QCOMPARE(plan->places.first().place, SnapshotForgetting::here);
        QCOMPARE(idsOf(plan->places.first().snapshots), QStringList{second});
        QCOMPARE(computer.kept(), (QStringList{first, second, third}));

        const auto done = computer.forgetting().forget(*plan);
        QVERIFY2(done, qPrintable(Fixtures::whyNot(done)));
        QCOMPARE(done->reached, QStringList{SnapshotForgetting::here});
        QVERIFY(done->notReached.isEmpty());
        QCOMPARE(computer.kept(), (QStringList{first, third}));
        // The room only it took is given back.
        const auto after = Restic::size(computer.snapshots().place().repository);
        QVERIFY(after);
        QVERIFY2(*after < *before, qPrintable(u"%1 then %2"_s.arg(*before).arg(*after)));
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
};

QTEST_MAIN(SnapshotForgettingTests)
#include "snapshotforgetting_tests.moc"
