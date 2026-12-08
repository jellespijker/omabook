// A hub's libraries, what its background work covers and its backups, set
// from a linked computer (#329, ADR 0023): typed requests over the computer's
// session, for its owner's computers alone, each recorded with the computer
// that made it; names, never paths; hosted work on more books confirmed by
// how many; a recovery key answered once and kept nowhere on the way; and a
// hub from before told as such. The same from the command line.
//
// Everything is in temporary folders: a hub's keeper, state and snapshots, a
// stand-in AI server on this computer, all in this process (hubsetup.h).

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QtTest>

#include "hubbackups.h"
#include "hubdaemon.h"
#include "hublibraries.h"
#include "hubsetting.h"

using namespace HubSetting;
using HubWorking::chats;
using HubWorking::outcome;
using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QByteArray read(const QString &file) {
    QFile opened(file);
    return opened.open(QIODevice::ReadOnly) ? opened.readAll() : QByteArray();
}

[[nodiscard]] QStringList names(const QJsonArray &array, const QString &field = {}) {
    QStringList names;
    for (const auto &each : array)
        names << (field.isEmpty() ? each.toString() : each[field].toString());
    return names;
}

[[nodiscard]] QString error(const QJsonObject &answer) { return answer.value("error"_L1).toString(); }

// Settings whose quick work goes to someone else's computer, allowed.
[[nodiscard]] bool hosted(const QString &file) {
    const QJsonObject quick{{"provider", "openai"}, {"hosted", true}};
    return Fixtures::write(file, compact({{"ai_provider", "openai"},
                                          {"ai_endpoint", QJsonObject{{"preset", "custom"}, {"base_url", "https://ai.example.invalid/v1"}}},
                                          {"capabilities", QJsonObject{{"answers", quick}, {"quick", quick}}}}));
}

} // namespace

class HubSetupTests : public QObject {
    Q_OBJECT

private slots:
    void aLinkedComputerMakesASetsAsideAndKeepsALibrary() {
        SetUpHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const QJsonObject listed = set.fromLaptop({{"request", "libraries"}});
        QVERIFY2(listed.value("ok"_L1).toBool(), qPrintable(error(listed)));
        QCOMPARE(names(listed.value("libraries"_L1).toArray(), u"name"_s), QStringList{u"home"_s});
        QCOMPARE(listed.value("libraries"_L1).toArray().first()["books"_L1].toInt(), 1);
        // Whatever the line says, it is the key's computer that is recorded.
        const QJsonObject made = set.fromLaptop({{"request", "library-make"}, {"name", "Comics"}, {"computer", "someone"}});
        QVERIFY2(made.value("ok"_L1).toBool(), qPrintable(error(made)));
        QCOMPARE(names(made.value("libraries"_L1).toArray(), u"name"_s), (QStringList{u"Comics"_s, u"home"_s}));
        QCOMPARE(made.value("changes"_L1).toArray().first()["computer"_L1].toString(), u"laptop"_s);
        QVERIFY(QFileInfo::exists(Library::databaseIn(set.hub.dir.filePath(u"libraries/Comics"_s))));
        QVERIFY(set.hub.keeper.names().contains(u"Comics"_s));
        // Set aside: kept no more, its folder as it was, and not kept at the next start either.
        const QJsonObject aside = set.fromLaptop({{"request", "library-keep"}, {"name", "Comics"}, {"keep", false}});
        QVERIFY2(aside.value("ok"_L1).toBool(), qPrintable(error(aside)));
        QCOMPARE(names(aside.value("aside"_L1).toArray()), QStringList{u"Comics"_s});
        QVERIFY(!set.hub.keeper.names().contains(u"Comics"_s));
        QVERIFY(QFileInfo::exists(Library::databaseIn(set.hub.dir.filePath(u"libraries/Comics"_s))));
        {
            const HubKeeper again(set.hub.dir.filePath(u"libraries"_s), set.state() + u"/libraries-aside.json"_s);
            QCOMPARE(again.aside(), QStringList{u"Comics"_s});
        }
        const QJsonObject kept = set.fromLaptop({{"request", "library-keep"}, {"name", "Comics"}, {"keep", true}});
        QVERIFY2(kept.value("ok"_L1).toBool(), qPrintable(error(kept)));
        QVERIFY(set.hub.keeper.names().contains(u"Comics"_s));
        QVERIFY(kept.value("aside"_L1).toArray().isEmpty());
        QCOMPARE(kept.value("changes"_L1).toArray().size(), 3);
    }

    void aLibraryIsNamedNeverPathed_data() {
        QTest::addColumn<QJsonObject>("request");
        QTest::addColumn<int>("code");
        const auto make = [](const QString &name) { return QJsonObject{{"request", "library-make"}, {"name", name}}; };
        QTest::newRow("up") << make(u"../outside"_s) << static_cast<int>(Failure::Code::HubLibraryName);
        QTest::newRow("deeper") << make(u"a/b"_s) << static_cast<int>(Failure::Code::HubLibraryName);
        QTest::newRow("absolute") << make(u"/etc"_s) << static_cast<int>(Failure::Code::HubLibraryName);
        QTest::newRow("hidden") << make(u".hidden"_s) << static_cast<int>(Failure::Code::HubLibraryName);
        QTest::newRow("empty") << make({}) << static_cast<int>(Failure::Code::HubLibraryName);
        QTest::newRow("there") << make(u"home"_s) << static_cast<int>(Failure::Code::HubLibraryExists);
        QTest::newRow("more") << QJsonObject{{"request", "library-make"}, {"name", "x"}, {"folder", "/tmp"}}
                              << static_cast<int>(Failure::Code::HubSetField);
        QTest::newRow("unknown") << QJsonObject{{"request", "library-keep"}, {"name", "nowhere"}, {"keep", false}}
                                 << static_cast<int>(Failure::Code::HubNoSuchLibrary);
        QTest::newRow("not aside") << QJsonObject{{"request", "library-keep"}, {"name", "home"}, {"keep", true}}
                                   << static_cast<int>(Failure::Code::HubLibraryNotAside);
    }
    void aLibraryIsNamedNeverPathed() {
        QFETCH(QJsonObject, request);
        QFETCH(int, code);
        SetUpHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const QJsonObject answer = set.fromLaptop(request);
        QVERIFY(!answer.value("ok"_L1).toBool());
        QCOMPARE(error(answer).left(20),
                 Failure(static_cast<Failure::Code>(code), {request.value("name"_L1).toString()}).english().left(20));
        QCOMPARE(QDir(set.hub.dir.filePath(u"libraries"_s)).entryList(QDir::Dirs | QDir::NoDotAndDotDot), QStringList{u"home"_s});
        QVERIFY(!QFileInfo::exists(set.state() + u"/library-changes.json"_s));
    }

    void theWorkGoesOnlyWhereAndWhenChosen() {
        SetUpHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const QJsonObject off = set.fromLaptop({{"request", "work-set"}, {"on", false}});
        QVERIFY2(off.value("applied"_L1).toBool(), qPrintable(error(off)));
        QCOMPARE(off.value("changes"_L1).toArray().first()["computer"_L1].toString(), u"laptop"_s);
        // Off: nothing is asked of the model, and the book waits.
        QVERIFY(set.hub.worked());
        QCOMPARE(chats(set.hub.server), 0);
        QJsonObject work = set.hub.ask({{"request", "work"}});
        QCOMPARE(work.value("waiting"_L1).toInt(), 1);
        QCOMPARE(work.value("choice"_L1).toObject().value("on"_L1).toBool(true), false);
        // On, but for another library alone: the same.
        QVERIFY(set.fromLaptop({{"request", "library-make"}, {"name", "Comics"}}).value("ok"_L1).toBool());
        QVERIFY(
            set.fromLaptop({{"request", "work-set"}, {"on", true}, {"libraries", QJsonArray{u"Comics"_s}}}).value("applied"_L1).toBool());
        QVERIFY(set.hub.worked());
        QCOMPARE(chats(set.hub.server), 0);
        // Paused: the same, until it goes on.
        QVERIFY(set.fromLaptop({{"request", "work-set"}, {"libraries", QJsonArray()}, {"pause_hours", 2}}).value("applied"_L1).toBool());
        work = set.hub.ask({{"request", "work"}});
        QVERIFY(!work.value("choice"_L1).toObject().value("paused_until"_L1).toString().isEmpty());
        QVERIFY(set.hub.worked());
        QCOMPARE(chats(set.hub.server), 0);
        QVERIFY(set.fromLaptop({{"request", "work-set"}, {"pause_hours", 0}}).value("applied"_L1).toBool());
        QVERIFY(set.hub.worked());
        QVERIFY(chats(set.hub.server) > 0);
        QCOMPARE(outcome(set.hub.ask({{"request", "work"}})), u"done"_s);
    }

    void aWrongChangeOfTheWorkIsRefusedWhole() {
        SetUpHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        for (const QJsonObject &request :
             {QJsonObject{{"request", "work-set"}, {"on", "yes"}}, QJsonObject{{"request", "work-set"}, {"pause_hours", 100000}},
              QJsonObject{{"request", "work-set"}, {"pause_hours", 1.5}}, QJsonObject{{"request", "work-set"}, {"libraries", "home"}},
              QJsonObject{{"request", "work-set"}, {"libraries", QJsonArray{u"nowhere"_s}}},
              QJsonObject{{"request", "work-set"}, {"on", false}, {"command", "rm -rf /"}}})
            QVERIFY2(!set.fromLaptop(request).value("ok"_L1).toBool(), qPrintable(QString::fromUtf8(compact(request))));
        QVERIFY(!QFileInfo::exists(set.state() + u"/work-choice.json"_s));
        QVERIFY(!QFileInfo::exists(set.state() + u"/work-changes.json"_s));
    }

    void moreBooksGoingToAHostedModelAreConfirmed() {
        SetUpHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        QVERIFY(set.fromLaptop({{"request", "work-set"}, {"on", false}}).value("applied"_L1).toBool());
        QVERIFY(hosted(set.config()));
        const QJsonObject asked = set.fromLaptop({{"request", "work-set"}, {"on", true}});
        QVERIFY2(asked.value("ok"_L1).toBool(), qPrintable(error(asked)));
        QVERIFY(!asked.value("applied"_L1).toBool());
        const QJsonObject confirm = asked.value("confirm"_L1).toObject();
        QCOMPARE(confirm.value("books"_L1).toInt(), 1);
        QVERIFY(confirm.value("characters"_L1).toInt() > 10000);
        QVERIFY(!confirm.value("to"_L1).toString().isEmpty());
        QVERIFY(
            !set.fromLaptop({{"request", "work-set"}, {"on", true}, {"confirm", QJsonObject{{"books", 0}}}}).value("applied"_L1).toBool());
        QCOMPARE(set.hub.ask({{"request", "work"}}).value("choice"_L1).toObject().value("on"_L1).toBool(), false);
        QVERIFY(
            set.fromLaptop({{"request", "work-set"}, {"on", true}, {"confirm", QJsonObject{{"books", 1}}}}).value("applied"_L1).toBool());
        // Switching it off sends nothing more: no yes asked for that.
        QVERIFY(set.fromLaptop({{"request", "work-set"}, {"pause_hours", 3}}).value("applied"_L1).toBool());
    }

    void onlyTheOwnersComputersSetTheHubUp() {
        SetUpHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        HubSession session(set.hub.computers, set.hub.laptop,
                           [&set](const QByteArray &line) { return set.hub.requests.answerLine(line, set.hub.keeper).trimmed(); });
        QVERIFY(QJsonDocument::fromJson(session.answer(compact(HubSession::hello()))).object().value("ok"_L1).toBool());
        const QString file = set.state() + u"/computers.json"_s;
        QJsonObject kept = QJsonDocument::fromJson(read(file)).object();
        kept.insert("owner"_L1, u"someone-else"_s);
        kept.remove("owner_ids"_L1);
        QVERIFY(Fixtures::write(file, compact(kept)));
        const QString notOwner = Failure(Failure::Code::HubNotOwner).english();
        for (const QString &name :
             {u"libraries"_s, u"library-make"_s, u"library-keep"_s, u"work-set"_s, u"backups"_s, u"backup-setup"_s, u"destination-add"_s,
              u"destination-remove"_s, u"backup-hour"_s, u"backup-snapshots"_s, u"backup-diff"_s, u"backup-restore"_s}) {
            QVERIFY(HubSession::relayed().contains(name));
            const QJsonObject answer = QJsonDocument::fromJson(session.answer(compact({{"request", name}, {"name", "x"}}))).object();
            QCOMPARE(error(answer), notOwner);
        }
        QCOMPARE(set.hub.keeper.names(), QStringList{u"home"_s});
    }

    void theBackupsAreSetUpWithTheKeyAnsweredOnce() {
        if (QStandardPaths::findExecutable(u"restic"_s).isEmpty())
            QSKIP("restic isn't installed here.");
        SetUpHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        QCOMPARE(set.fromLaptop({{"request", "backups"}}).value("set_up"_L1).toBool(true), false);
        const QJsonObject made = set.fromLaptop({{"request", "backup-setup"}});
        QVERIFY2(made.value("ok"_L1).toBool(), qPrintable(error(made)));
        const QString key = made.value("recovery_key"_L1).toString();
        QVERIFY(key.size() > 16);
        QVERIFY(made.value("set_up"_L1).toBool());
        QVERIFY(made.value("repository"_L1).toString().startsWith(set.state()));
        // Asked again, it isn't said again: not in the status, the record or the log.
        const QJsonObject status = set.fromLaptop({{"request", "backups"}});
        QVERIFY(!status.contains("recovery_key"_L1));
        QVERIFY(!read(set.state() + u"/backup-changes.json"_s).contains(key.toUtf8()));
        QVERIFY(!read(Log::path(set.state())).contains(key.toUtf8()));
        QVERIFY(!set.fromLaptop({{"request", "backup-setup"}}).value("ok"_L1).toBool());
        // The nightly snapshot at another hour, its copies an hour on.
        QVERIFY(!set.fromLaptop({{"request", "backup-hour"}, {"hour", 24}}).value("ok"_L1).toBool());
        const QJsonObject moved = set.fromLaptop({{"request", "backup-hour"}, {"hour", 23}});
        QVERIFY2(moved.value("ok"_L1).toBool(), qPrintable(error(moved)));
        QCOMPARE(moved.value("hour"_L1).toInt(), 23);
        QCOMPARE(HubBackups::hourIn(set.state()), 23);
        QCOMPARE(moved.value("changes"_L1).toArray().first()["computer"_L1].toString(), u"laptop"_s);
    }

    void aDestinationIsNoPathOutsideTheHubsOwn() {
        if (QStandardPaths::findExecutable(u"restic"_s).isEmpty())
            QSKIP("restic isn't installed here.");
        SetUpHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const QString disks = set.hub.dir.filePath(u"destinations"_s);
        QVERIFY(QDir().mkpath(disks));
        qputenv("OMABOOK_HUB_DESTINATIONS", disks.toUtf8());
        QVERIFY(set.fromLaptop({{"request", "backup-setup"}}).value("ok"_L1).toBool());
        const auto add = [&set](const QString &location, const QJsonObject &credentials = {}) {
            return set.fromLaptop(
                {{"request", "destination-add"}, {"name", "second"}, {"location", location}, {"credentials", credentials}});
        };
        const QString outside = Failure(Failure::Code::HubDestinationOutside, {disks}).english();
        QCOMPARE(error(add(set.state() + u"/elsewhere"_s)), outside);
        QCOMPARE(error(add(disks + u"/../escaped"_s)), outside);
        QCOMPARE(error(add(u"relative"_s)), outside);
        QVERIFY(!add(u"local:"_s + disks + u"/x"_s).value("ok"_L1).toBool());
        QVERIFY(!add(u"s3:example.invalid/bucket"_s, {{"RESTIC_PASSWORD_COMMAND", "touch /tmp/owned"}}).value("ok"_L1).toBool());
        QVERIFY(!QFileInfo::exists(set.state() + u"/backup-changes.json"_s)
                || !read(set.state() + u"/backup-changes.json"_s).contains("destination_added"));
        const QJsonObject added = add(disks + u"/omabook"_s);
        QVERIFY2(added.value("ok"_L1).toBool(), qPrintable(error(added)));
        QVERIFY(!added.value("recovery_key"_L1).toString().isEmpty());
        QCOMPARE(names(added.value("destinations"_L1).toArray(), u"name"_s), QStringList{u"second"_s});
        const QJsonObject removed = set.fromLaptop({{"request", "destination-remove"}, {"name", "second"}});
        QVERIFY2(removed.value("ok"_L1).toBool(), qPrintable(error(removed)));
        QVERIFY(removed.value("destinations"_L1).toArray().isEmpty());
        qunsetenv("OMABOOK_HUB_DESTINATIONS");
    }

    void aBookIsPutBackOnlyOnceSaidYesTo() {
        SetUpHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const QJsonObject asked{
            {"request", "backup-restore"}, {"library", "home"}, {"snapshot", "latest"}, {"book", "b"}, {"parts", QJsonArray{u"details"_s}}};
        QCOMPARE(error(set.fromLaptop(asked)), Failure(Failure::Code::HubSetField, {u"confirmed"_s}).english());
        QVERIFY(!QFileInfo::exists(set.state() + u"/backup-changes.json"_s));
    }

    void aHubFromBeforeIsToldAsSuch() {
        const HubClient::Ask old = [](const QJsonObject &request) -> std::expected<QJsonObject, Failure> {
            return std::unexpected(
                Failure::said(Failure(Failure::Code::HubUnknownRequest, {request.value("request"_L1).toString()}).english()));
        };
        for (const QString &name : {u"libraries"_s, u"work-set"_s, u"backups"_s}) {
            const auto answer = HubClient::asked(u"nas"_s, old, {{"request", name}});
            QVERIFY(!answer);
            QCOMPARE(answer.error().code(), Failure::Code::HubTooOld);
        }
    }

    void theCommandLineSetsItUp() {
        SetUpHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        for (const char *systemd : {"STATE_DIRECTORY", "RUNTIME_DIRECTORY", "CREDENTIALS_DIRECTORY"})
            environment.remove(QString::fromLatin1(systemd));
        const QString home = set.hub.dir.filePath(u"cli"_s);
        for (const auto &[name, folder] : {std::pair{"HOME", ""},
                                           {"XDG_CONFIG_HOME", "/config"},
                                           {"XDG_DATA_HOME", "/data"},
                                           {"XDG_STATE_HOME", "/state"},
                                           {"XDG_CACHE_HOME", "/cache"},
                                           {"XDG_RUNTIME_DIR", "/run"}}) {
            QDir().mkpath(home + QString::fromLatin1(folder));
            environment.insert(QString::fromLatin1(name), home + QString::fromLatin1(folder));
        }
        HubDaemon daemon(set.hub.keeper, set.hub.requests);
        QVERIFY(daemon.listen(HubPlace({.state = home, .runtime = home + u"/run/omabook-hub"_s, .credentials = {}}).socket()));
        const auto omabook = [&environment](const QStringList &arguments) {
            QProcess run;
            run.setProcessEnvironment(environment);
            run.start(QString::fromLatin1(OMABOOK_BINARY), arguments);
            run.closeWriteChannel();
            if (!QTest::qWaitFor([&] { return run.state() == QProcess::NotRunning; }, 30000))
                return std::pair{-1, QString()};
            return std::pair{run.exitCode(), QString::fromUtf8(run.readAllStandardOutput() + run.readAllStandardError())};
        };
        const auto [made, said] = omabook({u"hub"_s, u"libraries"_s, u"make"_s, u"Comics"_s});
        QVERIFY2(made == 0 && said.contains(u"Comics (0 books)"_s), qPrintable(said));
        const auto [off, offSaid] = omabook({u"hub"_s, u"work"_s, u"off"_s});
        QVERIFY2(off == 0 && offSaid.contains(u"switched off"_s), qPrintable(offSaid));
        const auto [paused, pausedSaid] = omabook({u"hub"_s, u"work"_s, u"pause"_s, u"none"_s});
        QVERIFY2(paused == 1 && pausedSaid.contains(u"Usage"_s), qPrintable(pausedSaid));
        const auto [shown, backups] = omabook({u"hub"_s, u"backups"_s});
        QVERIFY2(shown == 0 && backups.contains(u"aren't set up"_s), qPrintable(backups));
    }
};

QTEST_GUILESS_MAIN(HubSetupTests)
#include "hubsetup_tests.moc"
