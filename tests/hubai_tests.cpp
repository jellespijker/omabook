// A hub's AI set from a linked computer (#329, ADR 0023): over the computer's
// session, by its owner's computers alone, a typed change checked whole before
// anything is touched; hosted work on the hub's books confirmed by how many
// wait; each change recorded with the computer that made it; a key kept in the
// hub's own secrets and never said back or logged; a Test run on the hub; and a
// hub from before told as such. The same from the command line.
//
// Everything is in temporary folders: a hub's keeper, state and secrets, a
// stand-in AI server on this computer, all in this process (hubworking.h).

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QScopeGuard>
#include <QtTest>
#include <memory>

#include "hubai.h"
#include "hubairequest.h"
#include "hubclient.h"
#include "hubdaemon.h"
#include "hubplace.h"
#include "hubsecrets.h"
#include "hubworking.h"
#include "log.h"
#include "secretstore.h"

using namespace HubWorking;
using namespace Qt::StringLiterals;

namespace {

const QString secret = u"sk-hub-secret-4711"_s;
const QString hostedAddress = u"https://ai.example.invalid/v1"_s;

// The model that sees pictures at a server's `address` (#457), of the person's own.
[[nodiscard]] QJsonObject seeingAt(const QString &address) {
    return {{"request", "ai-set"}, {"capability", "pictures"}, {"provider", "custom"},
            {"address", address},  {"model", "seeing-model"},  {"hosted", false}};
}

[[nodiscard]] QByteArray read(const QString &file) {
    QFile opened(file);
    return opened.open(QIODevice::ReadOnly) ? opened.readAll() : QByteArray();
}

// The hub with its AI to be set, its keys in its own secrets.
struct SetHub {
    Hub hub;
    SessionSecrets keyring;
    std::unique_ptr<HubSecrets> secrets;
    std::unique_ptr<HubAi> ai;

    SetHub() = default;
    SetHub(const SetHub &) = delete;
    SetHub &operator=(const SetHub &) = delete;
    SetHub(SetHub &&) = delete;
    SetHub &operator=(SetHub &&) = delete;
    ~SetHub() { Secrets::useInstead(nullptr); }

    [[nodiscard]] QString state() const { return hub.dir.filePath(u"state"_s); }
    [[nodiscard]] QString config() const { return hub.dir.filePath(u"state/config.json"_s); }

    [[nodiscard]] QString start(const QString &title = u"The Lighthouse"_s) {
        if (const QString started = hub.start(title); !started.isEmpty())
            return started;
        Log::install(u"hub"_s, state());
        secrets = std::make_unique<HubSecrets>(HubPlace({.state = state(), .runtime = state(), .credentials = {}}), keyring);
        Secrets::useInstead(secrets.get());
        ai = std::make_unique<HubAi>(HubAi::Parts{.settings = config(),
                                                  .state = state(),
                                                  .secrets = *secrets,
                                                  .waiting = [this] { return hub.work->waiting(); },
                                                  .changing = [this] { hub.work->stopForChange(); },
                                                  .changed = [this] { std::ignore = hub.work->retryNow(); }});
        ai->addTo(hub.requests);
        return {};
    }

    // What the laptop is answered over its session.
    [[nodiscard]] QJsonObject fromLaptop(const QJsonObject &request) {
        HubSession session(hub.computers, hub.laptop,
                           [this](const QByteArray &line) { return hub.requests.answerLine(line, hub.keeper).trimmed(); });
        std::ignore = session.answer(compact(HubSession::hello()));
        return QJsonDocument::fromJson(session.answer(compact(request))).object();
    }

    [[nodiscard]] static QJsonObject setting(const QString &address) {
        return {{"request", "ai-set"}, {"capability", "quick"},  {"provider", "custom"},
                {"address", address},  {"model", "graph-model"}, {"hosted", false}};
    }

    [[nodiscard]] HubClient::Ask asking() {
        return [this](const QJsonObject &request) -> std::expected<QJsonObject, Failure> {
            const QJsonObject answer = fromLaptop(request);
            if (!answer.value("ok"_L1).toBool())
                return std::unexpected(Failure::said(answer.value("error"_L1).toString()));
            return answer;
        };
    }
};

} // namespace

class HubAiTests : public QObject {
    Q_OBJECT

private slots:
    void aLinkedComputerSetsTheAiAndTheWorkGoesOnByIt() {
        SetHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        set.hub.server.answering = [](const FakeServer::Request &request) {
            if (request.line.startsWith("POST"))
                return FakeServer::Reply{.status = "401 Unauthorized", .body = "{}", .type = "application/json"};
            return answered(request);
        };
        QVERIFY(set.hub.worked());
        QCOMPARE(outcome(set.hub.ask({{"request", "work"}})), u"failed"_s);
        set.hub.server.answering = answered;
        QJsonObject request = SetHub::setting(set.hub.server.url());
        request.insert("key"_L1, secret);
        // Whatever the line says, it is the key's computer that is recorded.
        request.insert("computer"_L1, u"someone"_s);
        const QJsonObject answer = set.fromLaptop(request);
        QVERIFY2(answer.value("ok"_L1).toBool(), qPrintable(QString::fromUtf8(compact(answer))));
        QVERIFY(answer.value("applied"_L1).toBool());
        QCOMPARE(answer.value("provider"_L1).toString(), u"custom"_s);
        QCOMPARE(answer.value("model"_L1).toString(), u"graph-model"_s);
        QVERIFY(answer.value("key"_L1).toBool());
        QCOMPARE(answer.value("changes"_L1).toArray().first()["computer"_L1].toString(), u"laptop"_s);
        QCOMPARE(answer.value("changes"_L1).toArray().first()["key"_L1].toString(), u"set"_s);
        // What failed is tried again at once, with the key.
        QVERIFY(
            QTest::qWaitFor([&set] { return !set.hub.work->busy() && outcome(set.hub.ask({{"request", "work"}})) == u"done"_s; }, 30000));
        QVERIFY(set.hub.server.received.last().head.contains("Bearer " + secret.toUtf8()));
        // The key is in a file of the hub's secrets alone, its user's to read, and nowhere else.
        const QString file = set.state() + u"/secrets/"_s + HubSecrets::fileOf(u"ai-server:"_s + set.hub.server.url());
        QCOMPARE(read(file), secret.toUtf8());
        QCOMPARE(QFileInfo(file).permissions() & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
        QVERIFY(set.keyring.get(u"ai-server:"_s + set.hub.server.url()).isEmpty());
        for (const QString &kept :
             {set.config(), set.state() + u"/ai-changes.json"_s, set.state() + u"/work.json"_s, Log::path(set.state())})
            QVERIFY2(!read(kept).contains(secret.toUtf8()), qPrintable(kept));
        QVERIFY(read(Log::path(set.state())).contains("set the hub's AI"));
        QVERIFY(!compact(answer).contains(secret.toUtf8()));
        QVERIFY(!compact(set.fromLaptop({{"request", "ai"}})).contains(secret.toUtf8()));
        // Forgotten when asked to be.
        QJsonObject forget = SetHub::setting(set.hub.server.url());
        forget.insert("forget_key"_L1, true);
        QVERIFY(!set.fromLaptop(forget).value("key"_L1).toBool());
        QVERIFY(!QFileInfo::exists(file));
    }

    void aBadChangeIsRefusedWhole_data() {
        QTest::addColumn<QString>("field");
        QTest::addColumn<QJsonValue>("value");
        const auto row = [](const char *name, const QString &field, const QJsonValue &value) { QTest::newRow(name) << field << value; };
        row("a program", u"provider"_s, u"command"_s);
        row("an agent", u"provider"_s, u"claude"_s);
        row("a field of config.json", u"ai_command"_s, u"/bin/sh"_s);
        row("a path", u"libraries"_s, u"/etc"_s);
        row("another capability", u"capability"_s, u"answers"_s);
        row("a file address", u"address"_s, u"file:///etc/passwd"_s);
        row("a path as address", u"address"_s, u"/etc/passwd"_s);
        row("a user in the address", u"address"_s, u"http://user:word@server/v1"_s);
        row("a query", u"address"_s, u"http://server/v1?x=1"_s);
        row("a cloud's metadata", u"address"_s, u"http://169.254.169.254/latest"_s);
        row("the same in one number", u"address"_s, u"http://2852039166/latest"_s);
        row("the same mapped", u"address"_s, u"http://[::ffff:169.254.169.254]/"_s);
        row("link-local", u"address"_s, u"http://[fe80::1]/v1"_s);
        row("metadata by name", u"address"_s, u"http://metadata.google.internal/"_s);
        row("a line break", u"address"_s, u"http://server/v1\r\nHost: other"_s);
        row("a model with spaces", u"model"_s, u"model; rm -rf /"_s);
        row("a key with a line break", u"key"_s, QString(secret + u"\r\nX-Other: 1"_s));
        row("a key that is a number", u"key"_s, 4711);
        row("hosted in words", u"hosted"_s, u"yes"_s);
        row("a confirmation in words", u"confirm"_s, u"yes"_s);
        row("a negative confirmation", u"confirm"_s, QJsonObject{{"books", -1}});
    }
    void aBadChangeIsRefusedWhole() {
        QFETCH(const QString, field);
        QFETCH(const QJsonValue, value);
        SetHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const QByteArray before = read(set.config());
        QJsonObject request = SetHub::setting(set.hub.server.url());
        request.insert("key"_L1, secret);
        request.insert(field, value);
        const QJsonObject answer = set.fromLaptop(request);
        QVERIFY2(!answer.value("ok"_L1).toBool(), qPrintable(QString::fromUtf8(compact(answer))));
        QVERIFY(!compact(answer).contains(secret.toUtf8()));
        QCOMPARE(read(set.config()), before);
        QVERIFY(!QFileInfo::exists(set.state() + u"/ai-changes.json"_s));
        QVERIFY(!QFileInfo::exists(set.state() + u"/secrets"_s));
        QVERIFY(!read(Log::path(set.state())).contains(secret.toUtf8()));
    }

    void openAisAddressIsNotAComputersToSay() {
        // OPENAI_API_KEY of the hub's environment goes to OpenAI and nowhere else.
        const auto choice =
            HubAiRequest::read({{"capability", "quick"}, {"provider", "openai"}, {"hosted", false}, {"address", "http://elsewhere/v1"}});
        QVERIFY(!choice);
        QCOMPARE(choice.error().code(), Failure::Code::HubAiField);
        QVERIFY(!HubAiRequest::read({{"capability", "quick"}, {"provider", "custom"}, {"hosted", false}}));
        QCOMPARE(HubAiRequest::address(u"http://desktop:11434"_s), u"http://desktop:11434/v1"_s);
    }

    void onlyTheOwnersComputersAsk() {
        SetHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        HubSession session(set.hub.computers, set.hub.laptop,
                           [&set](const QByteArray &line) { return set.hub.requests.answerLine(line, set.hub.keeper).trimmed(); });
        QVERIFY(QJsonDocument::fromJson(session.answer(compact(HubSession::hello()))).object().value("ok"_L1).toBool());
        // The hub is another's from now on, while the session is open.
        const QString file = set.state() + u"/computers.json"_s;
        QJsonObject kept = QJsonDocument::fromJson(read(file)).object();
        kept.insert("owner"_L1, u"someone-else"_s);
        kept.remove("owner_ids"_L1);
        QVERIFY(Fixtures::write(file, compact(kept)));
        const QByteArray before = read(set.config());
        const QString notOwner = Failure(Failure::Code::HubNotOwner).english();
        for (const QJsonObject &request : {SetHub::setting(set.hub.server.url()), QJsonObject{{"request", "ai"}},
                                           QJsonObject{{"request", "ai-test"}}, QJsonObject{{"request", "work-retry"}}}) {
            const QJsonObject answer = QJsonDocument::fromJson(session.answer(compact(request))).object();
            QCOMPARE(answer.value("error"_L1).toString(), notOwner);
        }
        QCOMPARE(read(set.config()), before);
        QCOMPARE(chats(set.hub.server), 0);
        // A key that isn't linked says nothing at all.
        HubSession stranger(set.hub.computers, u"SHA256:stranger"_s, [](const QByteArray &) -> QByteArray { return "{\"ok\":true}"; });
        QVERIFY(!QJsonDocument::fromJson(stranger.answer(compact(HubSession::hello()))).object().value("ok"_L1).toBool());
    }

    // A change sent before the hello, or broken, is refused, and its key isn't logged.
    void whatASessionRefusesKeepsNoKeyInTheLog() {
        SetHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const auto relay = [](const QByteArray &) -> QByteArray { return {}; };
        QJsonObject request = SetHub::setting(set.hub.server.url());
        request.insert("key"_L1, secret);
        HubSession early(set.hub.computers, set.hub.laptop, relay);
        QVERIFY(!early.answer(compact(request)).contains(secret.toUtf8()));
        HubSession broken(set.hub.computers, set.hub.laptop, relay);
        QVERIFY(!broken.answer(compact(request).chopped(1)).contains(secret.toUtf8()));
        const QByteArray log = read(Log::path(set.state()));
        QVERIFY(log.contains("refused"));
        QVERIFY2(!log.contains(secret.toUtf8()), log.constData());
    }

    void hostedWorkIsConfirmedByHowManyBooksWait() {
        SetHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const QByteArray before = read(set.config());
        QJsonObject request = SetHub::setting(hostedAddress);
        request.insert("hosted"_L1, true);
        request.insert("key"_L1, secret);
        const QJsonObject asked = set.fromLaptop(request);
        QVERIFY2(asked.value("ok"_L1).toBool(), qPrintable(QString::fromUtf8(compact(asked))));
        QVERIFY(!asked.value("applied"_L1).toBool());
        const QJsonObject confirm = asked.value("confirm"_L1).toObject();
        QCOMPARE(confirm.value("books"_L1).toInt(), 1);
        QVERIFY(confirm.value("characters"_L1).toInt() > 10000);
        QVERIFY(confirm.value("requests"_L1).toInt() >= 1);
        QCOMPARE(confirm.value("to"_L1).toString(), u"ai.example.invalid"_s);
        // Fewer than wait is no yes; nothing is changed, kept or recorded meanwhile.
        request.insert("confirm"_L1, QJsonObject{{"books", 0}});
        QVERIFY(!set.fromLaptop(request).value("applied"_L1).toBool());
        QCOMPARE(read(set.config()), before);
        QVERIFY(!QFileInfo::exists(set.state() + u"/secrets"_s));
        QVERIFY(!QFileInfo::exists(set.state() + u"/ai-changes.json"_s));
        // Not allowed, nothing is asked: the same server saved without hosted work.
        QJsonObject local = SetHub::setting(hostedAddress);
        QVERIFY(set.fromLaptop(local).value("applied"_L1).toBool());
        QCOMPARE(set.fromLaptop({{"request", "ai"}}).value("usable"_L1).toObject().value("why"_L1).toString(), u"hosted-not-allowed"_s);
        request.insert("confirm"_L1, QJsonObject{{"books", 1}});
        // Allowed, without the work being let run to a server that isn't there.
        set.ai.reset();
        set.ai = std::make_unique<HubAi>(HubAi::Parts{.settings = set.config(),
                                                      .state = set.state(),
                                                      .secrets = *set.secrets,
                                                      .waiting = [&set] { return set.hub.work->waiting(); },
                                                      .changing = [] {},
                                                      .changed = [] {}});
        set.ai->addTo(set.hub.requests);
        const QJsonObject allowed = set.fromLaptop(request);
        QVERIFY(allowed.value("applied"_L1).toBool());
        QVERIFY(allowed.value("hosted"_L1).toBool());
    }

    void aChangeThatCantBeRecordedOrReadIsntMade() {
        SetHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        QJsonObject request = SetHub::setting(set.hub.server.url());
        request.insert("key"_L1, secret);
        const QByteArray before = read(set.config());
        QVERIFY(Fixtures::write(set.state() + u"/ai-changes.json"_s, "not json"));
        QVERIFY(!set.fromLaptop(request).value("ok"_L1).toBool());
        QCOMPARE(read(set.config()), before);
        QVERIFY(!QFileInfo::exists(set.state() + u"/secrets"_s));
        QVERIFY(QFile::remove(set.state() + u"/ai-changes.json"_s));
        QVERIFY(Fixtures::write(set.config(), "{ a typo"));
        QVERIFY(!set.fromLaptop(request).value("ok"_L1).toBool());
        QCOMPARE(read(set.config()), QByteArray("{ a typo"));
        QVERIFY(!QFileInfo::exists(set.state() + u"/secrets"_s));
    }

    void theTestRunsOnTheHubAndSaysNoKey() {
        SetHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        // The server says the key back, as some do.
        set.hub.server.answering = [](const FakeServer::Request &asked) {
            if (!asked.line.startsWith("POST"))
                return answered(asked);
            const QJsonObject error{{"message", u"Bad key %1 given"_s.arg(secret)}};
            return FakeServer::Reply{.status = "400 Bad Request", .body = compact({{"error", error}}), .type = "application/json"};
        };
        QJsonObject request = SetHub::setting(set.hub.server.url());
        request.insert("key"_L1, secret);
        QVERIFY(set.fromLaptop(request).value("applied"_L1).toBool());
        // The hub's work fails on it too: the key is blanked from why, wherever that is kept and told.
        QVERIFY(QTest::qWaitFor([&set] { return !set.hub.work->busy() && compact(set.hub.ask({{"request", "work"}})).contains("***"); },
                                30000));
        QVERIFY(!compact(set.fromLaptop({{"request", "work"}})).contains(secret.toUtf8()));
        for (const QString &kept : {set.state() + u"/work.json"_s, Log::path(set.state())})
            QVERIFY2(!read(kept).contains(secret.toUtf8()), qPrintable(kept));
        const auto run = [&set](bool once) {
            QJsonObject test = set.fromLaptop({{"request", "ai-test"}, {"hosted_once", once}}).value("test"_L1).toObject();
            if (!QTest::qWaitFor(
                    [&] {
                        test = set.fromLaptop({{"request", "ai"}}).value("test"_L1).toObject();
                        return test.value("state"_L1).toString() != u"running"_s;
                    },
                    30000))
                return QJsonObject();
            return test;
        };
        const QJsonObject failed = run(false);
        QCOMPARE(failed.value("state"_L1).toString(), u"failed"_s);
        QVERIFY2(failed.value("message"_L1).toString().contains(u"***"_s), qPrintable(QString::fromUtf8(compact(failed))));
        QVERIFY(!compact(failed).contains(secret.toUtf8()));
        set.hub.server.answering = [](const FakeServer::Request &asked) { return answeredWith(asked, u"Working fine."_s); };
        const QJsonObject passed = run(false);
        QCOMPARE(passed.value("state"_L1).toString(), u"passed"_s);
        QCOMPARE(passed.value("said"_L1).toString(), u"Working fine."_s);
        // Someone else's computer, not allowed: nothing is sent.
        QVERIFY(set.fromLaptop(SetHub::setting(hostedAddress)).value("applied"_L1).toBool());
        const QJsonObject refused = run(false);
        QCOMPARE(refused.value("why"_L1).toString(), u"hosted-not-allowed"_s);
        QVERIFY(!set.fromLaptop({{"request", "ai-test"}, {"url", "http://other"}}).value("ok"_L1).toBool());
    }

    void aHubFromBeforeIsToldAsSuchAndGetsNoKey() {
        QStringList asked;
        const HubClient::Ask old = [&asked](const QJsonObject &request) -> std::expected<QJsonObject, Failure> {
            asked << request.value("request"_L1).toString();
            return std::unexpected(Failure::said(Failure(Failure::Code::HubUnknownRequest, {asked.last()}).english()));
        };
        const auto tested = HubClient::testAi(u"nas"_s, old, {});
        QVERIFY(!tested);
        QCOMPARE(tested.error().code(), Failure::Code::HubTooOld);
        QCOMPARE(asked, QStringList{u"ai"_s});
    }

    void theCommandLineSetsAndTestsIt() {
        SetHub set;
        const QString started = set.start({});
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
        const auto omabook = [&environment](const QStringList &arguments, const QByteArray &input = {}) {
            QProcess run;
            run.setProcessEnvironment(environment);
            run.start(QString::fromLatin1(OMABOOK_BINARY), arguments);
            run.write(input);
            run.closeWriteChannel();
            if (!QTest::qWaitFor([&] { return run.state() == QProcess::NotRunning; }, 30000))
                return std::pair{-1, QString()};
            return std::pair{run.exitCode(), QString::fromUtf8(run.readAllStandardOutput() + run.readAllStandardError())};
        };
        const auto [code, said] =
            omabook({u"hub"_s, u"ai"_s, u"set"_s, u"--provider"_s, u"custom"_s, u"--address"_s, set.hub.server.url(), u"--read-key"_s},
                    secret.toUtf8() + '\n');
        QVERIFY2(code == 0, qPrintable(said));
        QVERIFY2(said.contains(u"Key set:  yes"_s) && !said.contains(secret), qPrintable(said));
        set.hub.server.answering = [](const FakeServer::Request &asked) { return answeredWith(asked, u"Working fine."_s); };
        const auto [tested, answer] = omabook({u"hub"_s, u"ai"_s, u"test"_s});
        QVERIFY2(tested == 0 && answer.contains(u"Working fine."_s), qPrintable(answer));
        // Hosted work without a yes changes nothing.
        const auto [asked, waiting] = omabook({u"hub"_s, u"ai"_s, u"set"_s, u"--address"_s, hostedAddress, u"--hosted"_s, u"on"_s});
        QVERIFY2(asked == 1 && waiting.contains(u"--yes"_s), qPrintable(waiting));
        QVERIFY(!read(set.config()).contains("ai.example.invalid"));
        // The model that sees a phone's photos, beside it (#457).
        const auto [seeing, sees] = omabook({u"hub"_s, u"ai"_s, u"set"_s, u"--pictures"_s, u"--provider"_s, u"custom"_s, u"--address"_s,
                                             set.hub.server.url(), u"--model"_s, u"seeing-model"_s, u"--read-key"_s},
                                            secret.toUtf8() + '\n');
        QVERIFY2(seeing == 0 && sees.contains(u"seeing-model"_s) && sees.contains(u"Key set:  yes"_s) && !sees.contains(secret),
                 qPrintable(sees));
        QVERIFY(sees.contains(u"Seeing pictures"_s));
        const auto [shown, standing] = omabook({u"hub"_s, u"ai"_s, u"--pictures"_s});
        QVERIFY2(shown == 0 && standing.contains(u"seeing-model"_s), qPrintable(standing));
        const auto [looked, looking] = omabook({u"hub"_s, u"ai"_s, u"test"_s, u"--pictures"_s});
        QVERIFY2(looked == 0 && looking.contains(u"Working fine."_s), qPrintable(looking));
        QVERIFY(set.hub.server.received.last().body.contains("data:image/png;base64,"));
        // Hosted seeing pictures is said on the command line, and needs no count of books.
        const auto [hosted, allowed] =
            omabook({u"hub"_s, u"ai"_s, u"set"_s, u"--pictures"_s, u"--provider"_s, u"gemini"_s, u"--hosted"_s, u"on"_s});
        QVERIFY2(hosted == 0 && allowed.contains(u"Photos may go to someone else's computer: yes"_s), qPrintable(allowed));
    }

    // The model the hub sees a phone's photos with (#457), set as its quick
    // model is and beside it, its key kept as that one's, and tested on the
    // hub with a picture.
    void aLinkedComputerSetsTheModelThatSeesPictures() {
        SetHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const QJsonObject before = set.fromLaptop({{"request", "ai"}});
        // At first the hub's AI server sees them, with its main model.
        QCOMPARE(before.value("pictures"_L1).toObject().value("provider"_L1).toString(), u"ai-server"_s);
        QCOMPARE(before.value("pictures"_L1).toObject().value("providers"_L1).toArray(), (QJsonArray{"ai-server", "custom", "gemini"}));
        const QString address = set.hub.server.url();
        QJsonObject request = seeingAt(address);
        request.insert("key"_L1, secret);
        request.insert("computer"_L1, u"someone"_s);
        const QJsonObject answer = set.fromLaptop(request);
        QVERIFY2(answer.value("applied"_L1).toBool(), qPrintable(QString::fromUtf8(compact(answer))));
        const QJsonObject pictures = answer.value("pictures"_L1).toObject();
        QCOMPARE(pictures.value("provider"_L1).toString(), u"custom"_s);
        QCOMPARE(pictures.value("address"_L1).toString(), address);
        QCOMPARE(pictures.value("model"_L1).toString(), u"seeing-model"_s);
        QVERIFY(pictures.value("key"_L1).toBool());
        QVERIFY(!pictures.value("hosted"_L1).toBool());
        QVERIFY2(pictures.value("usable"_L1).toObject().value("available"_L1).toBool(), qPrintable(QString::fromUtf8(compact(pictures))));
        // The quick model is as it was.
        for (const char *field : {"provider", "address", "model", "hosted"})
            QCOMPARE(answer.value(QLatin1StringView(field)), before.value(QLatin1StringView(field)));
        const QJsonObject change = answer.value("changes"_L1).toArray().first().toObject();
        QCOMPARE(change.value("computer"_L1).toString(), u"laptop"_s);
        QCOMPARE(change.value("capability"_L1).toString(), u"pictures"_s);
        QCOMPARE(change.value("key"_L1).toString(), u"set"_s);
        const QJsonObject kept =
            QJsonDocument::fromJson(read(set.config())).object()["capabilities"_L1].toObject()["pictures"_L1].toObject();
        QCOMPARE(kept.value("url"_L1).toString(), address);
        QCOMPARE(kept.value("model"_L1).toString(), u"seeing-model"_s);
        const QString file = set.state() + u"/secrets/"_s + HubSecrets::fileOf(u"ai-server:"_s + address);
        QCOMPARE(read(file), secret.toUtf8());
        for (const QString &written : {set.config(), set.state() + u"/ai-changes.json"_s, Log::path(set.state())})
            QVERIFY2(!read(written).contains(secret.toUtf8()), qPrintable(written));
        QVERIFY(!compact(answer).contains(secret.toUtf8()));
        // Tested on the hub, with a picture, through what is set.
        set.hub.server.answering = [](const FakeServer::Request &asked) { return answeredWith(asked, u"Lighthouse"_s); };
        QJsonObject test = set.fromLaptop({{"request", "ai-test"}, {"capability", "pictures"}}).value("test"_L1).toObject();
        QVERIFY(QTest::qWaitFor(
            [&] {
                test = set.fromLaptop({{"request", "ai"}}).value("test"_L1).toObject();
                return test.value("state"_L1).toString() != u"running"_s;
            },
            30000));
        QVERIFY2(test.value("state"_L1).toString() == u"passed"_s, qPrintable(QString::fromUtf8(compact(test))));
        QCOMPARE(test.value("capability"_L1).toString(), u"pictures"_s);
        QVERIFY(set.hub.server.received.last().body.contains("seeing-model"));
        QVERIFY(set.hub.server.received.last().head.contains("Bearer " + secret.toUtf8()));
        // Gemini, hosted: no book is sent for it, so no count of them is asked.
        const QJsonObject gemini = set.fromLaptop(
            {{"request", "ai-set"}, {"capability", "pictures"}, {"provider", "gemini"}, {"hosted", true}, {"key", u"gm-"_s + secret}});
        QVERIFY2(gemini.value("applied"_L1).toBool(), qPrintable(QString::fromUtf8(compact(gemini))));
        QCOMPARE(gemini.value("pictures"_L1).toObject().value("provider"_L1).toString(), u"gemini"_s);
        QVERIFY(gemini.value("pictures"_L1).toObject().value("hosted"_L1).toBool());
        QVERIFY(gemini.value("pictures"_L1).toObject().value("key"_L1).toBool());
        QVERIFY(!gemini.value("hosted"_L1).toBool());
        // And back to the hub's AI server.
        const QJsonObject server =
            set.fromLaptop({{"request", "ai-set"}, {"capability", "pictures"}, {"provider", "ai-server"}, {"hosted", false}});
        QCOMPARE(server.value("pictures"_L1).toObject().value("provider"_L1).toString(), u"ai-server"_s);
        const QJsonObject left =
            QJsonDocument::fromJson(read(set.config())).object()["capabilities"_L1].toObject()["pictures"_L1].toObject();
        QVERIFY(!left.contains("url"_L1) && !left.contains("provider"_L1));
    }

    void aBadChangeOfSeeingIsRefusedWhole_data() {
        QTest::addColumn<QJsonObject>("changed");
        QTest::addColumn<QString>("removed");
        const auto row = [](const char *name, const QJsonObject &changed, const QString &removed = {}) {
            QTest::newRow(name) << changed << removed;
        };
        row("quick's ollama", {{"provider", "ollama"}});
        row("off", {{"provider", "off"}}, u"address"_s);
        row("openai", {{"provider", "openai"}}, u"address"_s);
        row("a program", {{"provider", "command"}});
        row("an address for the AI server", {{"provider", "ai-server"}});
        row("a key for the AI server", {{"provider", "ai-server"}}, u"address"_s);
        row("a server without its address", {}, u"address"_s);
        row("a cloud's metadata", {{"address", "http://169.254.169.254/latest"}});
        row("a count of books", {{"confirm", QJsonObject{{"books", 1}}}});
        row("a model with spaces", {{"model", "model; rm -rf /"}});
    }
    void aBadChangeOfSeeingIsRefusedWhole() {
        QFETCH(const QJsonObject, changed);
        QFETCH(const QString, removed);
        SetHub set;
        const QString started = set.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const QByteArray before = read(set.config());
        QJsonObject request = seeingAt(set.hub.server.url());
        request.insert("key"_L1, secret);
        for (auto field = changed.begin(); field != changed.end(); ++field)
            request.insert(field.key(), field.value());
        request.remove(removed);
        const QJsonObject answer = set.fromLaptop(request);
        QVERIFY2(!answer.value("ok"_L1).toBool(), qPrintable(QString::fromUtf8(compact(answer))));
        QVERIFY(!compact(answer).contains(secret.toUtf8()));
        QCOMPARE(read(set.config()), before);
        QVERIFY(!QFileInfo::exists(set.state() + u"/ai-changes.json"_s));
        QVERIFY(!QFileInfo::exists(set.state() + u"/secrets"_s));
    }

    // A hub that sees no pictures for a computer yet is told as such, and sent nothing.
    void aHubFromBeforeSeeingIsToldAsSuch() {
        QStringList asked;
        const HubClient::Ask old = [&asked](const QJsonObject &request) -> std::expected<QJsonObject, Failure> {
            asked << request.value("request"_L1).toString();
            return QJsonObject{{"ok", true}, {"provider", "custom"}};
        };
        const auto tested = HubClient::testAi(u"nas"_s, old, {.hostedOnce = false, .pictures = true});
        QVERIFY(!tested);
        QCOMPARE(tested.error().code(), Failure::Code::HubTooOld);
        QCOMPARE(asked, QStringList{u"ai"_s});
    }
};

QTEST_GUILESS_MAIN(HubAiTests)
#include "hubai_tests.moc"
