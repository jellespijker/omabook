// The Snapshots panel (#185), from the settings, the library's menu and its
// key: snapshots set up with the recovery key shown once, one taken now, the
// list filtered, the diff against now, a book put back from it after asking
// with the moment snapshot to undo it, the whole library into a new folder
// only, the destinations added, tested and taken off, the warnings in red,
// and chosen snapshots forgotten after the dry run and its warning (#440).
// In a repository and a library of the test's own, with restic. Surveyed in
// German, under fingers and right to left.

#include <QDir>
#include <QQuickStyle>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>
#include <utility>

#include "bookmeta.h"
#include "desk.h"
#include "failure.h"
#include "fakeresticserver.h"
#include "library.h"
#include "restic.h"
#include "snapshotdesk.h"
#include "snapshotdestinations.h"
#include "snapshotforgetting.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

// restic, run on the worker, can take a while on a busy machine.
constexpr int slow = 60000;

[[nodiscard]] qint64 entry(Library &library, const QString &title) {
    BookMeta meta;
    meta.title = title;
    meta.authors = {"Edda Marlowe"};
    return library.addEntry(meta, true).id;
}

[[nodiscard]] bool rename(Library &library, qint64 id, const QString &title) {
    BookMeta meta = library.book(id)->meta;
    meta.title = title;
    return library.setMeta(id, meta);
}

[[nodiscard]] QString titleOf(const Library &library, qint64 id) {
    const auto book = library.book(id);
    return book ? book->meta.title : QString();
}

} // namespace

class SnapshotsPanelTests : public QObject {
    Q_OBJECT

    static QVariant value(const Desk &desk, const QString &name, const char *property) {
        QObject *found = desk.find(name);
        return found ? found->property(property) : QVariant();
    }
    static QString text(const Desk &desk, const QString &name) {
        QObject *item = onScreen(desk, name);
        return item ? item->property("text").toString() : value(desk, name, "text").toString();
    }
    // The item of that name on screen. A list made again (each answer of the
    // panel's is a new one) leaves the old items for a moment, out of sight,
    // so the first of the name found may be one of those.
    static QQuickItem *onScreen(const Desk &desk, const QString &name, bool pressable = false) {
        QList<QQuickItem *> items{desk.window->contentItem()};
        while (!items.isEmpty()) {
            QQuickItem *item = items.takeFirst();
            if (!item->isVisible())
                continue;
            if (item->objectName() == name && item->width() > 0 && item->height() > 0 && (!pressable || item->isEnabled()))
                return item;
            items << item->childItems();
        }
        return nullptr;
    }
    static bool shown(const Desk &desk, const QString &name) { return onScreen(desk, name) != nullptr; }
    static bool focused(const Desk &desk, const QString &name) {
        const QQuickItem *item = onScreen(desk, name);
        return item != nullptr && item->hasActiveFocus();
    }
    // How many snapshots the destination `name` holds; -1 when they can't be read.
    static qsizetype keptAt(const SnapshotDestinations &destinations, const QString &name) {
        const auto destination = destinations.find(name);
        if (!destination)
            return -1;
        const auto repository = destinations.repositoryOf(*destination);
        if (!repository)
            return -1;
        const auto held = Restic::snapshots(*repository, {});
        return held ? held->size() : -1;
    }
    static void press(const Desk &desk, const QString &name) {
        QVERIFY2(QTest::qWaitFor([&] { return onScreen(desk, name, true) != nullptr; }, 5000), qPrintable(name));
        QVERIFY(QMetaObject::invokeMethod(onScreen(desk, name, true), "clicked"));
    }
    static void type(const Desk &desk, const QString &name, const QString &words) {
        QObject *field = desk.find(name);
        QVERIFY2(field, qPrintable(name));
        QVERIFY(field->setProperty("text", words));
    }
    // Nothing being done any more.
    static bool idle(const Desk &desk) {
        return QTest::qWaitFor([&] { return desk.snapshotDesk->doing().isEmpty(); }, slow);
    }
    static bool open(Desk &desk) {
        desk.call("showSnapshots");
        return desk.waitForPopup() && value(desk, "snapshots", "opened").toBool() && idle(desk);
    }
    // Set up in the test's own repository, with a snapshot of the library as it is.
    static bool setUpWithOne(Desk &desk) {
        desk.snapshotDesk->setUp(desk.dir.filePath("repository"));
        if (!idle(desk) || !desk.snapshotDesk->ready())
            return false;
        desk.snapshotDesk->takeNow();
        return idle(desk) && desk.snapshotDesk->snapshots().size() == 1;
    }

    QStringList found;
    void look(Desk &desk, const QString &state) {
        QVERIFY2(desk.pictured(), qPrintable(state));
        Survey survey{desk.window, desk.touch, {}};
        survey.walk();
        const QString where = QString("%1%2 %3x%4 %5")
                                  .arg(QString::fromLatin1(desk.language), desk.touch ? " touch" : "")
                                  .arg(desk.window->width())
                                  .arg(desk.window->height())
                                  .arg(state);
        for (const QString &problem : std::as_const(survey.problems))
            if (!found.contains(where + " — " + problem))
                found << where + " — " + problem;
        desk.shot(QString("snapshots-%1%2-%3-%4x%5")
                      .arg(QString::fromLatin1(desk.language), desk.touch ? "-touch" : "", state)
                      .arg(desk.window->width())
                      .arg(desk.window->height()));
    }

private slots:
    void initTestCase() {
        QQuickStyle::setStyle("Material");
        QVERIFY2(!QStandardPaths::findExecutable("restic").isEmpty(), "restic is one of Omabook's dependencies");
    }

    // From the settings: not set up, so set up here, the key shown once; then a snapshot now, and the list.
    void setUpAndTakeOneNow() {
        Desk desk("en", {}, false);
        QVERIFY(entry(*desk.backend->library(), "Moss") > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.call("showSettings");
        QVERIFY(desk.waitForPopup());
        QVERIFY2(text(desk, "snapshotsSummary").startsWith("Not set up"), qPrintable(text(desk, "snapshotsSummary")));
        press(desk, "openSnapshots");
        QTRY_VERIFY(value(desk, "snapshots", "opened").toBool());
        QVERIFY(idle(desk));
        QVERIFY(shown(desk, "snapshotSetUp"));
        QVERIFY(!shown(desk, "snapshotNow"));

        const QString repository = desk.dir.filePath("repository");
        type(desk, "snapshotRepository", repository);
        press(desk, "snapshotSetUp");
        QVERIFY(idle(desk));
        QVERIFY2(!desk.snapshotDesk->failed(), qPrintable(desk.snapshotDesk->status()));
        QVERIFY(desk.snapshotDesk->ready());
        QCOMPARE(desk.snapshotDesk->repository(), repository);
        QTRY_VERIFY(shown(desk, "snapshotKey"));
        QCOMPARE(text(desk, "snapshotKeyText").remove('-').size(), 32);
        QVERIFY(QFileInfo::exists(repository + "/config"));
        // Shown this once: gone once kept, and not shown again.
        press(desk, "snapshotKeyKept");
        QTRY_VERIFY(!shown(desk, "snapshotKey"));
        QVERIFY(desk.snapshotDesk->recoveryKey().isEmpty());

        QTRY_VERIFY(shown(desk, "snapshotsNone"));
        press(desk, "snapshotNow");
        QVERIFY(idle(desk));
        QVERIFY2(text(desk, "snapshotsStatus").startsWith("Snapshot ") && text(desk, "snapshotsStatus").endsWith(" taken."),
                 qPrintable(text(desk, "snapshotsStatus")));
        QTRY_COMPARE(value(desk, "snapshotList", "count").toInt(), 1);
        QVERIFY2(text(desk, "snapshotNewest").contains("Taken when asked"), qPrintable(text(desk, "snapshotNewest")));
        // Nothing changed since: none taken.
        press(desk, "snapshotNow");
        QVERIFY(idle(desk));
        QVERIFY2(text(desk, "snapshotsStatus").startsWith("Nothing changed since snapshot"), qPrintable(text(desk, "snapshotsStatus")));
        QCOMPARE(desk.snapshotDesk->snapshots().size(), 1);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // Every choice of the list's filter shows whole beside it, in every language (#298).
    void theFiltersChoicesShowWhole() {
        for (const char *language : {"en", "de", "nl", "fr", "es-MX"}) {
            Desk desk(language, {}, false);
            QVERIFY(entry(*desk.backend->library(), "Moss") > 0);
            QVERIFY(setUpWithOne(desk));
            QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
            QVERIFY(desk.resize({1600, 1000}));
            QVERIFY(open(desk));
            QTRY_VERIFY(shown(desk, "snapshotKinds"));
            QObject *kinds = desk.find("snapshotKinds");
            for (int choice = 0; choice < 3; ++choice) {
                QVERIFY(kinds->setProperty("currentIndex", choice));
                desk.settle();
                const auto *said = kinds->property("contentItem").value<QQuickItem *>();
                QVERIFY(said);
                const auto room = [said] {
                    return said->width() - said->property("leftPadding").toReal() - said->property("rightPadding").toReal()
                           - said->property("contentWidth").toReal();
                };
                QVERIFY2(QTest::qWaitFor([&room] { return room() >= -0.5; }, 2000),
                         qPrintable(QString("%1: %2 is cut by %3").arg(language, said->property("text").toString()).arg(-room())));
            }
        }
    }

    // The diff against now, a book put back after asking, and undone from the moment snapshot taken first.
    void aBookPutBackFromTheDiffAndUndone() {
        Desk desk("en", {}, false);
        Library &library = *desk.backend->library();
        const qint64 moss = entry(library, "Moss");
        QVERIFY(setUpWithOne(desk));
        QVERIFY(rename(library, moss, "Moss, Renamed"));
        QVERIFY(entry(library, "Granite") > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(open(desk));
        QTRY_COMPARE(value(desk, "snapshotList", "count").toInt(), 1);

        press(desk, "snapshotCompare");
        QVERIFY(idle(desk));
        QTRY_VERIFY(shown(desk, "snapshotBookChanged"));
        QVERIFY2(text(desk, "snapshotDiffFrom").contains("Taken when asked"), qPrintable(text(desk, "snapshotDiffFrom")));
        QVERIFY(shown(desk, "snapshotBookAdded"));
        QVERIFY(!shown(desk, "snapshotBookRemoved"));
        const QVariantMap books = desk.snapshotDesk->diff().value("books").toMap();
        QCOMPARE(books.value("added").toList().size(), 1);
        QCOMPARE(books.value("changed").toList().size(), 1);
        const QVariantMap changed = books.value("changed").toList().first().toMap();
        QCOMPARE(changed.value("title").toString(), QString("Moss, Renamed"));

        // Asked first: what changes, from now to the snapshot, and nothing put back yet.
        press(desk, "snapshotPutBack");
        QVERIFY(idle(desk));
        QTRY_VERIFY(shown(desk, "snapshotPutBackAsk"));
        QVERIFY(shown(desk, "snapshotPutBackDetails"));
        QCOMPARE(titleOf(library, moss), QString("Moss, Renamed"));
        press(desk, "snapshotPutBackCancel");
        QTRY_VERIFY(!shown(desk, "snapshotPutBackAsk"));
        QCOMPARE(titleOf(library, moss), QString("Moss, Renamed"));

        press(desk, "snapshotPutBack");
        QVERIFY(idle(desk));
        QTRY_VERIFY(shown(desk, "snapshotPutBackYes"));
        press(desk, "snapshotPutBackYes");
        QVERIFY(idle(desk));
        QVERIFY2(!desk.snapshotDesk->failed(), qPrintable(desk.snapshotDesk->status()));
        QCOMPARE(titleOf(library, moss), QString("Moss"));
        // A moment snapshot was taken first, and is the undo.
        const QString undo = desk.snapshotDesk->restored().value("undo").toString();
        QVERIFY(!undo.isEmpty());
        QVERIFY2(text(desk, "snapshotsStatus").contains(undo.left(8)), qPrintable(text(desk, "snapshotsStatus")));
        QCOMPARE(desk.snapshotDesk->snapshots().size(), 2);
        QCOMPARE(desk.snapshotDesk->snapshots().first().toMap().value("reason").toString(), QString("restore"));
        QVERIFY(shown(desk, "snapshotUndo"));
        // The comparison is made again: the book differs no more, nor is it offered to put back (#297).
        QCOMPARE(desk.snapshotDesk->diff().value("books").toMap().value("changed").toList().size(), 0);
        QTRY_VERIFY(!shown(desk, "snapshotBookChanged") && !shown(desk, "snapshotPutBack"));
        QVERIFY(shown(desk, "snapshotBookAdded"));

        press(desk, "snapshotUndo");
        QVERIFY(idle(desk));
        QVERIFY2(!desk.snapshotDesk->failed(), qPrintable(desk.snapshotDesk->status()));
        QCOMPARE(titleOf(library, moss), QString("Moss, Renamed"));
        QCOMPARE(desk.snapshotDesk->diff().value("books").toMap().value("changed").toList().size(), 1);
        QTRY_VERIFY(shown(desk, "snapshotPutBack"));

        // The list again, filtered: the moment snapshots before a restore, and no nightly one.
        press(desk, "snapshotsBack");
        QTRY_VERIFY(shown(desk, "snapshotList"));
        type(desk, "snapshotFilter", "before a restore");
        QTRY_COMPARE(value(desk, "snapshotList", "count").toInt(), desk.snapshotDesk->snapshots().size() - 1);
        type(desk, "snapshotFilter", "");
        QObject *kinds = desk.find("snapshotKinds");
        QVERIFY(kinds);
        QVERIFY(kinds->setProperty("currentIndex", 1));
        QVERIFY(QMetaObject::invokeMethod(kinds, "activated", Q_ARG(int, 1)));
        QTRY_VERIFY(shown(desk, "snapshotsNone"));
        QCOMPARE(text(desk, "snapshotsNone"), QString("No snapshot fits the filter."));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // Between two snapshots, the later one picked as the other side.
    void aDiffBetweenTwoSnapshots() {
        Desk desk("en", {}, false);
        Library &library = *desk.backend->library();
        QVERIFY(entry(library, "Moss") > 0);
        QVERIFY(setUpWithOne(desk));
        QVERIFY(entry(library, "Granite") > 0);
        desk.snapshotDesk->takeNow();
        QVERIFY(idle(desk));
        QVERIFY(entry(library, "Small Hours") > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(open(desk));
        const QString first = desk.snapshotDesk->snapshots().last().toMap().value("id").toString();
        const QString second = desk.snapshotDesk->snapshots().first().toMap().value("id").toString();
        desk.snapshotDesk->compare(first, "");
        QVERIFY(idle(desk));
        QCOMPARE(desk.snapshotDesk->diff().value("books").toMap().value("added").toList().size(), 2);
        desk.snapshotDesk->compare(first, second);
        QVERIFY(idle(desk));
        const QVariantList added = desk.snapshotDesk->diff().value("books").toMap().value("added").toList();
        QCOMPARE(added.size(), 1);
        QCOMPARE(added.first().toMap().value("title").toString(), QString("Granite"));
        QCOMPARE(desk.snapshotDesk->diff().value("to").toMap().value("id").toString(), second);
    }

    // The whole library goes into a new folder, never over the one in use, and can be opened from there.
    void theWholeLibraryIntoANewFolderOnly() {
        Desk desk("en", {}, false);
        Library &library = *desk.backend->library();
        const qint64 moss = entry(library, "Moss");
        QVERIFY(setUpWithOne(desk));
        QVERIFY(rename(library, moss, "Moss, Renamed"));
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(open(desk));
        press(desk, "snapshotRestoreWhole");
        QTRY_VERIFY(shown(desk, "snapshotWholeFolder"));
        QVERIFY2(text(desk, "snapshotWholeFolder").startsWith(library.root() + " "), qPrintable(text(desk, "snapshotWholeFolder")));

        // Over the library in use: refused, in red, and nothing changed.
        type(desk, "snapshotWholeFolder", library.root());
        press(desk, "snapshotWholeRestore");
        QVERIFY(idle(desk));
        QVERIFY(desk.snapshotDesk->failed());
        QVERIFY(shown(desk, "snapshotsStatus"));
        QCOMPARE(titleOf(library, moss), QString("Moss, Renamed"));

        const QString folder = desk.dir.filePath("Restored");
        type(desk, "snapshotWholeFolder", folder);
        press(desk, "snapshotWholeRestore");
        QVERIFY(idle(desk));
        QVERIFY2(!desk.snapshotDesk->failed(), qPrintable(desk.snapshotDesk->status()));
        QCOMPARE(desk.snapshotDesk->restoredInto(), folder);
        Library restored(folder);
        QVERIFY(restored.open());
        QCOMPARE(restored.books().size(), 1);
        QCOMPARE(restored.books().first().meta.title, QString("Moss"));
        QCOMPARE(titleOf(library, moss), QString("Moss, Renamed"));
        QTRY_VERIFY(shown(desk, "snapshotOpenRestored"));
        press(desk, "snapshotOpenRestored");
        QTRY_COMPARE(desk.backend->libraryPath(), folder);
        QTRY_VERIFY(!value(desk, "snapshots", "opened").toBool());
    }

    // A second disk added, its key shown once, tested, and taken off again after asking.
    void aDestinationAddedTestedAndRemoved() {
        Desk desk("en", {}, false);
        QVERIFY(entry(*desk.backend->library(), "Moss") > 0);
        QVERIFY(setUpWithOne(desk));
        QVERIFY(QDir().mkpath(desk.dir.filePath("second-disk")));
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(open(desk));
        QVERIFY2(text(desk, "snapshotBackedUp").startsWith("Not backed up yet"), qPrintable(text(desk, "snapshotBackedUp")));
        press(desk, "openDestinations");
        QTRY_VERIFY(shown(desk, "snapshotDestinationName"));
        type(desk, "snapshotDestinationName", "second-disk");
        type(desk, "snapshotDestinationLocation", desk.dir.filePath("second-disk/snapshots"));
        press(desk, "snapshotDestinationAdd");
        QVERIFY(idle(desk));
        QVERIFY2(!desk.snapshotDesk->failed(), qPrintable(desk.snapshotDesk->status()));
        QTRY_VERIFY(shown(desk, "snapshotKey"));
        QCOMPARE(desk.snapshotDesk->recoveryKey().value("for").toString(), QString("second-disk"));
        QCOMPARE(desk.snapshotDesk->destinations().size(), 1);
        QTRY_VERIFY(shown(desk, "snapshotDestination"));
        QVERIFY(text(desk, "snapshotDestinationName").isEmpty());

        press(desk, "snapshotDestinationTest");
        QVERIFY(idle(desk));
        QVERIFY2(!desk.snapshotDesk->failed(), qPrintable(desk.snapshotDesk->status()));
        QTRY_VERIFY(shown(desk, "snapshotDestinationTested"));
        QCOMPARE(text(desk, "snapshotDestinationTested"), QString("Reached. It holds no snapshot yet."));

        // A name it can't have is refused, and said why.
        type(desk, "snapshotDestinationName", "Not A Name");
        type(desk, "snapshotDestinationLocation", desk.dir.filePath("second-disk/other"));
        press(desk, "snapshotDestinationAdd");
        QVERIFY(idle(desk));
        QVERIFY(desk.snapshotDesk->failed());
        QCOMPARE(desk.snapshotDesk->destinations().size(), 1);

        press(desk, "snapshotDestinationRemove");
        QTRY_VERIFY(shown(desk, "snapshotDestinationRemoveYes"));
        QVERIFY(idle(desk));
        // It holds none: there is nothing to forget there.
        QTRY_VERIFY(shown(desk, "snapshotDestinationKept"));
        QVERIFY(!shown(desk, "snapshotDestinationRemoveForget"));
        QCOMPARE(desk.snapshotDesk->destinations().size(), 1);
        press(desk, "snapshotDestinationRemoveYes");
        QVERIFY(idle(desk));
        QCOMPARE(desk.snapshotDesk->destinations().size(), 0);
        QTRY_VERIFY(!shown(desk, "snapshotDestination"));
        // What was kept there stays.
        QVERIFY(QFileInfo::exists(desk.dir.filePath("second-disk/snapshots/config")));
    }

    // Taking a destination off asks what the command line asks (#437): what
    // is kept there is shown, the dry run, and stays unless forgotten there too.
    void aDestinationRemovedAsksAboutWhatIsKeptThere() {
        Desk desk("en", {}, false);
        QVERIFY(entry(*desk.backend->library(), "Moss") > 0);
        QVERIFY(setUpWithOne(desk));
        QVERIFY(QDir().mkpath(desk.dir.filePath("second-disk")));
        desk.snapshotDesk->addDestination("second-disk", desk.dir.filePath("second-disk/snapshots"), {}, {});
        QVERIFY(idle(desk));
        const SnapshotDestinations destinations(SnapshotPlace::in(desk.dir.filePath("snapshots")));
        QVERIFY(destinations.copyAll(QDateTime::currentDateTime()).failed.isEmpty());
        QCOMPARE(keptAt(destinations, "second-disk"), 1);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(open(desk));
        press(desk, "openDestinations");
        QTRY_VERIFY(shown(desk, "snapshotDestination"));

        press(desk, "snapshotDestinationRemove");
        QVERIFY(idle(desk));
        QTRY_VERIFY(shown(desk, "snapshotDestinationKept"));
        QVERIFY2(text(desk, "snapshotDestinationKept").contains("Kept there"), qPrintable(text(desk, "snapshotDestinationKept")));
        const QVariantMap kept = desk.snapshotDesk->keptAtDestination();
        QCOMPARE(kept.value("place").toString(), QString("second-disk"));
        QCOMPARE(kept.value("snapshots").toList().size(), 1);
        QVERIFY(kept.contains("freed"));
        QCOMPARE(keptAt(destinations, "second-disk"), 1); // only shown

        press(desk, "snapshotDestinationRemoveForget");
        QVERIFY(idle(desk));
        QVERIFY2(!desk.snapshotDesk->failed(), qPrintable(desk.snapshotDesk->status()));
        QCOMPARE(desk.snapshotDesk->destinations().size(), 0);
        QVERIFY(QDir(desk.dir.filePath("second-disk/snapshots/snapshots")).isEmpty());
        QVERIFY(desk.snapshotDesk->keptAtDestination().isEmpty());
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // The dialog goes by the rule the command line goes by (#436, LibraryUse):
    // the newest of a library a hub keeps for the person's other computers stays.
    void theNewestOfALibraryAHubKeepsStaysInTheDialogToo() {
        const QTemporaryDir dir;
        const SnapshotContents contents{.settingsFile = dir.filePath("config.json"), .pluginsFolder = dir.filePath("plugins")};
        const QString library = dir.filePath("Library");
        Snapshots made(SnapshotPlace::in(dir.filePath("snapshots")), contents);
        QVERIFY(made.setUp(dir.filePath("repository")));
        QString device, newest;
        {
            Library old(dir.filePath("Old library"));
            QVERIFY(old.open());
            QVERIFY(entry(old, "Moss") > 0);
            device = Spaces::deviceId(old);
            const auto taken = Snapshots(SnapshotPlace::in(dir.filePath("snapshots")), contents).take(old, SnapshotReason::Asked);
            QVERIFY(taken);
            newest = taken->id;
        }
        QStringList asked;
        SnapshotDesk desk(
            SnapshotPlace::in(dir.filePath("snapshots")), contents, [library] { return library; }, {},
            SnapshotDesk::InUse{.libraries = [] { return QStringList{"Other library"}; },
                                .of =
                                    [&asked, device](const QStringList &folders) {
                                        asked = folders;
                                        return SnapshotForgetting::InUse{
                                            .tags = {}, .devices = {{device, "hub"}}, .hubs = {"hub"}, .unasked = {}};
                                    }});
        desk.planForget({newest});
        QVERIFY(QTest::qWaitFor([&] { return desk.doing().isEmpty(); }, slow));
        QVERIFY(desk.failed());
        QVERIFY2(desk.status().contains("newest snapshot of a library in use"), qPrintable(desk.status()));
        QVERIFY(desk.forgetPlan().isEmpty());
        QCOMPARE(asked, (QStringList{library, "Other library"}));
    }

    // Rows chosen from the keyboard, what would go shown at each place, the
    // warning before anything goes, and then forgotten here and at the
    // destination that holds a copy (#440). The newest of the library in use is refused.
    void chosenSnapshotsForgottenEverywhereAfterTheWarning() {
        Desk desk("en", {}, false);
        Library &library = *desk.backend->library();
        QVERIFY(entry(library, "Moss") > 0);
        QVERIFY(setUpWithOne(desk));
        QVERIFY(entry(library, "Granite") > 0);
        desk.snapshotDesk->takeNow();
        QVERIFY(idle(desk));
        QVERIFY(QDir().mkpath(desk.dir.filePath("second-disk")));
        desk.snapshotDesk->addDestination("second-disk", desk.dir.filePath("second-disk/snapshots"), {}, {});
        QVERIFY(idle(desk));
        const SnapshotDestinations destinations(SnapshotPlace::in(desk.dir.filePath("snapshots")));
        QVERIFY(destinations.copyAll(QDateTime::currentDateTime()).failed.isEmpty());
        QCOMPARE(keptAt(destinations, "second-disk"), 2);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(open(desk));
        QTRY_COMPARE(value(desk, "snapshotList", "count").toInt(), 2);
        const QString newer = desk.snapshotDesk->snapshots().first().toMap().value("id").toString();
        const QString older = desk.snapshotDesk->snapshots().last().toMap().value("id").toString();
        QVERIFY(!shown(desk, "snapshotForgetChosen"));

        // Down from the filter into the list, down to the older one, and Space chooses it.
        QQuickItem *filter = onScreen(desk, "snapshotFilter");
        QVERIFY(filter);
        filter->forceActiveFocus();
        QTest::keyClick(desk.window, Qt::Key_Down);
        QTest::keyClick(desk.window, Qt::Key_Down);
        QTest::keyClick(desk.window, Qt::Key_Space);
        QTRY_VERIFY(shown(desk, "snapshotForgetChosen"));
        press(desk, "snapshotForgetChosen");
        QVERIFY(idle(desk));
        QVERIFY2(!desk.snapshotDesk->failed(), qPrintable(desk.snapshotDesk->status()));
        // The dry run, for each place: here and the second disk, the older one at each.
        const QVariantList plan = desk.snapshotDesk->forgetPlan();
        QCOMPARE(plan.size(), 2);
        QCOMPARE(plan.at(0).toMap().value("place").toString(), QString("here"));
        QCOMPARE(plan.at(1).toMap().value("place").toString(), QString("second-disk"));
        for (const QVariant &place : plan)
            QCOMPARE(place.toMap().value("snapshots").toList().size(), 1);
        QCOMPARE(plan.at(0).toMap().value("snapshots").toList().first().toMap().value("id").toString(), older);
        QTRY_VERIFY(shown(desk, "snapshotForgetPlace"));
        QVERIFY2(text(desk, "snapshotForgetWarning").contains("Nothing brings a forgotten snapshot back"),
                 qPrintable(text(desk, "snapshotForgetWarning")));
        // Leaving it is where the keyboard starts, and changes nothing.
        QTRY_VERIFY(focused(desk, "snapshotForgetCancel"));
        QTest::keyClick(desk.window, Qt::Key_Space);
        QTRY_VERIFY(shown(desk, "snapshotList"));
        QCOMPARE(desk.snapshotDesk->snapshots().size(), 2);
        QCOMPARE(keptAt(destinations, "second-disk"), 2);

        press(desk, "snapshotForgetChosen");
        QVERIFY(idle(desk));
        QTRY_VERIFY(shown(desk, "snapshotForgetYes"));
        press(desk, "snapshotForgetYes");
        QVERIFY(idle(desk));
        QVERIFY2(!desk.snapshotDesk->failed(), qPrintable(desk.snapshotDesk->status()));
        QTRY_COMPARE(value(desk, "snapshotList", "count").toInt(), 1);
        QCOMPARE(desk.snapshotDesk->snapshots().first().toMap().value("id").toString(), newer);
        QCOMPARE(keptAt(destinations, "second-disk"), 1);
        QVERIFY(!shown(desk, "snapshotForgetChosen"));

        // The newest of the library in use always stays: refused, in red, and nothing goes.
        QVERIFY(QMetaObject::invokeMethod(desk.find("snapshots"), "forgetChosen", Q_ARG(QVariant, QStringList{newer})));
        QVERIFY(idle(desk));
        QVERIFY(desk.snapshotDesk->failed());
        QVERIFY(shown(desk, "snapshotsStatus"));
        QVERIFY(!shown(desk, "snapshotForgetYes"));
        QCOMPARE(desk.snapshotDesk->snapshots().size(), 1);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // A destination not reached is said in the dry run, and what it still
    // keeps is shown as an unfinished forget until the nightly run gets it done (#440).
    void anUnfinishedForgetIsShownUntilItIsDone() {
        Desk desk("en", {}, false);
        Library &library = *desk.backend->library();
        QVERIFY(entry(library, "Moss") > 0);
        QVERIFY(setUpWithOne(desk));
        QVERIFY(entry(library, "Granite") > 0);
        desk.snapshotDesk->takeNow();
        QVERIFY(idle(desk));
        const QString away = desk.dir.filePath("away");
        auto server = std::make_unique<FakeResticServer>(away, QByteArray(), QByteArray());
        const quint16 port = server->port();
        desk.snapshotDesk->addDestination("away", server->location(), {}, {});
        QVERIFY(idle(desk));
        QVERIFY2(!desk.snapshotDesk->failed(), qPrintable(desk.snapshotDesk->status()));
        const SnapshotPlace place = SnapshotPlace::in(desk.dir.filePath("snapshots"));
        QVERIFY(SnapshotDestinations(place).copyAll(QDateTime::currentDateTime()).failed.isEmpty());
        server.reset(); // and now it can't be reached
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(open(desk));
        QVERIFY(!shown(desk, "snapshotUnfinished"));
        const QString older = desk.snapshotDesk->snapshots().last().toMap().value("id").toString();

        QVERIFY(QMetaObject::invokeMethod(desk.find("snapshots"), "forgetChosen", Q_ARG(QVariant, QStringList{older})));
        QVERIFY(idle(desk));
        QVERIFY2(!desk.snapshotDesk->failed(), qPrintable(desk.snapshotDesk->status()));
        QCOMPARE(desk.snapshotDesk->forgetPlan().size(), 2);
        QVERIFY(!desk.snapshotDesk->forgetPlan().at(1).toMap().value("reached").toBool());
        QTRY_VERIFY(shown(desk, "snapshotForgetUnreached"));
        press(desk, "snapshotForgetYes");
        QVERIFY(idle(desk));
        QCOMPARE(desk.snapshotDesk->snapshots().size(), 1);
        QVERIFY2(text(desk, "snapshotsStatus").contains("away"), qPrintable(text(desk, "snapshotsStatus")));
        QTRY_VERIFY(shown(desk, "snapshotUnfinished"));
        QVERIFY2(text(desk, "snapshotUnfinished").contains("away"), qPrintable(text(desk, "snapshotUnfinished")));
        // Still there when the panel is opened again.
        QVERIFY(desk.closePopups());
        QVERIFY(open(desk));
        QTRY_VERIFY(shown(desk, "snapshotUnfinished"));

        // Reached again, the nightly run gets it done, and it is shown no more.
        server = std::make_unique<FakeResticServer>(away, QByteArray(), QByteArray(), port);
        QVERIFY(SnapshotForgetting(place, {}).finish());
        desk.snapshotDesk->refresh();
        QVERIFY(idle(desk));
        QVERIFY(desk.snapshotDesk->unfinishedForgets().isEmpty());
        QTRY_VERIFY(!shown(desk, "snapshotUnfinished"));
    }

    // What is wrong comes first, in red, saying what to do; the settings say it too.
    void warningsInRed() {
        Desk desk("en", {}, false);
        const QString warning = "No snapshot of Library for 3 days: take one now, or see why the nightly one fails.";
        desk.snapshotDesk.emplace(
            SnapshotPlace::in(desk.dir.filePath("snapshots")),
            SnapshotContents{.settingsFile = desk.dir.filePath("config.json"), .pluginsFolder = desk.dir.filePath("plugins")},
            [&desk] { return desk.backend->libraryPath(); },
            [warning](const Snapshots &, const Library &) { return QStringList{warning}; });
        QVERIFY(entry(*desk.backend->library(), "Moss") > 0);
        QVERIFY(setUpWithOne(desk));
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(open(desk));
        QTRY_VERIFY(shown(desk, "snapshotWarning"));
        QCOMPARE(text(desk, "snapshotWarning"), warning);
        const QColor red = desk.look->colors().value("red").value<QColor>();
        QCOMPARE(value(desk, "snapshotWarning", "color").value<QColor>(), red);
        QVERIFY(desk.closePopups());
        desk.call("showSettings");
        QVERIFY(desk.waitForPopup());
        QVERIFY(idle(desk));
        QTRY_COMPARE(text(desk, "snapshotsSummary"), warning);
        QCOMPARE(value(desk, "snapshotsSummary", "color").value<QColor>(), red);
    }

    // The warnings of the checks (#184), as `omabook snapshot status` says them: a second disk and no place away.
    void theChecksWarningsAreShown() {
        Desk desk("en", {}, false);
        desk.snapshotDesk.emplace(
            SnapshotPlace::in(desk.dir.filePath("snapshots")),
            SnapshotContents{.settingsFile = desk.dir.filePath("config.json"), .pluginsFolder = desk.dir.filePath("plugins")},
            [&desk] { return desk.backend->libraryPath(); }, SnapshotDesk::health());
        QVERIFY(entry(*desk.backend->library(), "Moss") > 0);
        QVERIFY(setUpWithOne(desk));
        QVERIFY(QDir().mkpath(desk.dir.filePath("second-disk")));
        desk.snapshotDesk->addDestination("second-disk", desk.dir.filePath("second-disk/snapshots"), {}, {});
        QVERIFY(idle(desk));
        QVERIFY2(!desk.snapshotDesk->failed(), qPrintable(desk.snapshotDesk->status()));
        const QString away = Failure(Failure::Code::NoCopyAway).text();
        QVERIFY2(desk.snapshotDesk->warnings().contains(away), qPrintable(desk.snapshotDesk->warnings().join('\n')));
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(open(desk));
        QTRY_VERIFY(shown(desk, "snapshotWarning"));
    }

    // The library's menu and its key open it.
    void theMenuAndTheKeyOpenIt() {
        Desk desk("en", {}, false);
        QVERIFY(desk.show());
        QVERIFY(desk.run("library.snapshots"));
        QTRY_VERIFY(value(desk, "snapshots", "opened").toBool());
        QVERIFY(desk.closePopups());
        desk.menu("library");
        QVERIFY(desk.waitForPopup());
        QObject *menu = desk.find("commandMenu");
        const QVariantList entries = menu->property("entries").toList();
        const auto entry =
            std::ranges::find_if(entries, [](const QVariant &each) { return each.toMap().value("id") == "library.snapshots"; });
        QVERIFY2(entry != entries.end(), "the library's menu has no Snapshots");
        QVERIFY(QMetaObject::invokeMethod(menu, "take", Q_ARG(QVariant, *entry)));
        QTRY_VERIFY(value(desk, "snapshots", "opened").toBool());
        QVERIFY(idle(desk));
        QVERIFY(shown(desk, "snapshotSetUp"));
    }

    // Each page at every size, in a long language, under fingers and right to left.
    void thePanelAtEverySize() {
        for (const auto &[language, touch] : {std::pair{QByteArray("de"), false}, {QByteArray("de"), true}, {QByteArray("ar"), false}}) {
            Desk desk(language, touch ? QByteArray() : lightTheme, touch);
            Library &library = *desk.backend->library();
            const QList<qint64> books = stock(desk);
            QVERIFY(setUpWithOne(desk));
            QVERIFY(rename(library, books.at(1), "Moss, a Second Title Rather Longer Than the First"));
            QVERIFY(QDir().mkpath(desk.dir.filePath("second-disk")));
            desk.snapshotDesk->addDestination("second-disk", desk.dir.filePath("second-disk/snapshots"), {}, {});
            QVERIFY(idle(desk));
            QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
            QVERIFY(open(desk));
            const QVariantMap snapshot = desk.snapshotDesk->snapshots().first().toMap();
            const auto every = [&](const QString &state) {
                for (const QSize &size : dialogSizes()) {
                    QVERIFY(desk.resize(size));
                    desk.quicken();
                    desk.settle();
                    look(desk, state);
                }
            };
            QTRY_VERIFY(shown(desk, "snapshotList"));
            every("list");
            QVERIFY(QMetaObject::invokeMethod(desk.find("snapshots"), "compare", Q_ARG(QVariant, snapshot), Q_ARG(QVariant, "")));
            QVERIFY(idle(desk));
            QTRY_VERIFY(shown(desk, "snapshotPutBack"));
            press(desk, "snapshotPutBack");
            QVERIFY(idle(desk));
            QTRY_VERIFY(shown(desk, "snapshotPutBackAsk"));
            every("diff");
            QVERIFY(QMetaObject::invokeMethod(desk.find("snapshots"), "restoreWhole", Q_ARG(QVariant, snapshot)));
            QTRY_VERIFY(shown(desk, "snapshotWholeFolder"));
            every("whole");
            press(desk, "snapshotsBack");
            press(desk, "openDestinations");
            QTRY_VERIFY(shown(desk, "snapshotDestination"));
            press(desk, "snapshotCredentialAdd");
            QTRY_VERIFY(shown(desk, "snapshotCredentialValue"));
            every("destinations");
            // What forgetting the older of two would take at each place, and the warning (#440).
            press(desk, "snapshotsBack");
            desk.snapshotDesk->takeNow();
            QVERIFY(idle(desk));
            const QString older = desk.snapshotDesk->snapshots().last().toMap().value("id").toString();
            QVERIFY(QMetaObject::invokeMethod(desk.find("snapshots"), "forgetChosen", Q_ARG(QVariant, QStringList{older})));
            QVERIFY(idle(desk));
            QTRY_VERIFY(shown(desk, "snapshotForgetYes"));
            every("forget");
            QVERIFY(desk.closePopups());
            QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
        }
        const QStringList problems = std::exchange(found, {});
        QVERIFY2(problems.isEmpty(), qPrintable(problems.mid(0, 40).join('\n')));
    }
};

QTEST_MAIN(SnapshotsPanelTests)
#include "snapshotspanel_tests.moc"
