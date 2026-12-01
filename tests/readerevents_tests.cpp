// What the reader's events tell a plugin beyond where the reader is (#334):
// whether the book is of a kind a plugin keeps private, and `book.closed`
// whenever an open book goes, another opened over it and Omabook quitting, a
// stop signal included (#366), among the ways.

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <chrono>
#include <csignal>
#include <tuple>

#include "ai.h"
#include "backend.h"
#include "filepicker.h"
#include "fixtures.h"
#include "library.h"
#include "privatebooks.h"
#include "reader.h"
#include "scriptplugins.h"
#include "settings.h"

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

class NoPicker : public FilePicker {
public:
    void pick(Purpose, const QString &) override {}
};

// Says each of the reader's events: its name, the book, and what it says of its privacy.
const QByteArray listener = R"js(
["book.opened", "page.turned", "book.closed", "reader.selected"].forEach(function (name) {
    omabook.on(name, function (event) {
        omabook.say([name, name === "reader.selected" ? event.book : event.id, event.private].join(" "));
    });
});
function current() { var at = omabook.reader.current(); return at && at.private; }
)js";

[[nodiscard]] bool writePlugin(const QString &folder, const QByteArray &script, const QStringList &permissions = {}) {
    const QJsonObject manifest{{"name", QDir(folder).dirName()},
                               {"version", "1.0"},
                               {"description", "A test plugin."},
                               {"script", "main.js"},
                               {"permissions", QJsonArray::fromStringList(permissions)}};
    return QDir().mkpath(folder) && Fixtures::write(folder + "/plugin.json", QJsonDocument(manifest).toJson())
           && Fixtures::write(folder + "/main.js", script);
}

// A library with a plain book and one of a private kind that the reader opens
// too, and a window's reader on it with a plugin that listens.
struct Shelf {
    QTemporaryDir dir;
    Settings settings{dir.filePath("config.json")};
    QString folder = dir.filePath("plugins");
    qint64 plain = 0;
    qint64 diary = 0;
    NoPicker picker;
    std::unique_ptr<Backend> backend;
    std::unique_ptr<Reader> reader;
    std::unique_ptr<QSignalSpy> said;

    [[nodiscard]] bool open() {
        Library library(dir.filePath("Library"));
        if (!library.open() || !writePlugin(folder + "/listener", listener))
            return false;
        const QString file = dir.filePath("Plain.epub");
        const QString pages = dir.filePath("Diary.epub");
        if (!Fixtures::epub(file, "Plain") || !Fixtures::epub(pages, "Diary"))
            return false;
        plain = library.add(file).id;
        diary = Fixtures::privateNotebook(library, dir.path(), "Diary");
        if (plain <= 0 || diary <= 0 || !library.addFormat(diary, pages))
            return false;
        settings.setLibraryPath(library.root());
        backend = std::make_unique<Backend>(
            &settings, &picker, nullptr, [](QString *) -> std::unique_ptr<AiProvider> { return nullptr; }, Backend::Catalogs{}, folder,
            "-");
        reader = std::make_unique<Reader>(backend.get(), QString());
        said = std::make_unique<QSignalSpy>(backend->scripts(), &ScriptPlugins::said);
        return true;
    }

    // What was said of the events but pages turned, which come when they do.
    [[nodiscard]] QStringList heard() const {
        QStringList list;
        for (const QList<QVariant> &call : *said)
            if (const QString words = call.first().toString(); !words.startsWith("page.turned"))
                list << words;
        return list;
    }
};

[[nodiscard]] QString line(const char *event, qint64 book, bool kept) {
    return u"%1 %2 %3"_s.arg(QLatin1StringView(event)).arg(book).arg(kept ? "true"_L1 : "false"_L1);
}

// The built window on a home of its own, with a book to open and a plugin that
// writes down when it is opened, when its closing is heard of, and, a moment
// later, which it was.
struct RealWindow {
    QTemporaryDir dir;
    QString home = dir.filePath("home");
    QString plugin = home + "/.config/omabook/plugins/farewell";
    QString library = dir.filePath("Library");
    qint64 book = 0;
    QProcess omabook;

    RealWindow() = default;
    RealWindow(const RealWindow &) = delete;
    RealWindow &operator=(const RealWindow &) = delete;

    // Not left running by a test that failed.
    ~RealWindow() {
        if (omabook.state() == QProcess::NotRunning)
            return;
        omabook.kill();
        omabook.waitForFinished();
    }

    [[nodiscard]] bool prepare() {
        // Opened is written once the event loop has been running a while.
        if (!writePlugin(plugin,
                         "omabook.on(\"book.opened\", function () { omabook.after(500, function () { "
                         "omabook.files.write(\"data/opened.txt\", \"yes\"); }); });\n"
                         "omabook.on(\"book.closed\", function (event) { omabook.files.write(\"data/closing.txt\", \"yes\"); "
                         "omabook.after(1000, function () { "
                         "omabook.files.write(\"data/closed.txt\", event.id + \" \" + event.private); }); });\n",
                         {"files"}))
            return false;
        Library books(library);
        const QString file = dir.filePath("Plain.epub");
        if (!books.open() || !Fixtures::epub(file, "Plain") || !QDir().mkpath(dir.filePath("run")))
            return false;
        book = books.add(file).id;
        return book > 0 && QFile::setPermissions(dir.filePath("run"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }

    void start(const QStringList &more = {}) {
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert("HOME", home);
        environment.insert("XDG_CONFIG_HOME", home + "/.config");
        environment.insert("XDG_DATA_HOME", home + "/.local/share");
        environment.insert("XDG_CACHE_HOME", home + "/.cache");
        environment.insert("XDG_STATE_HOME", home + "/.local/state");
        environment.insert("XDG_RUNTIME_DIR", dir.filePath("run"));
        environment.insert("QT_QPA_PLATFORM", "offscreen");
        omabook.setProcessEnvironment(environment);
        omabook.setProcessChannelMode(QProcess::MergedChannels);
        omabook.start(OMABOOK_BINARY, QStringList{"open", "--library", library} + more + QStringList{QString::number(book)});
    }

    // Never to process 0, which would be this test's own group.
    [[nodiscard]] bool send(int signal) const {
        const auto pid = static_cast<pid_t>(omabook.processId());
        return pid > 0 && ::kill(pid, signal) == 0;
    }

    [[nodiscard]] bool wrote(const char *what) const { return QFileInfo::exists(written(what)); }

    [[nodiscard]] QString read(const char *what) const {
        QFile file(written(what));
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }

    [[nodiscard]] QString written(const char *what) const { return u"%1/data/%2.txt"_s.arg(plugin, QLatin1StringView(what)); }
};

} // namespace

class ReaderEventsTests : public QObject {
    Q_OBJECT

private slots:
    void theEventsSayWhetherTheBookIsPrivate() {
        Shelf shelf;
        QVERIFY(shelf.open());
        shelf.reader->openBook(shelf.plain);
        QTRY_COMPARE(shelf.heard(), QStringList{line("book.opened", shelf.plain, false)});

        // Opened over an open one: the first is closed, then the other opened.
        shelf.said->clear();
        shelf.reader->openBook(shelf.diary);
        QTRY_COMPARE(shelf.heard(), (QStringList{line("book.closed", shelf.plain, false), line("book.opened", shelf.diary, true)}));
        QCOMPARE(shelf.backend->scripts()->call("listener", "current").toBool(), true);

        shelf.said->clear();
        shelf.reader->goToPlace(1, 0.5);
        QTRY_VERIFY(!shelf.said->isEmpty());
        QCOMPARE(shelf.said->first().first().toString(), line("page.turned", shelf.diary, true));
        shelf.said->clear();
        shelf.backend->scripts()->setSelection({{"book", shelf.diary}, {"passage", QJsonObject{{"quote", "A thought"}}}});
        QTRY_COMPARE(shelf.heard(), QStringList{line("reader.selected", shelf.diary, true)});

        // Let into a space, it is still of a private kind. What was selected goes with the book.
        QVERIFY(PrivateBooks::share(*shelf.backend->library(), shelf.diary, true));
        shelf.said->clear();
        shelf.reader->openBook(shelf.plain);
        QTRY_COMPARE(shelf.heard(), (QStringList{line("reader.selected", shelf.diary, true), line("book.closed", shelf.diary, true),
                                                 line("book.opened", shelf.plain, false)}));
        shelf.said->clear();
        shelf.reader->openBook(shelf.diary);
        QTRY_COMPARE(shelf.heard(), (QStringList{line("book.closed", shelf.plain, false), line("book.opened", shelf.diary, true)}));
        shelf.said->clear();
        shelf.reader->close();
        QTRY_COMPARE(shelf.heard(), QStringList{line("book.closed", shelf.diary, true)});
    }

    // Gone from the library, it can't be asked any more what it was.
    void aPrivateBookRemovedWhileOpenIsStillToldOfAsPrivate() {
        Shelf shelf;
        QVERIFY(shelf.open());
        shelf.reader->openBook(shelf.diary);
        QTRY_COMPARE(shelf.heard(), QStringList{line("book.opened", shelf.diary, true)});
        shelf.said->clear();
        QVERIFY(shelf.backend->library()->remove(shelf.diary));
        QVERIFY(!shelf.reader->stillThere());
        QTRY_COMPARE(shelf.heard(), QStringList{line("book.closed", shelf.diary, true)});
    }

    // Quitting waits for what a handler starts, but not for long.
    void closingToQuitWaitsForTheHandlersAndNoLonger() {
        Shelf shelf;
        QVERIFY(shelf.open());
        QVERIFY(writePlugin(shelf.folder + "/slow",
                            "omabook.on(\"book.closed\", function () { omabook.after(200, function () { omabook.say(\"sent\"); }); "
                            "omabook.after(600000, function () {}); });\n"));
        shelf.backend->scripts()->reload();
        shelf.reader->openBook(shelf.plain);
        QTRY_VERIFY(shelf.reader->isOpen());
        shelf.said->clear();
        QElapsedTimer taken;
        taken.start();
        shelf.reader->closeToQuit();
        QVERIFY(shelf.heard().contains("sent"));
        QVERIFY(taken.durationElapsed() >= 2s);
        QVERIFY(taken.durationElapsed() < 10s);
        // Nothing open: nothing to say or wait for.
        taken.restart();
        shelf.reader->closeToQuit();
        QVERIFY(taken.durationElapsed() < 1s);
        QVERIFY(!shelf.reader->isOpen());
    }

    // The window itself, quit with a book open (as --screenshot quits it).
    void quittingWithABookOpenClosesIt() {
        RealWindow window;
        QVERIFY(window.prepare());
        window.start({"--screenshot", window.dir.filePath("window.png")});
        QVERIFY(window.omabook.waitForFinished(60000));
        QVERIFY2(window.omabook.exitCode() == 0, window.omabook.readAll().constData());
        QVERIFY2(window.wrote("closed"), "the plugin heard no book.closed as Omabook quit");
        QCOMPARE(window.read("closed"), u"%1 false"_s.arg(window.book));
    }

    // Stopped by a signal, it quits the same way (#366).
    void aStopSignalClosesTheBookToo_data() {
        QTest::addColumn<int>("signal");
        QTest::newRow("SIGTERM") << SIGTERM;
        QTest::newRow("SIGINT") << SIGINT;
        QTest::newRow("SIGHUP") << SIGHUP;
    }

    void aStopSignalClosesTheBookToo() {
        QFETCH(const int, signal);
        RealWindow window;
        QVERIFY(window.prepare());
        window.start();
        QTRY_VERIFY_WITH_TIMEOUT(window.wrote("opened"), 60s);
        QVERIFY(window.send(signal));
        QVERIFY(window.omabook.waitForFinished(60000));
        QCOMPARE(window.omabook.exitStatus(), QProcess::NormalExit);
        QCOMPARE(window.omabook.exitCode(), 0);
        QVERIFY2(window.wrote("closed"), "the plugin heard no book.closed as Omabook was stopped");
        QCOMPARE(window.read("closed"), u"%1 false"_s.arg(window.book));
    }

    // A session ending may send more than one: the plugins are still waited for.
    void anotherStopSignalDoesNotCutTheClosingShort() {
        RealWindow window;
        QVERIFY(window.prepare());
        window.start();
        QTRY_VERIFY_WITH_TIMEOUT(window.wrote("opened"), 60s);
        QVERIFY(window.send(SIGTERM));
        QTRY_VERIFY_WITH_TIMEOUT(window.wrote("closing"), 30s);
        QVERIFY(window.send(SIGHUP));
        QVERIFY(window.omabook.waitForFinished(60000));
        QCOMPARE(window.omabook.exitStatus(), QProcess::NormalExit);
        QVERIFY(window.wrote("closed"));
    }

    // A window that hangs on its way out can still be stopped.
    void theSameStopSignalAgainEndsItAtOnce() {
        RealWindow window;
        QVERIFY(window.prepare());
        window.start();
        QTRY_VERIFY_WITH_TIMEOUT(window.wrote("opened"), 60s);
        QVERIFY(window.send(SIGTERM));
        QTRY_VERIFY_WITH_TIMEOUT(window.wrote("closing"), 30s);
        QVERIFY(window.send(SIGTERM));
        QVERIFY(window.omabook.waitForFinished(60000));
        QCOMPARE(window.omabook.exitStatus(), QProcess::CrashExit);
        QVERIFY(!window.wrote("closed"));
    }

    // As nohup starts it.
    void aStopSignalIgnoredAtTheStartStaysIgnored() {
        RealWindow window;
        QVERIFY(window.prepare());
        window.omabook.setChildProcessModifier([] { std::ignore = std::signal(SIGHUP, SIG_IGN); });
        window.start();
        QTRY_VERIFY_WITH_TIMEOUT(window.wrote("opened"), 60s);
        QVERIFY(window.send(SIGHUP));
        QVERIFY(!window.omabook.waitForFinished(1000));
        QVERIFY(!window.wrote("closing"));
        QVERIFY(window.send(SIGTERM));
        QVERIFY(window.omabook.waitForFinished(60000));
        QVERIFY(window.wrote("closed"));
    }
};

QTEST_MAIN(ReaderEventsTests)
#include "readerevents_tests.moc"
