// Sending that is on unless turned off, and the count of runs Sentry's release
// health is made of (#326): the run that first tells the person sends nothing,
// every way of saying no stops runs and ids too, and a run holds only what is
// listed. Every run here is a process of its own, as a start of the program is,
// and posts over the network to a server on this computer that stands in for
// Sentry; nothing leaves the computer.

#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QProcess>
#include <QSet>
#include <QTemporaryDir>
#include <QtTest>
#include <csignal>
#include <sys/resource.h>
#include <unistd.h>

#include "crashhandler.h"
#include "fixtures.h"
#include "httpserver.h"
#include "log.h"
#include "reportlaunch.h"
#include "reports.h"
#include "settings.h"

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

// Made up: no such organisation, key or project; the transport below posts to
// this computer instead.
const QString address = u"https://0123456789abcdef@o0.ingest.de.sentry.io/1"_s;

// The network, to the stand-in on `port`; with no port, a computer offline.
class ToStandIn final : public Reports::Transport {
public:
    explicit ToStandIn(quint16 port) : m_port(port), m_network(Reports::networkTransport()) {}
    void post(const Reports::Request &request, std::function<void(int)> done) override {
        if (m_port == 0) {
            done(0);
            return;
        }
        Reports::Request here = request;
        here.url = QUrl(u"http://127.0.0.1:%1%2"_s.arg(m_port).arg(request.url.path()));
        m_network->post(here, std::move(done));
    }

private:
    quint16 m_port;
    std::unique_ptr<Reports::Transport> m_network;
};

// What one start of the program is given.
struct Start {
    QString program = u"window"_s;
    QString does = u"nothing"_s;
    bool terminal = false;
    QString release = u"omabook@1.2.3"_s;
    QString dsn = address;
    QStringList environment; // NAME=value
};

[[nodiscard]] bool writeConfig(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(contents) == contents.size();
}

// The child: one run of the program in `folder`, sending to the stand-in on `port`.
int runAs(const QStringList &given) {
    const QString folder = given.value(0);
    const quint16 port = given.value(1).toUShort();
    const QString program = given.value(2);
    const QString does = given.value(3);
    const bool terminal = given.value(4) == "terminal"_L1;
    const QString config = folder + u"/config.json"_s;
    QProcessEnvironment environment;
    for (const QString &variable : given.mid(7))
        environment.insert(variable.section(u'=', 0, 0), variable.section(u'=', 1));
    const rlimit none{.rlim_cur = 0, .rlim_max = 0};
    ::setrlimit(RLIMIT_CORE, &none);
    Log::install(u"window"_s, folder);
    const Reports::Launch launch(
        {.build = {.dsn = given.value(6), .environment = u"release"_s, .release = given.value(5)},
         .configFile = config,
         .environment = environment,
         .folder = folder + u"/reports"_s,
         .place = [] { return ReportScrub::Place{.home = u"/home/nobody-here"_s, .libraries = {}, .people = {}, .plugins = {}}; },
         .transport = [port] { return std::make_unique<ToStandIn>(port); }},
        program == "none"_L1 ? QString() : program);
    launch.start();
    if (does == "crash-at-once"_L1)
        ::raise(SIGSEGV);
    Reports::flush(5s);
    if (does == "error"_L1 || does == "answer"_L1) {
        // "answer": the note's Keep On, pressed while this run goes on.
        if (does == "answer"_L1)
            Settings(config).setReportsTold(true);
        qCCritical(lcGraph) << "the database is corrupt";
        qCCritical(lcGraph) << "failed to read";
    } else if (does == "warning"_L1) {
        qWarning().noquote() << "qrc:/Reader.qml:12: TypeError: Cannot read property of null";
    } else if (does == "turn-off"_L1) {
        if (!writeConfig(config, R"({"reports": false, "reports_told_starts": true})"))
            return 3;
    } else if (does == "crash"_L1) {
        ::raise(SIGSEGV);
    } else if (does == "vanish"_L1) {
        ::_exit(0);
    }
    Reports::flush(5s);
    const QString note = launch.end(terminal);
    std::fputs(note.toUtf8().constData(), stdout);
    return 0;
}

// What the stand-in was posted: the item's type and its payload.
struct Item {
    QString type;
    QJsonObject header;
    QJsonObject payload;
    QByteArray body;
};

// A person's computer, and Sentry as it is stood in for.
struct Person {
    QTemporaryDir dir;
    QList<Item> heard;
    int status = 200;
    HttpServer server{[this](const HttpRequest &request) {
        const QList<QByteArray> lines = request.body.split('\n');
        heard << Item{.type = QJsonDocument::fromJson(lines.value(1)).object().value("type"_L1).toString(),
                      .header = QJsonDocument::fromJson(lines.value(0)).object(),
                      .payload = QJsonDocument::fromJson(lines.value(2)).object(),
                      .body = request.body};
        return HttpResponse::json(status, "{}");
    }};
    quint16 port = server.listen(QHostAddress::LocalHost, 0).value_or(0);

    [[nodiscard]] QString config() const { return dir.filePath(u"config.json"_s); }
    [[nodiscard]] bool configured(const QByteArray &contents) const { return writeConfig(config(), contents); }
    [[nodiscard]] bool told() const { return configured(R"({"reports_told_starts": true})"); }
    [[nodiscard]] QString folder() const { return dir.filePath(u"reports"_s); }
    [[nodiscard]] QStringList runs() const { return Reports::Runs(folder()).files(); }
    [[nodiscard]] bool hasId() const { return QFileInfo::exists(folder() + u"/install-id"_s); }

    // Starts the program as `start` says and waits for it to end; what it printed, or
    // a null array where it didn't end as it should.
    [[nodiscard]] QByteArray starts(const Start &start = {}, bool offline = false) const {
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(),
                    QStringList{u"--run"_s, dir.path(), QString::number(offline ? 0 : port), start.program, start.does,
                                start.terminal ? u"terminal"_s : u"-"_s, start.release, start.dsn}
                        + start.environment);
        // The stand-in answers from this process's event loop.
        if (!QTest::qWaitFor([&child] { return child.state() == QProcess::NotRunning; }, 20000))
            return {};
        if (child.exitStatus() != QProcess::NormalExit && !start.does.startsWith("crash"_L1))
            return {};
        // Empty, and not null, where it said nothing.
        return QByteArray("") + child.readAllStandardOutput();
    }

    [[nodiscard]] QList<QJsonObject> sessions() const { return of(u"session"_s); }
    [[nodiscard]] QList<QJsonObject> events() const { return of(u"event"_s); }
    [[nodiscard]] QSet<QString> sids() const {
        QSet<QString> ids;
        for (const QJsonObject &session : sessions())
            ids.insert(session.value("sid"_L1).toString());
        return ids;
    }

private:
    [[nodiscard]] QList<QJsonObject> of(const QString &type) const {
        QList<QJsonObject> payloads;
        for (const Item &item : heard)
            if (item.type == type)
                payloads << item.payload;
        return payloads;
    }
};

} // namespace

class ReportRunsTests : public QObject {
    Q_OBJECT

private slots:
    void theRunThatTellsSendsNothing_data() {
        QTest::addColumn<QString>("does");
        QTest::newRow("the note left unanswered") << u"error"_s;
        QTest::newRow("the note answered while it runs") << u"answer"_s;
    }
    void theRunThatTellsSendsNothing() {
        QFETCH(QString, does);
        const Person person;
        QVERIFY(!person.starts({.does = does}).isNull());
        QVERIFY(person.heard.isEmpty());
        // Nothing counted, and no id made that could be sent.
        QVERIFY(person.runs().isEmpty());
        QVERIFY(!person.hasId());
        // The error waits, and goes once the person was told and didn't turn it off.
        QCOMPARE(Reports::Store(person.folder()).waiting().size(), 2);
        QVERIFY(person.told());
        QVERIFY(!person.starts().isNull());
        QCOMPARE(person.events().size(), 2);
        QCOMPARE(person.sids().size(), 1);
    }

    void aCommandTellsOnceAtATerminalAndSendsFromThenOn() {
        const Person person;
        const Start command{.program = u"cli"_s, .terminal = true};
        const QByteArray first = person.starts(command);
        QVERIFY2(first.contains("omabook reports off"), first.constData());
        QVERIFY2(first.contains("counts its starts"), first.constData());
        QVERIFY(person.heard.isEmpty());
        QVERIFY(person.runs().isEmpty());
        QVERIFY(!person.hasId());
        QVERIFY(Settings(person.config()).reportsTold());
        const QByteArray second = person.starts(command);
        QVERIFY2(second.isEmpty(), second.constData());
        QCOMPARE(person.sids().size(), 1);
    }

    // Scripts, agents: no one reads what is said, so no one is told.
    void whereNobodyIsToldNothingIsEverSent() {
        const Person person;
        for (const QString &program : {u"cli"_s, u"mcp"_s, u"cli"_s, u"mcp"_s}) {
            const QByteArray said = person.starts({.program = program, .does = u"error"_s});
            QVERIFY2(said.isEmpty(), said.constData());
        }
        QVERIFY(person.heard.isEmpty());
        QVERIFY(person.runs().isEmpty());
        QVERIFY(!person.hasId());
        QVERIFY(!Settings(person.config()).reportsTold());
    }

    void everyWayOffSendsNoRunAndNoId_data() {
        QTest::addColumn<QByteArray>("config");
        QTest::addColumn<QString>("variable");
        QTest::addColumn<QString>("dsn");
        QTest::addColumn<QString>("program");
        const QByteArray told = R"({"reports_told_starts": true})";
        const auto row = [&told](const char *name, const QByteArray &config, const QString &variable) {
            QTest::newRow(name) << (config.isEmpty() ? told : config) << variable << address << u"window"_s;
        };
        row("turned off", R"({"reports": false, "reports_told_starts": true})", {});
        row("turned off as a word", R"({"reports": "false", "reports_told_starts": true})", {});
        row("a config.json that can't be read", R"({"reports_told_starts": )", {});
        row("OMABOOK_NO_REPORTS", {}, u"OMABOOK_NO_REPORTS=1"_s);
        row("DO_NOT_TRACK", {}, u"DO_NOT_TRACK=1"_s);
        row("CI", {}, u"CI=true"_s);
        row("ctest", {}, u"CTEST_INTERACTIVE_DEBUG_MODE=0"_s);
        row("a test of Qt's", {}, u"QTEST_FUNCTION_TIMEOUT=1"_s);
        row("offscreen", {}, u"QT_QPA_PLATFORM=offscreen"_s);
        QTest::newRow("no address") << told << QString() << QString() << u"window"_s;
        QTest::newRow("the hub") << told << QString() << address << u"none"_s;
    }
    void everyWayOffSendsNoRunAndNoId() {
        QFETCH(QByteArray, config);
        QFETCH(QString, variable);
        QFETCH(QString, dsn);
        QFETCH(QString, program);
        const Person person;
        QVERIFY(person.configured(config));
        const QStringList environment = variable.isEmpty() ? QStringList() : QStringList{variable};
        const QByteArray said =
            person.starts({.program = program, .does = u"error"_s, .terminal = true, .dsn = dsn, .environment = environment});
        QVERIFY2(!said.isNull() && said.isEmpty(), said.constData());
        QVERIFY(person.heard.isEmpty());
        QVERIFY(person.runs().isEmpty());
        QVERIFY(!person.hasId());
    }

    void theHubAndTheReportsCommandReportNothing() {
        QCOMPARE(Reports::programOf({u"omabook"_s, u"hub"_s, u"run"_s}, true), QString());
        QCOMPARE(Reports::programOf({u"omabook"_s, u"hub"_s, u"session"_s}, true), QString());
        QCOMPARE(Reports::programOf({u"omabook"_s, u"reports"_s}, true), QString());
        QCOMPARE(Reports::programOf({u"omabook"_s, u"mcp"_s}, true), u"mcp"_s);
        QCOMPARE(Reports::programOf({u"omabook"_s, u"mcp"_s, u"install"_s}, true), u"cli"_s);
        QCOMPARE(Reports::programOf({u"omabook"_s, u"list"_s}, true), u"cli"_s);
        QCOMPARE(Reports::programOf({u"omabook"_s, u"open"_s}, false), u"window"_s);
    }

    void someoneWhoDeclinedStaysOff() {
        const Person person;
        // As an earlier version noted "Don't Send".
        const QByteArray declined = R"({"reports": false, "reports_told": true})";
        QVERIFY(person.configured(declined));
        for (int i = 0; i < 2; ++i) {
            const QByteArray said = person.starts({.program = u"cli"_s, .terminal = true});
            QVERIFY2(said.isEmpty(), said.constData());
            QVERIFY(!person.starts({.does = u"error"_s}).isNull());
        }
        QVERIFY(person.heard.isEmpty());
        QVERIFY(!person.hasId());
        QVERIFY(!Settings(person.config()).reports());
    }

    // Asked about crash reports only: told again, now that starts are reported.
    void aYesToCrashReportsAloneIsToldAboutStartsFirst() {
        const Person person;
        QVERIFY(person.configured(R"({"reports": true, "reports_told": true})"));
        QVERIFY(!person.starts({.does = u"error"_s}).isNull());
        QVERIFY(person.heard.isEmpty());
        QVERIFY(!person.hasId());
    }

    void aRunSaysItsStartAndHowItEndedAndNothingElse() {
        const Person person;
        QVERIFY(person.told());
        QVERIFY(!person.starts().isNull());
        QCOMPARE(person.heard.size(), 2);
        const QList<QJsonObject> sessions = person.sessions();
        QCOMPARE(sessions.size(), 2);
        const QJsonObject &began = sessions.at(0);
        const QJsonObject &ended = sessions.at(1);
        QCOMPARE(began.keys(), (QStringList{u"attrs"_s, u"did"_s, u"errors"_s, u"init"_s, u"sid"_s, u"started"_s, u"status"_s}));
        QCOMPARE(ended.keys(), (QStringList{u"attrs"_s, u"did"_s, u"duration"_s, u"errors"_s, u"sid"_s, u"started"_s, u"status"_s}));
        QCOMPARE(began.value("init"_L1), QJsonValue(true));
        QCOMPARE(began.value("status"_L1).toString(), u"ok"_s);
        QCOMPARE(ended.value("status"_L1).toString(), u"exited"_s);
        QVERIFY(ended.value("duration"_L1).isDouble());
        QVERIFY(ended.value("duration"_L1).toDouble() >= 0);
        QCOMPARE(ended.value("errors"_L1).toInt(), 0);
        for (const char *same : {"sid", "did", "started", "attrs"})
            QCOMPARE(ended.value(QLatin1StringView(same)), began.value(QLatin1StringView(same)));
        QCOMPARE(began.value("sid"_L1).toString().size(), 36);
        QCOMPARE(began.value("did"_L1).toString(), Reports::Store(person.folder()).installId());
        QVERIFY(QDateTime::fromString(began.value("started"_L1).toString(), Qt::ISODateWithMs).isValid());
        QCOMPARE(began.value("attrs"_L1).toObject(), (QJsonObject{{u"release"_s, u"omabook@1.2.3"_s}, {u"environment"_s, u"release"_s}}));
        for (const Item &item : person.heard)
            QCOMPARE(item.header.keys(), QStringList{u"sent_at"_s});
        QVERIFY(person.runs().isEmpty());
    }

    void aLoggedErrorMakesTheRunErroredAndAWarningDoesNot() {
        const Person person;
        QVERIFY(person.told());
        QVERIFY(!person.starts({.does = u"error"_s}).isNull());
        QList<QJsonObject> sessions = person.sessions();
        QVERIFY(sessions.size() >= 2);
        QCOMPARE(sessions.last().value("status"_L1).toString(), u"exited"_s);
        QCOMPARE(sessions.last().value("errors"_L1).toInt(), 2);
        QCOMPARE(std::ranges::count_if(sessions, [](const QJsonObject &one) { return one.contains("init"_L1); }), 1);
        const Person warned;
        QVERIFY(warned.told());
        QVERIFY(!warned.starts({.does = u"warning"_s}).isNull());
        QCOMPARE(warned.events().size(), 1);
        QCOMPARE(warned.sessions().last().value("errors"_L1).toInt(), 0);
    }

    void aCrashIsSaidByTheNextStart_data() {
        QTest::addColumn<QString>("does");
        QTest::addColumn<bool>("offline");
        QTest::newRow("after its start was sent") << u"crash"_s << false;
        QTest::newRow("before anything was sent") << u"crash-at-once"_s << true;
    }
    void aCrashIsSaidByTheNextStart() {
        if (!CrashHandler::available())
            QSKIP("A sanitizer reports crashes itself; no handler is installed under it.");
        QFETCH(QString, does);
        QFETCH(bool, offline);
        Person person;
        QVERIFY(person.told());
        QVERIFY(!person.starts({.does = does}, offline).isNull());
        QCOMPARE(person.sessions().size(), offline ? 0 : 1);
        const QString crashed = Reports::Runs::read(person.runs().value(0)).value_or(Reports::Run()).id;
        person.heard.clear();
        QVERIFY(!person.starts().isNull());
        QList<QJsonObject> said;
        for (const QJsonObject &session : person.sessions())
            if (session.value("sid"_L1).toString() == crashed)
                said << session;
        QCOMPARE(said.size(), 1);
        QCOMPARE(said.first().value("status"_L1).toString(), u"crashed"_s);
        QCOMPARE(said.first().value("errors"_L1).toInt(), 1);
        QVERIFY(said.first().value("duration"_L1).toDouble() >= 0);
        QCOMPARE(said.first().contains("init"_L1), offline);
        QVERIFY(person.runs().isEmpty());
    }

    void aRunKilledWithoutATraceIsAStartAndNoMore() {
        Person person;
        QVERIFY(person.told());
        QVERIFY(!person.starts({.does = u"vanish"_s}, true).isNull());
        QCOMPARE(person.runs().size(), 1);
        const QString gone = Reports::Runs::read(person.runs().first()).value_or(Reports::Run()).id;
        QVERIFY(!person.starts().isNull());
        QVERIFY(!person.starts().isNull());
        QList<QJsonObject> said;
        for (const QJsonObject &session : person.sessions())
            if (session.value("sid"_L1).toString() == gone)
                said << session;
        QCOMPARE(said.size(), 1);
        QCOMPARE(said.first().value("status"_L1).toString(), u"ok"_s);
        QCOMPARE(said.first().value("init"_L1), QJsonValue(true));
        QVERIFY(person.runs().isEmpty());
        // One whose start was sent has nothing left to say.
        person.heard.clear();
        QVERIFY(!person.starts({.does = u"vanish"_s}).isNull());
        QVERIFY(!person.starts().isNull());
        QCOMPARE(person.sessions().size(), 3);
        QVERIFY(person.runs().isEmpty());
    }

    void commandsAreCountedOnceADayAndTheOthersEveryRun() {
        const Person person;
        QVERIFY(person.told());
        for (int i = 0; i < 3; ++i)
            QVERIFY(!person.starts({.program = u"cli"_s}).isNull());
        // The day may turn between two of them.
        const qsizetype commands = person.sids().size();
        QVERIFY(commands >= 1 && commands <= 2);
        for (int i = 0; i < 2; ++i) {
            QVERIFY(!person.starts({.program = u"mcp"_s}).isNull());
            QVERIFY(!person.starts().isNull());
        }
        QCOMPARE(person.sids().size(), commands + 4);
        // Another release counts anew.
        QVERIFY(!person.starts({.program = u"cli"_s, .release = u"omabook@1.2.4"_s}).isNull());
        QCOMPARE(person.sids().size(), commands + 5);
    }

    void aDayIsClaimedOnceForAnInstallAndARelease() {
        QTemporaryDir dir;
        const Reports::Runs runs(dir.path());
        const QDate day(2026, 3, 1);
        QVERIFY(runs.claimDay(u"omabook@1"_s, u"a"_s, day));
        QVERIFY(!runs.claimDay(u"omabook@1"_s, u"a"_s, day));
        QVERIFY(runs.claimDay(u"omabook@2"_s, u"a"_s, day));
        QVERIFY(runs.claimDay(u"omabook@1"_s, u"b"_s, day));
        QVERIFY(!runs.claimDay(u"omabook@1"_s, u"a"_s, day));
        QVERIFY(runs.claimDay(u"omabook@1"_s, u"a"_s, day.addDays(1)));
    }

    void runsMadeOfflineAreSentLater() {
        const Person person;
        QVERIFY(person.told());
        QVERIFY(!person.starts({}, true).isNull());
        QVERIFY(person.heard.isEmpty());
        QCOMPARE(person.runs().size(), 1);
        QVERIFY(!person.starts().isNull());
        QCOMPARE(person.sids().size(), 2);
        QVERIFY(person.runs().isEmpty());
    }

    void whatWaitsIsBoundedAndDroppedWhenOld() {
        QTemporaryDir dir;
        const Reports::Runs runs(dir.path());
        const QDateTime now = QDateTime::currentDateTimeUtc();
        const QString id(32, u'a');
        for (int i = 0; i < Reports::Runs::mostWaiting + 5; ++i)
            QVERIFY(!runs.keep(Reports::newRun(id, u"omabook@1"_s, u"release"_s, now.addSecs(i - 100)), 1).isEmpty());
        QCOMPARE(runs.files().size(), Reports::Runs::mostWaiting);
        runs.forget();
        QVERIFY(!runs.keep(Reports::newRun(id, u"omabook@1"_s, u"release"_s, now.addDays(-Reports::Runs::daysKept)), 1).isEmpty());
        QVERIFY(!runs.keep(Reports::newRun(QString(32, u'b'), u"omabook@1"_s, u"release"_s, now), 1).isEmpty());
        QVERIFY(!runs.due(1, id, now));
        QVERIFY(runs.files().isEmpty());
        // Another process's run is its own to send.
        QVERIFY(!runs.keep(Reports::newRun(id, u"omabook@1"_s, u"release"_s, now), 2).isEmpty());
        QVERIFY(!runs.due(1, id, now));
        QVERIFY(runs.due(2, id, now));
    }

    void whatWasWrittenAfterARunWasSentIsStillSaid() {
        QTemporaryDir dir;
        const Reports::Runs runs(dir.path());
        const QString file =
            runs.keep(Reports::newRun(QString(32, u'a'), u"omabook@1"_s, u"release"_s, QDateTime::currentDateTimeUtc()), 1);
        QVERIFY(runs.change(file, [](Reports::Run &run) { run.over = true; }));
        QVERIFY(runs.sent(file, 0));
        const auto left = Reports::Runs::read(file);
        QVERIFY(left && left->due && left->announced);
        QVERIFY(runs.sent(file, left->revision));
        QVERIFY(!QFileInfo::exists(file));
        // Thrown away meanwhile: nothing writes it again.
        QVERIFY(!runs.change(file, [](Reports::Run &) {}));
        QVERIFY(!QFileInfo::exists(file));
    }

    void turningThemOffDropsWhatWaits() {
        Person person;
        QVERIFY(person.told());
        QVERIFY(!person.starts({.does = u"error"_s}, true).isNull());
        QVERIFY(!person.runs().isEmpty());
        QVERIFY(person.configured(R"({"reports": false, "reports_told_starts": true})"));
        QVERIFY(!person.starts().isNull());
        QVERIFY(person.runs().isEmpty());
        QVERIFY(Reports::Store(person.folder()).waiting().isEmpty());
        QVERIFY(person.heard.isEmpty());
        QVERIFY(person.told());
        QVERIFY(!person.starts().isNull());
        QCOMPARE(person.sids().size(), 1);
        QVERIFY(person.events().isEmpty());
    }

    // `omabook reports off` while an MCP server runs: its end says nothing.
    void turnedOffWhileARunGoesOnItsEndIsNotSaid() {
        const Person person;
        QVERIFY(person.told());
        QVERIFY(!person.starts({.program = u"mcp"_s, .does = u"turn-off"_s}).isNull());
        QCOMPARE(person.sessions().size(), 1);
        QCOMPARE(person.sessions().first().value("status"_L1).toString(), u"ok"_s);
        QVERIFY(person.runs().isEmpty());
    }

    void aNewIdThrowsAwayTheRunsOfTheOld() {
        const Person person;
        QVERIFY(person.told());
        QVERIFY(!person.starts({}, true).isNull());
        const Reports::Store store(person.folder());
        const QString before = store.installId();
        QVERIFY(store.resetId() != before);
        QVERIFY(person.runs().isEmpty());
        QVERIFY(!person.starts().isNull());
        QCOMPARE(person.sids().size(), 1);
        for (const Item &item : person.heard)
            QVERIFY(!item.body.contains(before.toLatin1()));
    }

    void whatTheAnswerMakesOfARun_data() {
        QTest::addColumn<int>("status");
        QTest::addColumn<bool>("kept");
        QTest::newRow("refused for what it is") << 400 << false;
        QTest::newRow("not now") << 429 << true;
        QTest::newRow("the server's trouble") << 503 << true;
    }
    void whatTheAnswerMakesOfARun() {
        QFETCH(int, status);
        QFETCH(bool, kept);
        Person person;
        person.status = status;
        QVERIFY(person.told());
        QVERIFY(!person.starts().isNull());
        QCOMPARE(!person.runs().isEmpty(), kept);
    }
};

int main(int argc, char *argv[]) {
    const QCoreApplication app(argc, argv);
    // A start of the program, in a process of its own.
    if (argc > 1 && QByteArray(argv[1]) == "--run")
        return runAs(QCoreApplication::arguments().mid(2));
    ReportRunsTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "reportruns_tests.moc"
