// What becomes a report and how it leaves (#16): a crash is written down by
// the process that crashes, which then ends as it would have, and is sent by
// the next start; errors of the log are kept a few at a time, the same once;
// nothing goes while it may not; and over the network a report is posted to
// the address alone. Nothing here reaches the network: a test's transport
// takes the requests, or a server on this computer does.

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>
#include <array>
#include <csignal>
#include <spawn.h>
#include <stdexcept>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#include "crashfile.h"
#include "crashhandler.h"
#include "crashnames.h"
#include "fixtures.h"
#include "httpserver.h"
#include "log.h"
#include "reports.h"

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

// A crash in a function the program exports, as Omabook's own are: its name is
// in the program even stripped.
namespace Crashing {
void inAnExportedFunction(void (*crash)());
[[gnu::noinline]] void inAnExportedFunction(void (*crash)()) {
    crash();
    // Something to come back to, so that the call above stays a call.
    ::sync();
}
} // namespace Crashing

namespace {

// Made up: no such organisation, key or project; no test sends there.
const QString address = u"https://0123456789abcdef@o0.ingest.de.sentry.io/1"_s;

// A book that doesn't exist: no report may name it.
constexpr auto secret = "Zebra Quixote";

// What a test's transport was handed, and what it answers.
struct Posted {
    QList<Reports::Request> requests;
    int status = 200;
    bool silent = false;
};

class FakeTransport final : public Reports::Transport {
public:
    explicit FakeTransport(Posted &posted) : m_posted(posted) {}
    void post(const Reports::Request &request, std::function<void(int)> done) override {
        m_posted.requests << request;
        if (!m_posted.silent)
            done(m_posted.status);
    }

private:
    Posted &m_posted;
};

[[nodiscard]] Reports::Setup setup(const QString &folder, Posted &posted, bool allowed) {
    return {.build = {.dsn = address, .environment = u"release"_s, .release = u"omabook@1.2.3"_s},
            .program = u"window"_s,
            .folder = folder + u"/reports"_s,
            .place = {.home = u"/home/nobody-here"_s, .libraries = {}, .people = {}, .plugins = {u"storyteller"_s}},
            .allowed = [allowed] { return allowed; },
            .transport = [&posted] { return std::make_unique<FakeTransport>(posted); }};
}

[[nodiscard]] QJsonObject eventOf(const QByteArray &envelope) { return QJsonDocument::fromJson(envelope.split('\n').value(2)).object(); }

[[nodiscard]] QList<QJsonObject> waiting(const QString &folder) {
    const Reports::Store store(folder + u"/reports"_s);
    QList<QJsonObject> events;
    for (const QString &file : store.waiting())
        events << Reports::Store::event(file).value_or(QJsonObject());
    return events;
}

// The crash itself, in a function of its own so that the stack can be seen to
// name it. A volatile pointer, so that the compiler writes through it.
[[gnu::noinline]] void writeThroughNothing() {
    int *volatile nowhere = nullptr;
    *nowhere = 1; // NOLINT(clang-analyzer-core.NullDereference): the crash this test is about
}

// What a process of its own does when asked: starts reporting into `folder`,
// says something, and ends the way asked for.
int crashAs(const QString &kind, const QString &folder) {
    static Posted posted;
    Log::install(u"window"_s, folder);
    // No core of this one is wanted, unless the test looks for it.
    if (kind != "segv-core"_L1) {
        const rlimit none{.rlim_cur = 0, .rlim_max = 0};
        ::setrlimit(RLIMIT_CORE, &none);
    }
    if (kind != "off"_L1 && !Reports::start(setup(folder, posted, false)))
        return 3;
    qCInfo(lcLibrary).noquote() << "could not read" << QString::fromLatin1(secret) + u".epub"_s;
    qCWarning(lcPlugins).noquote() << "storyteller:" << secret;
    if (kind == "segv"_L1 || kind == "segv-core"_L1)
        writeThroughNothing();
    if (kind == "segv-named"_L1)
        Crashing::inAnExportedFunction(writeThroughNothing);
    // "off" aborts, which ends by its signal under a sanitizer too.
    if (kind == "abort"_L1 || kind == "off"_L1)
        std::abort();
    if (kind == "sent"_L1)
        ::kill(::getpid(), SIGSEGV);
    // Sent by another process while this one waits, as an MCP server waits for its agent.
    if (kind == "from-elsewhere"_L1) {
        if (::fork() == 0) {
            ::kill(::getppid(), SIGSEGV);
            ::_exit(0);
        }
        for (;;)
            ::pause();
    }
    if (kind == "fatal"_L1)
        qFatal("could not open the database of %s", secret);
    if (kind == "throw"_L1)
        throw std::runtime_error(secret);
    return 4; // none of them returns
}

// Runs this program to crash as asked, and says how it ended.
[[nodiscard]] int endingOf(const QString &kind, const QString &folder) {
    const QByteArray program = QFile::encodeName(QCoreApplication::applicationFilePath());
    QByteArray mode("--crash");
    QByteArray how = kind.toLatin1();
    QByteArray where = QFile::encodeName(folder);
    QByteArray name = program;
    std::array<char *, 5> arguments{name.data(), mode.data(), how.data(), where.data(), nullptr};
    pid_t child = 0;
    if (::posix_spawn(&child, program.constData(), nullptr, nullptr, arguments.data(), environ) != 0)
        return -1;
    int status = 0;
    return ::waitpid(child, &status, 0) == child ? status : -1;
}

[[nodiscard]] QByteArray crashFileIn(const QString &folder) {
    const QStringList files = Reports::Store(folder + u"/reports"_s).crashFiles();
    if (files.size() != 1)
        return {};
    QFile file(files.first());
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// A home of its own for the command about the reports.
struct Person {
    QTemporaryDir dir;
    QString config = dir.filePath(u"config/omabook/config.json"_s);

    [[nodiscard]] QString reports() const { return dir.filePath(u"state/omabook/reports"_s); }
    // What `omabook reports <words>` says, with `variable` set to 1; its exit code in `code`.
    [[nodiscard]] QByteArray says(const QStringList &words, int &code, const QString &variable = {}) const {
        QProcess command;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(u"XDG_CONFIG_HOME"_s, dir.filePath(u"config"_s));
        environment.insert(u"XDG_STATE_HOME"_s, dir.filePath(u"state"_s));
        if (!variable.isEmpty())
            environment.insert(variable, u"1"_s);
        command.setProcessEnvironment(environment);
        command.setProcessChannelMode(QProcess::MergedChannels);
        command.start(QStringLiteral(OMABOOK_BINARY), QStringList{u"reports"_s} + words);
        code = command.waitForFinished() && command.exitStatus() == QProcess::NormalExit ? command.exitCode() : -1;
        return command.readAll();
    }
    [[nodiscard]] QJsonObject status(const QString &variable = {}) const {
        int code = 0;
        return QJsonDocument::fromJson(says({u"--json"_s}, code, variable)).object();
    }
    [[nodiscard]] QJsonObject chosen() const {
        QFile file(config);
        return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
    }
};

} // namespace

class ReportsTests : public QObject {
    Q_OBJECT

private slots:
    void cleanup() { Reports::stop(); }

    void nothingWithoutAnAddress() {
        QTemporaryDir dir;
        Posted posted;
        Reports::Setup dormant = setup(dir.path(), posted, true);
        dormant.build.dsn.clear();
        QVERIFY(!Reports::start(std::move(dormant)));
        Log::install(u"window"_s, dir.path());
        qCCritical(lcLibrary) << "could not open the database";
        Reports::deliver();
        QVERIFY(!Reports::running());
        QVERIFY(!QFileInfo::exists(dir.filePath("reports")));
        QVERIFY(posted.requests.isEmpty());
    }

    void aCrashIsWrittenDownAndEndsTheProcessAsBefore_data() {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<int>("ended");
        QTest::addColumn<QString>("signal");
        QTest::addColumn<bool>("fromElsewhere");
        QTest::newRow("a bad pointer") << u"segv"_s << SIGSEGV << u"SIGSEGV"_s << false;
        QTest::newRow("a signal sent") << u"sent"_s << SIGSEGV << u"SIGSEGV"_s << false;
        QTest::newRow("a signal from another process") << u"from-elsewhere"_s << SIGSEGV << u"SIGSEGV"_s << true;
        QTest::newRow("abort()") << u"abort"_s << SIGABRT << u"SIGABRT"_s << false;
        QTest::newRow("qFatal") << u"fatal"_s << SIGABRT << u"SIGABRT"_s << false;
        QTest::newRow("an exception nothing caught") << u"throw"_s << SIGABRT << u"SIGABRT"_s << false;
    }
    void aCrashIsWrittenDownAndEndsTheProcessAsBefore() {
        if (!CrashHandler::available())
            QSKIP("A sanitizer reports crashes itself; no handler is installed under it.");
        QFETCH(QString, kind);
        QFETCH(int, ended);
        QFETCH(QString, signal);
        QFETCH(bool, fromElsewhere);
        QTemporaryDir dir;
        const int status = endingOf(kind, dir.path());
        // Ended by the signal itself, which is what makes a core dump.
        QVERIFY2(WIFSIGNALED(status), qPrintable(QString::number(status)));
        QCOMPARE(WTERMSIG(status), ended);
        const QByteArray left = crashFileIn(dir.path());
        QVERIFY(!left.isEmpty());
        QVERIFY2(!left.contains("Zebra") && !left.contains("Quixote"), left.constData());
        const auto read = CrashFile::read(left);
        QVERIFY2(read.has_value() && read->whole, left.constData());
        QCOMPARE(read->event.signal, signal);
        QCOMPARE(read->event.sent, fromElsewhere);
        QCOMPARE(read->event.system.release, u"omabook@1.2.3"_s);
        QVERIFY2(read->event.frames.size() > 2, left.constData());
        QCOMPARE(read->event.exception, kind == "throw"_L1 ? u"std::runtime_error"_s : QString());
        QCOMPARE(read->event.message.contains("could not open the database"_L1), kind == "fatal"_L1);
        QCOMPARE(read->event.crumbs.size(), 2);
        // The program's own part, with the id its debug symbols go by.
        const auto own = std::ranges::find(read->event.images, u"omabook"_s, &Reports::Image::name);
        QVERIFY2(own != read->event.images.end(), left.constData());
        QCOMPARE(own->buildId.size(), 40);
    }

    // The stack is the crashing one: its first address is in the function that crashed.
    void theStackBeginsWhereItCrashed() {
        if (!CrashHandler::available())
            QSKIP("A sanitizer reports crashes itself.");
        QTemporaryDir dir;
        QVERIFY(WIFSIGNALED(endingOf(u"segv"_s, dir.path())));
        const auto read = CrashFile::read(crashFileIn(dir.path()));
        QVERIFY(read.has_value());
        const Reports::Frame &first = read->event.frames.first();
        const auto in = std::ranges::find_if(read->event.images, [&first](const Reports::Image &image) {
            return first.address >= image.start && first.address < image.end;
        });
        QVERIFY(in != read->event.images.end());
        QProcess names;
        names.start(u"addr2line"_s, {u"-f"_s, u"-C"_s, u"-e"_s, QCoreApplication::applicationFilePath(),
                                     u"0x"_s + QString::number(first.address - in->start, 16)});
        if (!names.waitForStarted())
            QSKIP("addr2line isn't installed here.");
        QVERIFY(names.waitForFinished());
        const QByteArray said = names.readAllStandardOutput();
        QVERIFY2(said.contains("writeThroughNothing"), said.constData());
    }

    // What reads a stack no debug symbols were uploaded for (#327).
    void theNextStartNamesOmabooksOwnFrames() {
        if (!CrashHandler::available())
            QSKIP("A sanitizer reports crashes itself.");
        QTemporaryDir dir;
        QVERIFY(WIFSIGNALED(endingOf(u"segv-named"_s, dir.path())));
        Posted posted;
        QVERIFY(Reports::start(setup(dir.path(), posted, true)));
        Reports::flush(5s);
        QCOMPARE(posted.requests.size(), 1);
        const QByteArray &sent = posted.requests.first().body;
        const QJsonArray frames = eventOf(sent).value("exception"_L1)["values"_L1][0]["stacktrace"_L1]["frames"_L1].toArray();
        QStringList names;
        for (const auto &frame : frames) {
            // Where it was is said as before, for symbols that are uploaded.
            QVERIFY(!frame.toObject().value("instruction_addr"_L1).toString().isEmpty());
            names << frame.toObject().value("function"_L1).toString();
        }
        // The name alone, without what it takes.
        QVERIFY2(names.contains(u"Crashing::inAnExportedFunction"_s), sent.constData());
        QVERIFY2(names.contains(u"main"_s), sent.constData());
        // What the program doesn't export is not guessed at from a neighbour.
        QCOMPARE(names.last(), QString());
        QVERIFY(!sent.contains(QCoreApplication::applicationDirPath().toUtf8()));
    }

    // Another build's addresses mean nothing in this one.
    void aCrashOfAnotherBuildIsNotNamed() {
        if (!CrashHandler::available())
            QSKIP("A sanitizer reports crashes itself.");
        QTemporaryDir dir;
        QVERIFY(WIFSIGNALED(endingOf(u"segv-named"_s, dir.path())));
        auto read = CrashFile::read(crashFileIn(dir.path()));
        QVERIFY(read.has_value());
        const auto own = std::ranges::find(read->event.images, u"omabook"_s, &Reports::Image::name);
        QVERIFY(own != read->event.images.end());
        own->buildId = QString(40, u'0');
        CrashNames::add(read->event);
        QVERIFY(std::ranges::all_of(read->event.frames, &QString::isEmpty, &Reports::Frame::function));
    }

    void symbolsAreSaidAsNames_data() {
        QTest::addColumn<QByteArray>("symbol");
        QTest::addColumn<QString>("name");
        QTest::newRow("a member function") << QByteArray("_ZNK7Library4findERK7QString") << u"Library::find"_s;
        QTest::newRow("a call operator") << QByteArray("_ZN6ByNameclEi") << u"ByName::operator()"_s;
        QTest::newRow("a function pointer taken") << QByteArray("_Z3runPFvvE") << u"run"_s;
        QTest::newRow("a lambda in a template") << QByteArray("_Z4callIZ4mainEUlvE_EvT_") << u"void call<main::{lambda}>"_s;
        QTest::newRow("C's own") << QByteArray("main") << u"main"_s;
        QTest::newRow("a name mangled wrongly") << QByteArray("_Zq") << QString();
    }
    void symbolsAreSaidAsNames() {
        QFETCH(QByteArray, symbol);
        QFETCH(QString, name);
        QCOMPARE(CrashNames::readable(symbol), name);
        QCOMPARE(ReportScrub::codeName(name), name);
    }

    void aCoreIsStillMade() {
        if (!CrashHandler::available())
            QSKIP("A sanitizer reports crashes itself.");
        QFile pattern(u"/proc/sys/kernel/core_pattern"_s);
        rlimit limit{};
        if (!pattern.open(QIODevice::ReadOnly) || pattern.read(1) == "|" || ::getrlimit(RLIMIT_CORE, &limit) != 0 || limit.rlim_max == 0)
            QSKIP("Cores go to another program here, or can't be made.");
        const rlimit open{.rlim_cur = limit.rlim_max, .rlim_max = limit.rlim_max};
        QVERIFY(::setrlimit(RLIMIT_CORE, &open) == 0);
        QTemporaryDir dir;
        const QString before = QDir::currentPath();
        QVERIFY(QDir::setCurrent(dir.path()));
        const int status = endingOf(u"segv-core"_s, dir.path());
        QVERIFY(QDir::setCurrent(before));
        ::setrlimit(RLIMIT_CORE, &limit);
        QVERIFY(WIFSIGNALED(status));
        QVERIFY(WCOREDUMP(status));
    }

    void nothingIsWrittenWhereReportsAreOff() {
        QTemporaryDir dir;
        const int status = endingOf(u"off"_s, dir.path());
        QVERIFY(WIFSIGNALED(status));
        QVERIFY(!QFileInfo::exists(dir.filePath("reports")));
    }

    void theNextStartSendsWhatACrashLeft() {
        if (!CrashHandler::available())
            QSKIP("A sanitizer reports crashes itself.");
        QTemporaryDir dir;
        QVERIFY(WIFSIGNALED(endingOf(u"segv"_s, dir.path())));
        Posted posted;
        QVERIFY(Reports::start(setup(dir.path(), posted, true)));
        QVERIFY(Reports::Store(dir.filePath("reports")).crashFiles().isEmpty());
        Reports::flush(5s);
        QCOMPARE(posted.requests.size(), 1);
        const Reports::Request &sent = posted.requests.first();
        QCOMPARE(sent.url, QUrl(u"https://o0.ingest.de.sentry.io/api/1/envelope/"_s));
        QVERIFY(!sent.body.contains("Zebra") && !sent.body.contains("Quixote"));
        const QJsonObject event = eventOf(sent.body);
        QCOMPARE(event.value("level"_L1).toString(), u"fatal"_s);
        QCOMPARE(event.value("release"_L1).toString(), u"omabook@1.2.3"_s);
        QCOMPARE(event.value("exception"_L1)["values"_L1][0]["type"_L1].toString(), u"SIGSEGV"_s);
        QVERIFY(!event.value("debug_meta"_L1)["images"_L1][0]["debug_id"_L1].toString().isEmpty());
        QCOMPARE(event.value("tags"_L1)["program"_L1].toString(), u"window"_s);
        // Kept as it was sent, and gone from what waits.
        const Reports::Store store(dir.filePath("reports"));
        QCOMPARE(store.last(), sent.body);
        QVERIFY(store.waiting().isEmpty());
    }

    // A signal another process sent is no fault of Omabook's: the report says
    // it was sent, so it is told apart from a crash (OMABOOK-4).
    void aSignalFromAnotherProcessIsSaidToBeSent() {
        if (!CrashHandler::available())
            QSKIP("A sanitizer reports crashes itself.");
        QTemporaryDir dir;
        QVERIFY(WIFSIGNALED(endingOf(u"from-elsewhere"_s, dir.path())));
        Posted posted;
        QVERIFY(Reports::start(setup(dir.path(), posted, true)));
        Reports::flush(5s);
        QCOMPARE(posted.requests.size(), 1);
        const QJsonObject value = eventOf(posted.requests.first().body).value("exception"_L1)["values"_L1][0].toObject();
        QCOMPARE(value.value("type"_L1).toString(), u"SIGSEGV"_s);
        QCOMPARE(value.value("value"_L1).toString(), u"SIGSEGV sent by another process"_s);
    }

    // The same crash again within a day is not said again.
    void theSameCrashIsSentOnceADay() {
        if (!CrashHandler::available())
            QSKIP("A sanitizer reports crashes itself.");
        QTemporaryDir dir;
        Posted posted;
        for (int i = 0; i < 2; ++i) {
            QVERIFY(WIFSIGNALED(endingOf(u"segv"_s, dir.path())));
            QVERIFY(Reports::start(setup(dir.path(), posted, true)));
            Reports::flush(5s);
            Reports::end();
            Reports::stop();
        }
        QCOMPARE(posted.requests.size(), 1);
    }

    void aCriticalMessageIsAReportWithWhatCameBefore() {
        QTemporaryDir dir;
        Posted posted;
        Log::install(u"window"_s, dir.path());
        QVERIFY(Reports::start(setup(dir.path(), posted, false)));
        qCInfo(lcLibrary).noquote() << "could not read" << secret;
        qCWarning(lcSync) << "the connection was refused";
        QVERIFY(waiting(dir.path()).isEmpty());
        qCCritical(lcGraph) << "the database is corrupt";
        const QList<QJsonObject> events = waiting(dir.path());
        QCOMPARE(events.size(), 1);
        const QJsonObject &event = events.first();
        QCOMPARE(event.value("level"_L1).toString(), u"error"_s);
        QCOMPARE(event.value("logger"_L1).toString(), u"graph"_s);
        QCOMPARE(event.value("tags"_L1)["category"_L1].toString(), u"graph"_s);
        QCOMPARE(event.value("logentry"_L1)["formatted"_L1].toString(), u"the database is corrupt"_s);
        QCOMPARE(event.value("stacktrace"_L1)["frames"_L1][0]["filename"_L1].toString(), u"reports_tests.cpp"_s);
        const QJsonArray before = event.value("breadcrumbs"_L1)["values"_L1].toArray();
        QCOMPARE(before.size(), 2);
        QCOMPARE(before.at(0)["category"_L1].toString(), u"library"_s);
        QCOMPARE(before.at(1)["message"_L1].toString(), u"the connection was refused"_s);
        QVERIFY(!QJsonDocument(event).toJson().contains("Zebra"));
    }

    // Two kept in the same millisecond wait in the order they were kept, and
    // so does one kept after the clock was set back (#344).
    void reportsWaitInTheOrderTheyWereKept() {
        QTemporaryDir dir;
        const Reports::Store store(dir.filePath(u"reports"_s));
        const QDateTime now = QDateTime::currentDateTimeUtc();
        const QStringList kept{u"f"_s, u"b"_s, u"d"_s, u"a"_s};
        for (const QString &id : kept)
            QVERIFY(store.keep({{u"event_id"_s, id}}, id, id == u"a"_s ? now.addSecs(-60) : now));
        QStringList waits;
        for (const QString &file : store.waiting())
            waits << Reports::Store::event(file).value_or(QJsonObject()).value("event_id"_L1).toString();
        QCOMPARE(waits, kept);
    }

    void aPluginsErrorSaysWhichPluginAndNothingItSaid() {
        QTemporaryDir dir;
        Posted posted;
        Log::install(u"window"_s, dir.path());
        QVERIFY(Reports::start(setup(dir.path(), posted, false)));
        qCCritical(lcPlugins).noquote() << "storyteller:" << "could not open the file";
        qCCritical(lcPlugins).noquote() << "zebra:" << "could not open the file";
        const QList<QJsonObject> events = waiting(dir.path());
        QCOMPARE(events.size(), 2);
        QCOMPARE(events.at(0).value("tags"_L1)["plugin"_L1].toString(), u"storyteller"_s);
        QCOMPARE(events.at(1).value("tags"_L1)["plugin"_L1].toString(), u"other"_s);
        for (const QJsonObject &event : events) {
            QVERIFY(!event.contains("logentry"_L1));
            QVERIFY(!QJsonDocument(event).toJson().contains("zebra"));
        }
    }

    void anErrorOfOurOwnViewsIsAReportAndAnyonesElseIsNot() {
        QTemporaryDir dir;
        Posted posted;
        Log::install(u"window"_s, dir.path());
        QVERIFY(Reports::start(setup(dir.path(), posted, false)));
        qWarning() << "file:///home/nobody-here/.config/omabook/ui/Main.qml:3: TypeError: Cannot read property of null";
        qWarning() << "something else";
        QVERIFY(waiting(dir.path()).isEmpty());
        qWarning().noquote() << "qrc:/Reader.qml:12: TypeError: Cannot read property 'Zebra' of undefined";
        const QList<QJsonObject> events = waiting(dir.path());
        QCOMPARE(events.size(), 1);
        QCOMPARE(events.first().value("level"_L1).toString(), u"warning"_s);
        QCOMPARE(events.first().value("logger"_L1).toString(), u"qml"_s);
        QCOMPARE(events.first().value("logentry"_L1)["formatted"_L1].toString(),
                 u"qrc:/Reader.qml:12: TypeError: Cannot read property <str> of undefined"_s);
    }

    void aSessionSendsAFewAndEachFaultOnce() {
        QTemporaryDir dir;
        Posted posted;
        Log::install(u"window"_s, dir.path());
        QVERIFY(Reports::start(setup(dir.path(), posted, false)));
        for (int i = 0; i < 3; ++i)
            qCCritical(lcGraph) << "the database is corrupt";
        QCOMPARE(waiting(dir.path()).size(), 1);
        for (const char *what : {"failed to read", "failed to write", "failed to open", "failed to close", "failed to copy",
                                 "failed to move", "failed to remove"})
            qCCritical(lcGraph) << what;
        QCOMPARE(waiting(dir.path()).size(), Reports::aSession);
    }

    void nothingIsSentUntilItMay() {
        QTemporaryDir dir;
        Posted posted;
        Log::install(u"window"_s, dir.path());
        QVERIFY(Reports::start(setup(dir.path(), posted, false)));
        qCCritical(lcGraph) << "the database is corrupt";
        Reports::flush(1s);
        QVERIFY(posted.requests.isEmpty());
        QCOMPARE(waiting(dir.path()).size(), 1);
        Reports::end();
    }

    void whatTheAnswerMakesOfAReport_data() {
        QTest::addColumn<int>("status");
        QTest::addColumn<bool>("kept");
        QTest::newRow("taken") << 200 << false;
        QTest::newRow("refused for what it is") << 400 << false;
        QTest::newRow("too large") << 413 << false;
        QTest::newRow("not now") << 429 << true;
        QTest::newRow("the server's trouble") << 503 << true;
        QTest::newRow("no answer") << 0 << true;
        QTest::newRow("sent elsewhere") << 302 << true;
    }
    void whatTheAnswerMakesOfAReport() {
        QFETCH(int, status);
        QFETCH(bool, kept);
        QTemporaryDir dir;
        Posted posted{.requests = {}, .status = status, .silent = false};
        Log::install(u"window"_s, dir.path());
        QVERIFY(Reports::start(setup(dir.path(), posted, true)));
        qCCritical(lcGraph) << "the database is corrupt";
        Reports::flush(5s);
        QCOMPARE(posted.requests.size(), 1);
        QCOMPARE(waiting(dir.path()).size(), kept ? 1 : 0);
        QCOMPARE(!Reports::Store(dir.filePath("reports")).last().isEmpty(), status == 200);
        Reports::end();
    }

    void aCommandWaitsNoLongerThanItSays() {
        QTemporaryDir dir;
        Posted posted{.requests = {}, .status = 200, .silent = true};
        Log::install(u"cli"_s, dir.path());
        QVERIFY(Reports::start(setup(dir.path(), posted, true)));
        qCCritical(lcGraph) << "the database is corrupt";
        QElapsedTimer waited;
        waited.start();
        Reports::flush(200ms);
        QVERIFY(waited.elapsed() >= 150);
        QVERIFY(waited.elapsed() < 5000);
        QCOMPARE(waiting(dir.path()).size(), 1);
        Reports::end();
    }

    void turnedOffNothingWaitingIsEverSent() {
        QTemporaryDir dir;
        Posted posted;
        Log::install(u"window"_s, dir.path());
        QVERIFY(Reports::start(setup(dir.path(), posted, false)));
        qCCritical(lcGraph) << "the database is corrupt";
        QCOMPARE(waiting(dir.path()).size(), 1);
        Reports::stop();
        QVERIFY(waiting(dir.path()).isEmpty());
        QVERIFY(!CrashHandler::installed());
        qCCritical(lcGraph) << "failed to read";
        QVERIFY(waiting(dir.path()).isEmpty());
    }

    void theInstallIdIsRandomAndCanBeReset() {
        QTemporaryDir dir;
        const Reports::Store store(dir.filePath("reports"));
        const QString first = store.installId();
        QCOMPARE(first.size(), 32);
        QCOMPARE(store.installId(), first);
        const QString second = store.resetId();
        QVERIFY(second != first);
        QCOMPARE(store.installId(), second);
    }

    void aDayHasSoManyAndNoMore() {
        QTemporaryDir dir;
        const Reports::Store store(dir.filePath("reports"));
        const QDateTime now = QDateTime::currentDateTimeUtc();
        for (int i = 0; i < Reports::Store::aDay; ++i)
            QVERIFY(store.keep({{u"event_id"_s, QString::number(i)}}, QString::number(i), now));
        QVERIFY(!store.keep({{u"event_id"_s, u"x"_s}}, u"x"_s, now));
        QVERIFY(store.keep({{u"event_id"_s, u"x"_s}}, u"x"_s, now.addDays(1)));
    }

    void theCommandTurnsThemOffAndOn() {
        const Person person;
        const bool canSend = !Reports::thisBuild().dsn.isEmpty();
        int code = 0;
        QByteArray said = person.says({}, code);
        QCOMPARE(code, 0);
        QVERIFY2(said.contains("Reports are on in the settings."), said.constData());
        QVERIFY2(canSend || said.contains("This build of Omabook sends none"), said.constData());
        QCOMPARE(person.status().value("build_can_send"_L1).toBool(), canSend);
        QVERIFY(!person.status().value("sending"_L1).toBool());

        // What waits to be sent goes when they are turned off.
        QVERIFY(Reports::Store(person.reports()).keep({{u"event_id"_s, u"a"_s}}, u"a"_s, QDateTime::currentDateTimeUtc()));
        said = person.says({u"off"_s}, code);
        QCOMPARE(code, 0);
        QVERIFY2(said.contains("Reports are off."), said.constData());
        QCOMPARE(person.chosen().value("reports"_L1), QJsonValue(false));
        QVERIFY(Reports::Store(person.reports()).waiting().isEmpty());
        QCOMPARE(person.status().value("why_off"_L1).toString(), u"turned-off"_s);

        // What a program still running left since is not sent once they are on again.
        QVERIFY(Reports::Store(person.reports()).keep({{u"event_id"_s, u"b"_s}}, u"b"_s, QDateTime::currentDateTimeUtc()));
        said = person.says({u"on"_s}, code);
        QCOMPARE(code, 0);
        QVERIFY(Reports::Store(person.reports()).waiting().isEmpty());
        QCOMPARE(person.chosen().value("reports"_L1), QJsonValue(true));
        // A build that sends nothing has told nothing yet.
        QCOMPARE(person.chosen().value("reports_told_starts"_L1).toBool(), canSend);
    }

    void theEnvironmentTurnsThemOff() {
        const Person person;
        QCOMPARE(person.status(u"OMABOOK_NO_REPORTS"_s).value("why_off"_L1).toString(), u"environment"_s);
        QCOMPARE(person.status(u"DO_NOT_TRACK"_s).value("why_off"_L1).toString(), u"do-not-track"_s);
        // A test run is off whatever the build, and a command leaves no trace of reporting.
        QVERIFY(!person.status().value("why_off"_L1).toString().isEmpty());
        QVERIFY(!QFileInfo::exists(person.reports()));
    }

    void theCommandShowsTheLastReportAsItWasSent() {
        const Person person;
        int code = 0;
        QByteArray said = person.says({u"--show-last"_s}, code);
        QCOMPARE(code, 0);
        QVERIFY2(said.contains("No report has been sent"), said.constData());
        const Reports::Store store(person.reports());
        QVERIFY(store.make());
        store.sent({}, "{\"event_id\":\"a\"}\n{\"type\":\"event\"}\n{}\n");
        said = person.says({u"--show-last"_s}, code);
        QCOMPARE(said, store.last());
    }

    void theCommandGivesANewId() {
        const Person person;
        const Reports::Store store(person.reports());
        const QString before = store.installId();
        int code = 0;
        const QByteArray said = person.says({u"--reset-id"_s}, code);
        QCOMPARE(code, 0);
        QVERIFY2(said.contains("new id"), said.constData());
        QVERIFY(store.installId() != before);
    }

    void theCommandNeverWritesOverAConfigItCantRead() {
        const Person person;
        QVERIFY(QDir().mkpath(QFileInfo(person.config).absolutePath()));
        QVERIFY(Fixtures::write(person.config, "{\"reports\": "));
        int code = 0;
        const QByteArray said = person.says({u"off"_s}, code);
        QVERIFY2(code == 1, said.constData());
        QFile file(person.config);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("{\"reports\": "));
    }

    // Over the network, to a server on this computer standing in for the address.
    void overTheNetworkAReportIsPostedToTheAddressAlone() {
        QList<HttpRequest> heard;
        int status = 200;
        HttpServer server([&heard, &status](const HttpRequest &request) {
            heard << request;
            HttpResponse answer = HttpResponse::json(status, "{}");
            if (status == 302)
                answer.headers.insert("Location", "/elsewhere");
            return answer;
        });
        const auto port = server.listen(QHostAddress::LocalHost, 0);
        QVERIFY(port.has_value());
        const auto transport = Reports::networkTransport();
        const Reports::Request request{.url = QUrl(u"http://127.0.0.1:%1/api/1/envelope/"_s.arg(*port)),
                                       .headers = {{"X-Sentry-Auth", "Sentry sentry_version=7"}},
                                       .body = "{}\n"};
        for (const int answered : {200, 302}) {
            status = answered;
            std::optional<int> told;
            transport->post(request, [&told](int said) { told = said; });
            QTRY_VERIFY(told.has_value());
            QCOMPARE(*told, answered);
        }
        QCOMPARE(heard.size(), 2); // the redirect was not followed
        QCOMPARE(heard.first().method, QByteArray("POST"));
        QCOMPARE(heard.first().path, u"/api/1/envelope/"_s);
        QCOMPARE(heard.first().header("X-Sentry-Auth"), QByteArray("Sentry sentry_version=7"));
        QCOMPARE(heard.first().body, QByteArray("{}\n"));
        QVERIFY(heard.first().header("Cookie").isEmpty());
    }
};

int main(int argc, char *argv[]) {
    // A process of the crash tests: before QTest, which catches signals itself.
    if (argc == 4 && QByteArray(argv[1]) == "--crash")
        return crashAs(QString::fromLatin1(argv[2]), QFile::decodeName(argv[3]));
    const QCoreApplication app(argc, argv);
    ReportsTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "reports_tests.moc"
