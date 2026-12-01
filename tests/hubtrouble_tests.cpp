// A hub whose background work stopped, in the window (#329): said on the shelf
// once, with why and what to do, put away until it stops anew; shown in red in
// the hubs panel, where Try Again, by the mouse or by its key, has the hub take
// the work up.
//
// The hub is in this process, in temporary folders (hubhere.h).

#include <QJsonArray>
#include <QJsonObject>
#include <QQuickStyle>
#include <QtTest>
#include <atomic>

#include "desk.h"
#include "hubdesk.h"
#include "hubhere.h"
#include "hubrequests.h"

using namespace Qt::StringLiterals;
using HubTests::HubHere;

namespace {

constexpr int slow = 30000;

} // namespace

class HubTroubleTests : public QObject {
    Q_OBJECT

    // The hub's work as it says it: stopped since `since`, until it is asked to try again.
    struct Stopped {
        std::atomic<int> retried = 0;
        QString since = u"2026-12-01T10:00:00"_s;
        bool stopped = true;

        void answerFor(HubHere &hub) {
            hub.requests.add(u"work"_s, [this](const QJsonObject &, HubKeeper &) -> std::expected<QJsonObject, Failure> {
                if (!stopped)
                    return QJsonObject{{"waiting", 0}, {"last", QJsonArray{}}};
                return QJsonObject{{"waiting", 7},
                                   {"last", QJsonArray{}},
                                   {"stopped", QJsonObject{{"code", "AiUnreachable"},
                                                           {"words", QJsonArray{"localhost:11434", "Connection refused"}},
                                                           {"said", "Unreachable."},
                                                           {"since", since},
                                                           {"waiting", 7}}}};
            });
            hub.requests.add(u"work-retry"_s, [this](const QJsonObject &, HubKeeper &) -> std::expected<QJsonObject, Failure> {
                ++retried;
                stopped = false;
                return QJsonObject{{"retried", 3}};
            });
        }
    };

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
    static QString text(const Desk &desk, const QString &name) {
        QQuickItem *item = onScreen(desk, name);
        return item ? item->property("text").toString() : QString();
    }
    static void press(const Desk &desk, const QString &name) {
        QTRY_VERIFY_WITH_TIMEOUT(onScreen(desk, name) != nullptr, 5000);
        QVERIFY(QMetaObject::invokeMethod(onScreen(desk, name), "clicked"));
    }
    static HubHere *served(Desk &desk, std::atomic<qint64> &minutes) {
        auto hub = std::make_unique<HubHere>();
        HubHere *kept = hub.get();
        if (const QString why = kept->start(); !why.isEmpty()) {
            qWarning().noquote() << why;
            return nullptr;
        }
        desk.hubsDesk.emplace(std::move(hub),
                              HubDesk::Automatic{.folder = desk.dir.filePath("hubs"),
                                                 .now = [&minutes] { return QDateTime::currentDateTimeUtc().addSecs(minutes * 60); },
                                                 .wait = [] { return SyncWait::Reason::None; },
                                                 .notify = {},
                                                 .service = {.folder = desk.dir.filePath("systemd/user"),
                                                             .systemctl = desk.dir.filePath("none"),
                                                             .omabook = "/usr/bin/omabook"},
                                                 .every = std::chrono::hours(1),
                                                 .times = {}});
        return kept;
    }
    static bool idle(const Desk &desk) {
        return QTest::qWaitFor([&] { return desk.hubsDesk->doing().isEmpty() && !desk.hubsDesk->checking(); }, slow);
    }

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void theShelfSaysItOnce() {
        Desk desk("en", {}, false);
        std::atomic<qint64> minutes = 0;
        Stopped stopped;
        HubHere *hub = served(desk, minutes);
        QVERIFY(hub);
        stopped.answerFor(*hub);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.hubsDesk->link("hub", "laptop");
        QVERIFY(idle(desk));
        // The shelf asks by itself, without the panel ever opened.
        desk.hubsDesk->checkWork();
        QVERIFY(idle(desk));
        QTRY_VERIFY(onScreen(desk, "hubTrouble") != nullptr);
        QVERIFY2(text(desk, "hubTroubleText").startsWith(u"The hub hub has stopped its background work: "_s),
                 qPrintable(text(desk, "hubTroubleText")));
        QVERIFY(text(desk, "hubTroubleText").contains(u"localhost:11434"_s));
        QVERIFY2(text(desk, "hubTroubleTodo").startsWith(u"7 books wait for their graph."_s), qPrintable(text(desk, "hubTroubleTodo")));
        // Put away, it stays away for this stop, and comes back for another.
        press(desk, "hubTroubleClose");
        QTRY_VERIFY(onScreen(desk, "hubTrouble") == nullptr);
        minutes = 20;
        desk.hubsDesk->checkWork();
        QVERIFY(idle(desk));
        QVERIFY(desk.hubsDesk->troubles().isEmpty());
        stopped.since = u"2026-12-02T10:00:00"_s;
        minutes = 40;
        desk.hubsDesk->checkWork();
        QVERIFY(idle(desk));
        QTRY_VERIFY(onScreen(desk, "hubTrouble") != nullptr);
        press(desk, "hubTroubleRetry");
        QVERIFY(idle(desk));
        QCOMPARE(stopped.retried.load(), 1);
        QTRY_VERIFY(onScreen(desk, "hubTrouble") == nullptr);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void thePanelShowsItAndTriesAgain() {
        Desk desk("en", {}, false);
        std::atomic<qint64> minutes = 0;
        Stopped stopped;
        HubHere *hub = served(desk, minutes);
        QVERIFY(hub);
        stopped.answerFor(*hub);
        QVERIFY(desk.show());
        desk.hubsDesk->link("hub", "laptop");
        QVERIFY(idle(desk));
        desk.call("showHubs");
        QVERIFY(desk.waitForPopup());
        QVERIFY(idle(desk));
        QTRY_VERIFY(onScreen(desk, "hubWorkStopped") != nullptr);
        const QString shown = text(desk, "hubWorkStopped");
        QVERIFY2(shown.contains(u"localhost:11434"_s) && shown.contains(u"7 books wait"_s), qPrintable(shown));
        QTest::keyClick(desk.window, Qt::Key_T);
        QVERIFY(idle(desk));
        QCOMPARE(stopped.retried.load(), 1);
        QTRY_VERIFY(onScreen(desk, "hubWorkStopped") == nullptr);
        QCOMPARE(desk.hubsDesk->status(), u"The hub at hub takes up its work again."_s);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }
};

QTEST_MAIN(HubTroubleTests)
#include "hubtrouble_tests.moc"
