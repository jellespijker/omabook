// A hub's libraries and backups set in the window (#329): Libraries… and
// Backups… beside the hub, a library made there by its name, and the hub's
// snapshots set up after a yes, their recovery key shown this once and gone
// from the window once the person kept it, or the panel closed.
//
// The hub is in this process, in temporary folders (hubhere.h).

#include <QJsonObject>
#include <QQuickStyle>
#include <QStandardPaths>
#include <QTime>
#include <QtTest>
#include <memory>

#include "desk.h"
#include "hubbackups.h"
#include "hubdesk.h"
#include "hubhere.h"
#include "hublibraries.h"
#include "hubschedule.h"
#include "hubsnapshots.h"
#include "snapshotdestinations.h"
#include "snapshots.h"

using namespace Qt::StringLiterals;
using HubTests::HubHere;

namespace {

constexpr int slow = 60000;

} // namespace

class HubSetupPanelTests : public QObject {
    Q_OBJECT

    static QQuickItem *onScreen(const Desk &desk, const QString &name) {
        QList<QQuickItem *> items{desk.window->contentItem()};
        while (!items.isEmpty()) {
            QQuickItem *item = items.takeFirst();
            if (!item->isVisible())
                continue;
            if (item->objectName() == name && item->width() > 0 && item->height() > 0)
                return item;
            items << item->childItems();
        }
        return nullptr;
    }
    static bool idle(const Desk &desk) {
        return QTest::qWaitFor([&] { return desk.hubsDesk->doing().isEmpty(); }, slow);
    }
    static void press(const Desk &desk, const QString &name) {
        QTRY_VERIFY_WITH_TIMEOUT(onScreen(desk, name) != nullptr, 5000);
        QVERIFY(onScreen(desk, name)->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(onScreen(desk, name), "clicked"));
    }

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void aLibraryIsMadeAndTheBackupsSetUpWithTheKeyShownOnce() {
        if (QStandardPaths::findExecutable(u"restic"_s).isEmpty())
            QSKIP("restic isn't installed here.");
        Desk desk("en", {}, false);
        auto made = std::make_unique<HubHere>();
        HubHere *hub = made.get();
        const QString why = hub->start();
        QVERIFY2(why.isEmpty(), qPrintable(why));
        const QString state = hub->dir.filePath(u"setup-state"_s);
        QVERIFY(QDir().mkpath(state));
        HubLibraries libraries(hub->keeper, state);
        libraries.addTo(hub->requests);
        HubSchedule schedule(hub->keeper, state);
        // Snapshots of its own, not set up yet.
        Snapshots snapshots(SnapshotPlace::in(state + u"/snapshots"_s),
                            SnapshotContents{.settingsFile = state + u"/config.json"_s, .pluginsFolder = state + u"/plugins"_s});
        SnapshotDestinations destinations(SnapshotPlace::in(state + u"/snapshots"_s));
        HubBackups backups({.state = state,
                            .snapshots = snapshots,
                            .destinations = destinations,
                            .schedule = schedule,
                            .retime = [](int) {},
                            .restore = HubSnapshots::restoring(snapshots),
                            .listed = HubSnapshots::listing(snapshots),
                            .diffed = HubSnapshots::diffing(snapshots)});
        backups.addTo(hub->requests);
        desk.hubsDesk.emplace(std::move(made));
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.hubsDesk->link("hub", "laptop");
        QVERIFY(idle(desk));
        desk.call("showHubs");
        QVERIFY(desk.waitForPopup());
        QVERIFY(idle(desk));
        QTRY_VERIFY(onScreen(desk, "hubShowLibraries") != nullptr);
        // Its libraries: one made by its name.
        QTest::keyClick(desk.window, Qt::Key_L);
        QTRY_VERIFY(onScreen(desk, "hubLibraryName") != nullptr);
        QVERIFY(desk.find("hubLibraryName")->setProperty("text", u"Comics"_s));
        press(desk, "hubLibraryMake");
        QVERIFY(idle(desk));
        QVERIFY2(!desk.hubsDesk->failed(), qPrintable(desk.hubsDesk->status()));
        QVERIFY(hub->keeper.names().contains(u"Comics"_s));
        // Its backups: set up after a yes, the key shown once.
        press(desk, "hubsBack");
        QTRY_VERIFY(onScreen(desk, "hubShowBackups") != nullptr);
        press(desk, "hubShowBackups");
        QTRY_VERIFY(onScreen(desk, "hubBackupsSetUp") != nullptr);
        press(desk, "hubBackupsSetUp");
        QVERIFY(onScreen(desk, "hubBackupsSetUpQuestion") != nullptr);
        press(desk, "hubBackupsSetUpYes");
        QVERIFY(idle(desk));
        QVERIFY2(!desk.hubsDesk->failed(), qPrintable(desk.hubsDesk->status()));
        QTRY_VERIFY(onScreen(desk, "hubBackupsKeyText") != nullptr);
        const QString key = onScreen(desk, "hubBackupsKeyText")->property("text").toString();
        QVERIFY(key.size() > 16);
        QVERIFY(snapshots.ready());
        press(desk, "hubBackupsKeyKept");
        QTRY_VERIFY(onScreen(desk, "hubBackupsKeyText") == nullptr);
        QVERIFY(desk.hubsDesk->recoveryKey().isEmpty());
        // Asked again, the hub doesn't say it.
        desk.hubsDesk->refresh();
        QVERIFY(idle(desk));
        QVERIFY(onScreen(desk, "hubBackupsKeyText") == nullptr);
        QTRY_VERIFY(onScreen(desk, "hubBackupsHour") != nullptr);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }
};

QTEST_MAIN(HubSetupPanelTests)
#include "hubsetuppanel_tests.moc"
