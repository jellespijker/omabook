#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
#include <algorithm>

#include "assistant.h"
#include "backend.h"
#include "bookops.h"
#include "fixtures.h"
#include "graph.h"
#include "graphbuilder.h"
#include "graphcontext.h"
#include "graphlinks.h"
#include "library.h"
#include "reader.h"
#include "readingmarks.h"
#include "settings.h"

// Nothing the knowledge graph learned past the reader's place in a book goes
// to a model, by whatever way it is asked (#332): here what the first book of
// a series says further on than its reader got, as the second is read.
namespace {

// The second book names the people of the first, and says nothing of them.
QByteArray sequel() {
    const QByteArray sea = QByteArray("The gulls wheeled over the grey water and the lamp turned through the night. ").repeated(30);
    return "Chapter One\n\n"
           "Mara Venn thought of Corin Ash, of Old Tobin, of the Tidewardens and the drowned bell at Saltmere.\n\n"
           + sea + "\n\nChapter Two\n\n" + sea + "\n";
}

QByteArray first() {
    const QByteArray sea = QByteArray("The harbour lay still under a low sky, and nobody spoke of the winter. ").repeated(30);
    return "Chapter One\n\nMara Venn kept the lighthouse.\n\n" + sea + "\n\nChapter Two\n\n" + sea + "\n";
}

// What a model found in the first chapter of the first book: what its reader knows.
const char *const early = R"json({"nodes": [
  {"kind": "character", "name": "Mara Venn", "summary": "EARLYMARA keeps the lighthouse.", "section": 0},
  {"kind": "character", "name": "Old Tobin", "summary": "EARLYTOBIN taught her.", "section": 0},
  {"kind": "theme", "name": "Inheritance", "summary": "EARLYTHEME a craft handed on.", "section": 0}
],
"edges": [{"from": "Old Tobin", "to": "Mara Venn", "relation": "mentor of", "section": 0}]})json";

// And in the second, which its reader has not reached.
const char *const late = R"json({"nodes": [
  {"kind": "character", "name": "Mara Venn", "aliases": ["LATEALIAS"], "summary": "LATEMARA hides the bell.", "section": 1},
  {"kind": "character", "name": "Corin Ash", "summary": "LATECORIN is Old Tobin's son.", "section": 1},
  {"kind": "group", "name": "Tidewardens", "summary": "LATEGROUP came in winter.", "section": 1},
  {"kind": "item", "name": "The drowned bell", "summary": "LATEBELL lies under the harbour.", "section": 1},
  {"kind": "theme", "name": "LATETHEME betrayal", "summary": "Trust broken.", "section": 1}
],
"edges": [{"from": "Corin Ash", "to": "Old Tobin", "relation": "LATERELATION", "note": "LATENOTE", "section": 1}]})json";

// What the second book says of them: names, and nothing new about the first's.
const char *const again = R"json({"nodes": [
  {"kind": "character", "name": "Mara Venn", "section": 0},
  {"kind": "character", "name": "Old Tobin", "section": 0},
  {"kind": "character", "name": "Corin Ash", "section": 0},
  {"kind": "theme", "name": "Memory", "summary": "What is thought of.", "section": 0}
], "edges": []})json";

// Two books of a series: the first built whole and read to its first chapter,
// the second begun, with these things of the first met in it again.
struct Series {
    qint64 one = 0, two = 0;

    Series(Library &library, const QString &folder) {
        one = add(library, folder + "/One of Saltmere.txt", first(), 1);
        two = add(library, folder + "/Two of Saltmere.txt", sequel(), 2);
        const auto document = BookOps::open(&library, QString::number(one), nullptr);
        const GraphPlace start{one, 0, 1.0};
        GraphBuild::apply(library, one, GraphBuild::passages(*document, std::nullopt, start), early);
        GraphBuild::apply(library, one, GraphBuild::passages(*document, start, {one, 1, 1.0}), late);
        GraphBuild::setBuiltTo(library, one, {one, 1, 1.0});
        library.setProgress(one, {.place = {.section = 0, .fraction = 1.0}, .percent = 50, .updated = 0});
    }

    static qint64 add(Library &library, const QString &file, const QByteArray &text, double index) {
        Fixtures::write(file, text);
        const qint64 id = library.add(file).id;
        BookMeta meta = library.book(id)->meta;
        meta.series = "Saltmere";
        meta.seriesIndex = index;
        library.setMeta(id, meta);
        return id;
    }

    // The second book's own graph, with a thread to a thing of the first met past the place there.
    void meetAgain(Library &library) const {
        const auto document = BookOps::open(&library, QString::number(two), nullptr);
        GraphBuild::apply(library, two, GraphBuild::passages(*document, std::nullopt, {two, 0, 1.0}), again);
        Graph graph(library);
        graph.link(graph.named({}, "theme", "Memory"), graph.named({}, "item", "The drowned bell"), GraphEdge::acrossMark() + "echoes",
                   "LATEACROSS", GraphPlace{two, 0, 0.5});
        GraphBuild::setBuiltTo(library, two, {two, 0, 1.0});
        library.setProgress(two, {.place = {.section = 0, .fraction = 1.0}, .percent = 50, .updated = 0});
    }
};

// What of the first book's later chapter these words give away.
QString leaked(const QString &sent) {
    QStringList found;
    for (const char *mark : {"LATEALIAS", "LATEMARA", "LATECORIN", "LATEGROUP", "LATEBELL", "LATETHEME", "LATERELATION", "LATENOTE",
                             "LATEACROSS", "Tidewardens (", "The drowned bell ("})
        if (sent.contains(QString::fromLatin1(mark), Qt::CaseInsensitive))
            found << QString::fromLatin1(mark);
    return found.join(", ");
}

QString sentIn(const AiRequest &request) {
    QString text = request.system;
    for (const AiMessage &message : request.messages)
        text += "\n" + message.text;
    return text;
}

struct Shelf {
    QTemporaryDir dir;
    Library library{dir.filePath("Library")};
    Series series{[this]() -> Library & {
                      library.open();
                      return library;
                  }(),
                  dir.path()};

    // The request a build of the second book's first chapter sends.
    QString build() {
        const auto document = BookOps::open(&library, QString::number(series.two), nullptr);
        return sentIn(GraphBuild::request(library, series.two, GraphBuild::passages(*document, std::nullopt, {series.two, 0, 1.0})));
    }
};

class FakeAi : public AiProvider {
public:
    explicit FakeAi(QStringList *sent) : m_sent(sent) {}
    QString name() const override { return "Testbot"; }
    void ask(const AiRequest &request) override {
        *m_sent << sentIn(request);
        QTimer::singleShot(0, this, [this] {
            emit delta("{\"nodes\": [], \"edges\": []}");
            emit finished();
        });
    }
    void cancel() override {}

private:
    QStringList *m_sent;
};

class NoPicker : public FilePicker {
public:
    void pick(Purpose, const QString &) override {}
};

// The reader and its companion, without the window's views.
struct Desk {
    QTemporaryDir dir;
    NoPicker picker;
    QStringList sent;
    std::optional<Settings> settings;
    std::optional<Backend> backend;
    std::optional<Reader> reader;
    std::optional<Assistant> assistant;
    std::optional<Series> series;

    Desk() {
        qputenv("XDG_CACHE_HOME", dir.filePath("cache").toUtf8());
        settings.emplace(dir.filePath("config.json"));
        settings->setLibraryPath(dir.filePath("Library"));
        auto makeAi = [this](QString *) -> std::unique_ptr<AiProvider> { return std::make_unique<FakeAi>(&sent); };
        backend.emplace(
            &*settings, &picker, nullptr, makeAi, [](QObject *) { return QList<MetadataSource *>(); }, dir.filePath("plugins"), "-");
        reader.emplace(&*backend, QString());
        assistant.emplace(&*reader, makeAi);
        assistant->setGraphMode([] { return QString("ask"); });
        assistant->setGraphWait(0);
        series.emplace(*backend->library(), dir.path());
        backend->reload();
    }

    bool open() {
        reader->openBook(series->two);
        return QTest::qWaitFor([this] { return reader->isOpen(); });
    }
    bool answered() {
        return QTest::qWaitFor([this] { return !assistant->busy() && !assistant->graphBusy(); });
    }
};

// A machine of the test's own for the real binary, its model a stand-in
// program that keeps every prompt. Nothing of the user's is read or written.
struct Machine {
    QTemporaryDir dir;
    QString library{dir.filePath("Library")};

    Machine() {
        QDir().mkpath(dir.filePath("home/.config/omabook"));
        const QString model = dir.filePath("model");
        Fixtures::write(model, "#!/bin/bash\ncat >> '" + dir.filePath("prompts").toUtf8() + "'\necho '{\"nodes\": [], \"edges\": []}'\n");
        QFile::setPermissions(model, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        Fixtures::write(dir.filePath("home/.config/omabook/config.json"),
                        QJsonDocument(QJsonObject{{"ai_provider", "command"}, {"ai_command", model}}).toJson());
    }

    // What the model was sent by `omabook <arguments>`, or why it failed.
    QString sentBy(QStringList arguments) const {
        QFile::remove(dir.filePath("prompts"));
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert("HOME", dir.filePath("home"));
        environment.insert("XDG_CONFIG_HOME", dir.filePath("home/.config"));
        environment.insert("XDG_CACHE_HOME", dir.filePath("home/.cache"));
        environment.insert("QT_QPA_PLATFORM", "offscreen");
        for (const char *unset : {"DISPLAY", "WAYLAND_DISPLAY", "ANTHROPIC_API_KEY"})
            environment.remove(unset);
        QProcess process;
        process.setProcessEnvironment(environment);
        process.start(OMABOOK_BINARY, arguments << "--library" << library);
        process.closeWriteChannel();
        if (!process.waitForFinished(60000) || process.exitCode() != 0)
            return "FAILED " + QString::fromUtf8(process.readAllStandardError());
        QFile file(dir.filePath("prompts"));
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }
};

} // namespace

class GraphPlaceTests : public QObject {
    Q_OBJECT

private slots:
    void aBuildSendsNothingPastThePlaceInAnEarlierBook() {
        Shelf shelf;
        const QString sent = shelf.build();
        QCOMPARE(leaked(sent), QString());
        // What was read of it still goes.
        QVERIFY(sent.contains("EARLYMARA"));
        QVERIFY(sent.contains("EARLYTOBIN"));
    }

    void aBookReadFurtherSendsMore() {
        Shelf shelf;
        QVERIFY(shelf.library.setReading(shelf.series.one, "read", 100, {}));
        const QString sent = shelf.build();
        QVERIFY(sent.contains("LATEMARA"));
        QVERIFY(sent.contains("LATECORIN"));
    }

    void anEarlierBookNotBegunSendsNothing() {
        Shelf shelf;
        // As if never opened: the first book's graph built whole on request.
        const qint64 unread = Series::add(shelf.library, shelf.dir.filePath("Zero.txt"), first() + "Zero.\n", 0.5);
        const auto document = BookOps::open(&shelf.library, QString::number(unread), nullptr);
        GraphBuild::apply(shelf.library, unread, GraphBuild::passages(*document, std::nullopt, {unread, 1, 1.0}),
                          R"json({"nodes": [{"kind": "character", "name": "UNREADNAME", "summary": "Unread.", "section": 0}]})json");
        QVERIFY(!shelf.build().contains("UNREADNAME"));
    }

    // As `graph build --all` and the hub build a book: whole, then connected.
    void aWholeBuildAndItsConnectionsKeepToThePlaces() {
        Shelf shelf;
        const auto document = BookOps::open(&shelf.library, QString::number(shelf.series.two), nullptr);
        QStringList sent;
        const GraphBuild::Asker ask = [&sent](const AiRequest &request, QString *answer, QString *) {
            sent << sentIn(request);
            *answer = again;
            return true;
        };
        QVERIFY(GraphBuild::build(shelf.library, *document, shelf.series.two, {shelf.series.two, 1, 1.0}, ask).complete);
        QVERIFY(GraphLinks::connect(shelf.library, shelf.series.two, ask).asked);
        QVERIFY(sent.size() >= 2);
        QCOMPARE(leaked(sent.join('\n')), QString());
    }

    void connectingSaysNothingPastAPlace() {
        Shelf shelf;
        shelf.series.meetAgain(shelf.library);
        const GraphLinks::Offer offer = GraphLinks::offer(shelf.library, shelf.series.two, {shelf.series.two, 0, 1.0});
        QVERIFY(!offer.empty());
        const QString sent = sentIn(GraphLinks::request(shelf.library, shelf.series.two, offer));
        QCOMPARE(leaked(sent), QString());
        QVERIFY(sent.contains("Corin Ash"));
    }

    void theCompanionSaysNothingPastAPlace() {
        Shelf shelf;
        shelf.series.meetAgain(shelf.library);
        const qint64 two = shelf.series.two;
        const Graph graph = Graph::ofReader(shelf.library, two);
        const GraphPlace here{two, 0, 1.0};
        const QString question =
            GraphContext::forQuestion(graph, two, here, "Who are Mara Venn, Corin Ash and Old Tobin, and what is Memory?");
        QCOMPARE(leaked(question), QString());
        QVERIFY(question.contains("EARLYMARA"));
        QVERIFY(question.contains("mentor of"));
        const QString cast = GraphContext::digest(graph, two, here, {"character", "theme"});
        QCOMPARE(leaked(cast), QString());
        QVERIFY(cast.contains("EARLYTOBIN"));
    }

    void theLibrarysPictureSaysNothingPastAPlace() {
        Shelf shelf;
        shelf.series.meetAgain(shelf.library);
        const QString picture =
            GraphContext::picture(Graph::ofLibrary(shelf.library), "What of Mara, Corin, the Tidewardens, betrayal and the drowned bell?");
        QCOMPARE(leaked(picture), QString());
        QVERIFY(picture.contains("EARLYMARA"));
        QVERIFY(picture.contains("Inheritance"));
    }

    void theWindowSendsNothingPastAPlace() {
        Desk desk;
        QVERIFY(desk.open());
        desk.reader->setSection(1);
        desk.assistant->growGraph();
        QVERIFY(QTest::qWaitFor([&] { return !desk.sent.isEmpty(); }));
        QVERIFY(desk.answered());
        QCOMPARE(leaked(desk.sent.join('\n')), QString());
        QVERIFY(desk.sent.first().contains("EARLYMARA"));
    }

    void theWindowsCompanionSendsNothingPastAPlace() {
        Desk desk;
        desk.series->meetAgain(*desk.backend->library());
        QVERIFY(desk.open());
        desk.reader->goToPlace(0, 1.0);
        desk.assistant->ask("Who are Mara Venn and Corin Ash?");
        QVERIFY(desk.answered());
        desk.assistant->whoIsWho();
        QVERIFY(QTest::qWaitFor([&] { return desk.sent.size() >= 2; }));
        QVERIFY(desk.answered());
        const qint64 corin = Graph(*desk.backend->library()).named({}, "character", "Corin Ash");
        const qsizetype before = desk.sent.size();
        desk.assistant->suggestMore("key", corin, "Corin Ash", "Mara Venn thought of Corin Ash.");
        QVERIFY(QTest::qWaitFor([&] { return desk.sent.size() > before && !desk.assistant->suggesting(); }));
        QCOMPARE(leaked(desk.sent.join('\n')), QString());
    }

    void theCommandLineSendsNothingPastAPlace() {
        const Machine machine;
        qint64 two = 0;
        {
            Library library(machine.library);
            QVERIFY(library.open());
            const Series series(library, machine.dir.path());
            two = series.two;
        }
        const QString book = QString::number(two);
        const QString built = machine.sentBy({"graph", "build", book, "--upto", "0"});
        QCOMPARE(leaked(built), QString());
        QVERIFY2(built.contains("EARLYMARA"), qPrintable(built));
        QCOMPARE(leaked(machine.sentBy({"graph", "build", book, "--all", "--again"})), QString());
    }

    void theCommandLinesQuestionsSendNothingPastAPlace() {
        const Machine machine;
        qint64 two = 0;
        {
            Library library(machine.library);
            QVERIFY(library.open());
            const Series series(library, machine.dir.path());
            series.meetAgain(library);
            two = series.two;
        }
        const QString book = QString::number(two);
        const QString asked = machine.sentBy({"ask", book, "Who are Mara Venn and Corin Ash?", "--upto", "0"});
        QCOMPARE(leaked(asked), QString());
        QVERIFY2(asked.contains("EARLYMARA"), qPrintable(asked));
        const QString all = machine.sentBy({"ask", "all", "What of Mara, Corin and the drowned bell?"});
        QCOMPARE(leaked(all), QString());
        QVERIFY2(all.contains("EARLYMARA"), qPrintable(all));
        const QString connected = machine.sentBy({"graph", "connect", book, "--again"});
        QCOMPARE(leaked(connected), QString());
        QVERIFY2(connected.contains("Corin Ash"), qPrintable(connected));
    }
};

QTEST_MAIN(GraphPlaceTests)
#include "graphplace_tests.moc"
