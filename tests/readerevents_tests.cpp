// What the reader's events tell a plugin beyond where the reader is (#334):
// whether the book is of a kind a plugin keeps private, and `book.closed`
// whenever an open book goes, another opened over it and Omabook quitting
// among the ways.

#include <QDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <chrono>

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
        const QTemporaryDir dir;
        const QString home = dir.filePath("home");
        const QString plugin = home + "/.config/omabook/plugins/farewell";
        QVERIFY(writePlugin(plugin,
                            "omabook.on(\"book.closed\", function (event) { omabook.after(300, function () { "
                            "omabook.files.write(\"data/closed.txt\", event.id + \" \" + event.private); }); });\n",
                            {"files"}));
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        const QString file = dir.filePath("Plain.epub");
        QVERIFY(Fixtures::epub(file, "Plain"));
        const qint64 id = library.add(file).id;
        QVERIFY(id > 0);

        QProcess omabook;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert("HOME", home);
        environment.insert("XDG_CONFIG_HOME", home + "/.config");
        environment.insert("XDG_DATA_HOME", home + "/.local/share");
        environment.insert("XDG_CACHE_HOME", home + "/.cache");
        environment.insert("XDG_STATE_HOME", home + "/.local/state");
        omabook.setProcessEnvironment(environment);
        omabook.setProcessChannelMode(QProcess::MergedChannels);
        omabook.start(OMABOOK_BINARY,
                      {"open", "--library", library.root(), "--screenshot", dir.filePath("window.png"), QString::number(id)});
        QVERIFY(omabook.waitForFinished(60000));
        QVERIFY2(omabook.exitCode() == 0, omabook.readAll().constData());

        QFile closed(plugin + "/data/closed.txt");
        QVERIFY2(closed.open(QIODevice::ReadOnly), "the plugin heard no book.closed as Omabook quit");
        QCOMPARE(QString::fromUtf8(closed.readAll()), u"%1 false"_s.arg(id));
    }
};

QTEST_MAIN(ReaderEventsTests)
#include "readerevents_tests.moc"
