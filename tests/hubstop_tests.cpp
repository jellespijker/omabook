// The hub's work that keeps failing (#329): jobs failing one after another for
// a reason that is the hub's stop it after three, said once with why and what to
// do, and no more books are sent; one is tried again six hours on, and it goes
// on when one succeeds, when the settings change or when a computer says to try
// again; a book failing for a reason of its own is left alone; and the window
// shows it in the hubs panel and on the shelf.
//
// Everything is in temporary folders: a hub's keeper and its state, a stand-in
// AI server on this computer, all in this process (hubworking.h).

#include <QJsonObject>
#include <QtTest>
#include <chrono>

#include "hubstanding.h"
#include "hubstreak.h"
#include "hubworking.h"
#include "hubworklog.h"
#include "library.h"

using namespace HubWorking;
using namespace Qt::StringLiterals;

namespace {

// Five books: more than it takes to stop, so that some are left waiting.
[[nodiscard]] QString fiveBooks(Hub &hub) {
    if (const QString started = hub.start(u"Book 1"_s); !started.isEmpty())
        return started;
    for (int book = 2; book <= 5; ++book) {
        const QString title = u"Book %1"_s.arg(book);
        const QString file = hub.dir.filePath(title + u".epub"_s);
        const auto added =
            hub.keeper.write(u"home"_s, HubKeeper::Moment::None, [&](Library &library) -> std::expected<QJsonObject, Failure> {
                if (!longBook(file, title) || library.add(file).id == 0)
                    return std::unexpected(Failure::said(u"no book added"_s));
                return QJsonObject();
            });
        if (!added)
            return whyNot(added);
    }
    return {};
}

[[nodiscard]] FakeServer::Reply refusing(const FakeServer::Request &request) {
    if (!request.line.startsWith("POST"))
        return answered(request);
    return {.status = "401 Unauthorized", .body = R"({"error": {"message": "no"}})", .type = "application/json"};
}

[[nodiscard]] QJsonObject stoppedOf(Hub &hub) { return hub.ask({{"request", "work"}}).value("stopped"_L1).toObject(); }

} // namespace

class HubStopTests : public QObject {
    Q_OBJECT

private slots:
    void jobsFailingTheSameWayStopTheWork() {
        Hub hub;
        const QString started = fiveBooks(hub);
        QVERIFY2(started.isEmpty(), qPrintable(started));
        hub.server.answering = refusing;
        for (int round = 1; round <= 2; ++round) {
            QVERIFY(hub.worked());
            QVERIFY2(stoppedOf(hub).isEmpty(), "two failures don't stop it");
        }
        QVERIFY(hub.worked());
        const QJsonObject stopped = stoppedOf(hub);
        QCOMPARE(stopped.value("code"_L1).toString(), u"AiWantsKey"_s);
        QVERIFY(!stopped.value("said"_L1).toString().isEmpty());
        QCOMPARE(chats(hub.server), 3);
        // No more books are sent, however often the schedule looks; they wait.
        QVERIFY(hub.worked());
        QVERIFY(hub.worked());
        QCOMPARE(chats(hub.server), 3);
        QVERIFY(stoppedOf(hub).value("waiting"_L1).toInt() >= 2);
        // A restart doesn't begin again.
        hub.work =
            std::make_unique<HubWork>(hub.keeper, hub.dir.filePath(u"state"_s), hub.dir.filePath(u"state/config.json"_s), u"homehub"_s);
        hub.work->addTo(hub.requests);
        QVERIFY(hub.worked());
        QCOMPARE(chats(hub.server), 3);
        QCOMPARE(stoppedOf(hub).value("since"_L1), stopped.value("since"_L1));
    }

    void aComputerHasItTriedAgain() {
        Hub hub;
        const QString started = fiveBooks(hub);
        QVERIFY2(started.isEmpty(), qPrintable(started));
        hub.server.answering = refusing;
        for (int round = 0; round < 3; ++round)
            QVERIFY(hub.worked());
        QVERIFY(!stoppedOf(hub).isEmpty());
        hub.server.answering = answered;
        const QJsonObject retried = hub.ask({{"request", "work-retry"}});
        QVERIFY(retried.value("ok"_L1).toBool());
        QCOMPARE(retried.value("retried"_L1).toInt(), 3);
        QVERIFY(stoppedOf(hub).isEmpty());
        // All five, the three that failed among them.
        QVERIFY(QTest::qWaitFor(
            [&hub] {
                return hub.ask({{"request", "work"}}).value("waiting"_L1).toInt() == 0 && !hub.work->busy()
                       && hub.ask({{"request", "work"}}).value("last"_L1).toArray().size() == 5;
            },
            30000));
        for (const auto &done : hub.ask({{"request", "work"}}).value("last"_L1).toArray())
            QCOMPARE(done["outcome"_L1].toString(), u"done"_s);
    }

    void changedSettingsTakeItUpAgain() {
        Hub hub;
        const QString started = fiveBooks(hub);
        QVERIFY2(started.isEmpty(), qPrintable(started));
        hub.server.answering = refusing;
        for (int round = 0; round < 3; ++round)
            QVERIFY(hub.worked());
        QVERIFY(!stoppedOf(hub).isEmpty());
        // The same server by another address.
        hub.server.answering = answered;
        QVERIFY(settle(hub.dir.filePath(u"state/config.json"_s), hub.server.url().replace(u"127.0.0.1"_s, u"localhost"_s)));
        QVERIFY(hub.worked());
        QVERIFY(stoppedOf(hub).isEmpty());
        QCOMPARE(outcome(hub.ask({{"request", "work"}})), u"done"_s);
    }

    void oneIsTriedAgainSixHoursOn() {
        QTemporaryDir dir;
        HubStreak streak(dir.filePath(u"work-stopped.json"_s));
        const Failure unreachable(Failure::Code::AiUnreachable, {u"localhost:11434"_s, u"refused"_s});
        const QDateTime began = QDateTime::currentDateTime();
        QVERIFY(!streak.failed(unreachable, "a", began));
        // A book's own failure between them says nothing of the hub.
        QVERIFY(!streak.failed(Failure(Failure::Code::PdfUnreadable), "a", began));
        QVERIFY(!streak.failed(unreachable, "a", began));
        QVERIFY(streak.failed(unreachable, "a", began));
        QVERIFY(!streak.mayStart(began.addSecs(3600)));
        QVERIFY(streak.mayStart(began.addDuration(HubStreak::probe)));
        // The try failing the same way is not said again, and waits six hours more.
        const QDateTime tried = began.addDuration(HubStreak::probe);
        QVERIFY(!streak.failed(unreachable, "a", tried));
        QVERIFY(!streak.mayStart(tried.addSecs(3600)));
        // Another reason is said.
        QVERIFY(streak.failed(Failure(Failure::Code::AiRefusedKey, {u"localhost:11434"_s}), "a", tried.addSecs(1)));
        QCOMPARE(streak.stopped()->since, began);
        QVERIFY(!streak.settingsChanged("a"));
        QVERIFY(streak.settingsChanged("b"));
        QCOMPARE(streak.succeeded(), std::optional(u"AiRefusedKey"_s));
        QVERIFY(!streak.stopped());
    }

    void failuresOfDifferentReasonsDontStopIt() {
        QTemporaryDir dir;
        HubStreak streak(dir.filePath(u"work-stopped.json"_s));
        const QDateTime now = QDateTime::currentDateTime();
        for (int round = 0; round < 4; ++round)
            QVERIFY(!streak.failed(Failure(round % 2 == 0 ? Failure::Code::AiTimedOut : Failure::Code::AiError), "a", now));
        for (int round = 0; round < 4; ++round)
            QVERIFY(!streak.failed(Failure(Failure::Code::EpubProtected), "a", now));
        QVERIFY(!streak.stopped());
    }

    // Left alone only where the book may be the reason; the hub's reasons wait for the hub.
    void aBookFailingOnItsOwnIsLeftAlone() {
        QTemporaryDir dir;
        HubWorkLog log(dir.filePath(u"work.json"_s));
        const QDateTime now = QDateTime::currentDateTime();
        const auto failed = [&](const QString &key, const QString &code) {
            log.note(key, {.library = u"home"_s, .id = key, .title = key, .outcome = u"failed"_s, .said = code, .code = code, .at = now});
        };
        const QDateTime later = now.addDays(2);
        for (int attempt = 1; attempt <= HubStreak::attempts; ++attempt) {
            QVERIFY(log.due(u"broken"_s, later));
            failed(u"broken"_s, u"PdfUnreadable"_s);
            failed(u"unsent"_s, u"AiUnreachable"_s);
        }
        QVERIFY(!log.due(u"broken"_s, later));
        QVERIFY(log.due(u"unsent"_s, later));
        QCOMPARE(log.givenUp().size(), 1);
        // Kept across a restart.
        HubWorkLog again(dir.filePath(u"work.json"_s));
        QVERIFY(!again.due(u"broken"_s, later));
        QCOMPARE(again.forgive(u"PdfUnreadable"_s), 1);
        QVERIFY(again.due(u"broken"_s, now));
    }

    // Worded on the computer from the code, with what to do; a code it doesn't know in the hub's words.
    void theComputerSaysWhyAndWhatToDo() {
        const QJsonObject stopped{{"code", "AiUnreachable"},
                                  {"words", QJsonArray{"localhost:11434", "Connection refused"}},
                                  {"said", "in English"},
                                  {"since", "2026-12-01T10:00:00"},
                                  {"waiting", 4}};
        const QVariantMap shown = HubStanding::work({{"stopped", stopped}});
        QVERIFY(shown.value(u"stoppedWhy"_s).toString().contains(u"localhost:11434"_s));
        QVERIFY(shown.value(u"stoppedTodo"_s).toString().contains(u"localhost"_s));
        const HubStreak::Told newer = HubStreak::told({{"code", "AiOfTomorrow"}, {"said", "Something new."}});
        QCOMPARE(newer.why, u"Something new."_s);
        QVERIFY(!newer.todo.isEmpty());
    }
};

QTEST_GUILESS_MAIN(HubStopTests)
#include "hubstop_tests.moc"
