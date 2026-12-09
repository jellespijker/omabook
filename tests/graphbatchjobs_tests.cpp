#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>
#include <algorithm>
#include <mutex>

#include "aiprivacy.h"
#include "fixtures.h"
#include "graph.h"
#include "graphbatch.h"
#include "graphbuilder.h"
#include "library.h"
#include "settings.h"

// Building the graph of several books at once (#432): as many as asked, each
// on a library of its own, with the totals, the progress and stopping as when
// they are built in turn.
namespace {

// A short book: one chapter, told apart from the others by its title.
QByteArray story(const QString &title) {
    return "Chapter One\n\nMara Venn kept the lighthouse at Saltmere. " + title.toUtf8() + ".\n\n"
           + QByteArray("The gulls wheeled over the grey water and the lamp turned through the night. ").repeated(30) + "\n";
}

const char *const answer = R"json({"nodes": [
  {"kind": "character", "name": "Mara Venn", "summary": "Keeper of the lighthouse at Saltmere.", "section": 0},
  {"kind": "place", "name": "Saltmere", "summary": "A harbour town with a lighthouse.", "section": 0}
], "edges": [{"from": "Mara Venn", "to": "Saltmere", "relation": "lives in", "section": 0}]})json";

struct Shelf {
    QTemporaryDir dir;
    Library library{dir.filePath("Library")};
    QList<qint64> books;

    explicit Shelf(int count) {
        library.open();
        for (int index = 0; index < count; ++index) {
            const QString title = QString("Book %1").arg(index + 1);
            const QString file = dir.filePath(title + ".txt");
            Fixtures::write(file, story(title));
            books << library.add(file).id;
            // Read, so each book is then compared with the others, as a shelf read before is.
            library.setReading(books.last(), "read", 0, {});
        }
    }
};

// A model that takes a moment to answer, as a real one does, and keeps how
// many questions it was asked at once; it may be asked from any thread.
struct Slow {
    std::mutex lock;
    int asking = 0, most = 0, asked = 0;

    GraphBuild::Asker asker() {
        return [this](const AiRequest &request, QString *reply, QString *) {
            {
                const std::scoped_lock held(lock);
                ++asked;
                most = std::max(most, ++asking);
            }
            QThread::msleep(60);
            const std::scoped_lock held(lock);
            --asking;
            // A book compared with the others is answered with no connections.
            *reply = request.system.contains("connections") ? QString(R"({"links": [], "topics": []})") : QString(answer);
            return true;
        };
    }
};

// `omabook` itself, with a home of its own and a stand-in model that answers
// every question with the same graph.
struct Machine {
    QTemporaryDir dir;

    Machine() {
        QDir().mkpath(dir.filePath("home/.config/omabook"));
        const QString model = dir.filePath("model");
        Fixtures::write(dir.filePath("answer"), answer);
        Fixtures::write(model, "#!/bin/bash\ncat > /dev/null\ncat '" + dir.filePath("answer").toUtf8() + "'\n");
        QFile::setPermissions(model, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        Fixtures::write(dir.filePath("home/.config/omabook/config.json"),
                        QJsonDocument(QJsonObject{{"ai_provider", "command"}, {"ai_command", model}}).toJson());
    }
    struct Ran {
        int code = -1;
        QJsonObject json;
    };
    Ran omabook(QStringList arguments) const {
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert("HOME", dir.filePath("home"));
        environment.insert("XDG_CONFIG_HOME", dir.filePath("home/.config"));
        environment.insert("XDG_CACHE_HOME", dir.filePath("home/.cache"));
        environment.insert("QT_QPA_PLATFORM", "offscreen");
        for (const char *unset : {"DISPLAY", "WAYLAND_DISPLAY", "ANTHROPIC_API_KEY"})
            environment.remove(unset);
        QProcess process;
        process.setProcessEnvironment(environment);
        process.start(OMABOOK_BINARY, arguments << "--library" << dir.filePath("Library") << "--create");
        process.closeWriteChannel();
        Ran ran;
        if (process.waitForFinished(120000)) {
            ran.code = process.exitCode();
            ran.json = QJsonDocument::fromJson(process.readAllStandardOutput()).object();
        }
        return ran;
    }
};

// A settings file of its own, as an older Omabook left it.
QString settingsFile(QTemporaryDir &dir, const QJsonObject &values) {
    const QString path = dir.filePath(QString::number(qHash(QJsonDocument(values).toJson())) + ".json");
    Fixtures::write(path, QJsonDocument(values).toJson());
    return path;
}

} // namespace

class GraphBatchJobsTests : public QObject {
    Q_OBJECT

private slots:
    // Three at once: the model is asked more than one question at a time, but
    // never more than three, and every book's graph is built, as far as when
    // built in turn.
    void severalBooksAreBuiltAtOnce() {
        Shelf shelf(5);
        GraphBatch::Choice choice{.books = shelf.books, .whole = true, .again = false, .describes = false};
        choice.jobs = 3;
        const int requests = GraphBatch::plan(shelf.library, choice).requests;
        Slow model;
        QList<int> heard;
        const GraphBatch::Done done =
            GraphBatch::run(shelf.library, choice, model.asker(), {}, [&](int, int total, const QString &, const GraphBatch::Done &soFar) {
                QCOMPARE(total, 5);
                heard << soFar.books;
            });
        QCOMPARE(done.books, 5);
        QVERIFY(!done.stopped);
        QVERIFY2(done.problems.isEmpty(), qPrintable(done.problems.join("; ")));
        QCOMPARE(done.requests, model.asked);
        // As planned, give or take the first book: built beside the others, it
        // may have them to be compared with by the time it is done.
        QVERIFY2(done.requests >= requests && done.requests <= requests + 1,
                 qPrintable(QString("%1 of %2").arg(done.requests).arg(requests)));
        QVERIFY2(model.most > 1, qPrintable(QString("at most %1 at once").arg(model.most)));
        QVERIFY(model.most <= 3);
        for (const qint64 book : std::as_const(shelf.books)) {
            QVERIFY(!Graph(shelf.library).ofBook(book).nodes.isEmpty());
            QVERIFY(GraphBuild::builtTo(shelf.library, book).has_value());
        }
        // What is said goes only forward, and its last word is the whole.
        QVERIFY(std::ranges::is_sorted(heard));
        QCOMPARE(heard.last(), 5);
    }

    // One at a time, as before: never two questions at once.
    void oneAtATimeAsksOneQuestionAtATime() {
        Shelf shelf(3);
        GraphBatch::Choice choice{.books = shelf.books, .whole = true, .again = false, .describes = false};
        choice.jobs = 1;
        Slow model;
        const GraphBatch::Done done = GraphBatch::run(shelf.library, choice, model.asker());
        QCOMPARE(done.books, 3);
        QCOMPARE(model.most, 1);
    }

    // Stopped, every book under way ends before its next question, and no
    // book is begun after.
    void stoppingStopsEveryBookUnderWay() {
        Shelf shelf(6);
        GraphBatch::Choice choice{.books = shelf.books, .whole = true, .again = false, .describes = false};
        choice.jobs = 3;
        const int planned = GraphBatch::plan(shelf.library, choice).requests;
        Slow model;
        std::atomic_int answered = 0;
        const auto stop = [&answered] { return answered.load() >= 2; };
        const GraphBatch::Done done =
            GraphBatch::run(shelf.library, choice, model.asker(), stop,
                            [&](int, int, const QString &, const GraphBatch::Done &soFar) { answered = soFar.requests; });
        QVERIFY(done.stopped);
        QVERIFY2(model.asked < planned, qPrintable(QString("%1 of %2 asked").arg(model.asked).arg(planned)));
        QVERIFY2(done.books < 6, qPrintable(QString("%1 books").arg(done.books)));
        for (const QString &problem : std::as_const(done.problems))
            QVERIFY2(!problem.endsWith("Stopped."), qPrintable(problem));
    }

    // How many at once: what the person set; when they left it to Omabook, a
    // few for a hosted model and one for a model on their own computer, which
    // answers one question at a time anyway. A number asked for one run wins.
    void howManyAtOnceFollowsTheSettingAndTheModel() {
        QTemporaryDir dir;
        Settings hosted(settingsFile(dir, {{"ai_provider", "anthropic"}}));
        AiPrivacy::carryOver(hosted);
        QCOMPARE(hosted.graphJobs(), 0); // left to Omabook
        QCOMPARE(GraphBatch::jobs(hosted), GraphBatch::hostedJobs);
        const QJsonObject ollama{{"ai_provider", "openai"}, {"ai_endpoint", QJsonObject{{"preset", "ollama"}}}};
        Settings local(settingsFile(dir, ollama));
        AiPrivacy::carryOver(local);
        QCOMPARE(GraphBatch::jobs(local), 1);

        local.setGraphJobs(4);
        QCOMPARE(local.graphJobs(), 4);
        QCOMPARE(GraphBatch::jobs(local), 4);
        QCOMPARE(GraphBatch::jobs(local, 2), 2);
        // Never fewer than one, nor more than the most there may be.
        local.setGraphJobs(99);
        QCOMPARE(local.graphJobs(), GraphBatch::mostJobs);
        QCOMPARE(GraphBatch::jobs(local, 0), 1);
        local.setGraphJobs(0);
        QCOMPARE(GraphBatch::jobs(local), 1);
    }

    // On the command line: `graph jobs` says how many and why, sets it, and
    // refuses what it can't be; `graph build` of several books takes them
    // that many at once, or as many as `--jobs` says for one run.
    void theCommandLineSaysAndSetsHowMany() {
        const Machine machine;
        Machine::Ran ran = machine.omabook({"graph", "jobs", "--json"});
        QCOMPARE(ran.code, 0);
        QCOMPARE(ran.json.value("setting").toString(), QString("auto"));
        QVERIFY(ran.json.value("hosted").toBool()); // a command is someone else's computer, for all that is known
        QCOMPARE(ran.json.value("jobs").toInt(), GraphBatch::hostedJobs);
        ran = machine.omabook({"graph", "jobs", "2", "--json"});
        QCOMPARE(ran.code, 0);
        QCOMPARE(ran.json.value("jobs").toInt(), 2);
        QCOMPARE(ran.json.value("setting").toInt(), 2);
        QCOMPARE(machine.omabook({"graph", "jobs", "9"}).code, 1);
        QCOMPARE(machine.omabook({"graph", "jobs", "some"}).code, 1);
        QCOMPARE(machine.omabook({"graph", "jobs", "--json"}).json.value("jobs").toInt(), 2);

        for (const QString &title : QStringList{"Book 1", "Book 2", "Book 3"}) {
            const QString file = machine.dir.filePath(title + ".txt");
            Fixtures::write(file, story(title));
            QCOMPARE(machine.omabook({"add", file}).code, 0);
        }
        ran = machine.omabook({"graph", "build", "--query", "Book", "--all", "--jobs", "3", "--json"});
        QCOMPARE(ran.code, 0);
        QCOMPARE(ran.json.value("books").toInt(), 3);
        QCOMPARE(ran.json.value("jobs").toInt(), 3);
        QVERIFY(ran.json.value("nodes").toInt() > 0);
        QCOMPARE(machine.omabook({"graph", "build", "--read", "--jobs", "0"}).code, 1);
    }
};

QTEST_GUILESS_MAIN(GraphBatchJobsTests)
#include "graphbatchjobs_tests.moc"
