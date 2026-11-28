// Style profiles (#176, ADR 0016): how a book is written, measured from its
// words with no AI, described by a model in set words, kept in the graph at
// the moment each was revealed, and never told past the reader's place; on
// the other computer after a sync, on the command line and to a plugin.

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>
#include <algorithm>
#include <ranges>

#include "fixtures.h"
#include "graph.h"
#include "library.h"
#include "publishedspace.h"
#include "remote.h"
#include "scriptplugin.h"
#include "scriptplugins.h"
#include "spacereplay.h"
#include "styledescribe.h"
#include "styleprofile.h"
#include "sync.h"

using namespace Qt::StringLiterals;

namespace {

// A chapter of `paragraphs` paragraphs that each say the same of someone.
QString body(const QString &who, int paragraphs) {
    QString text;
    for (int i = 0; i < paragraphs; ++i)
        text += u"<p>%1 walked along the quay and she looked at the water. “We should go,” %1 said. "
                "She knew the tide was turning, and it was.</p>"_s.arg(who);
    return text;
}

// Three chapters, told of three people.
bool writeBook(const QString &path, const QString &title = u"The Quay"_s) {
    return Fixtures::chapteredEpub(
        path, title, {{u"One"_s, body(u"Mira"_s, 8)}, {u"Two"_s, body(u"Oren"_s, 8)}, {u"Three"_s, body(u"Tidewarden"_s, 8)}});
}

bool readTo(Library &library, qint64 book, int section) {
    return library.setProgress(
        book, {.place = {.section = section, .fraction = 0.0}, .percent = 33.0 * section, .updated = QDateTime::currentSecsSinceEpoch()});
}

// A model that says the same of every chapter it is sent, with words of its
// own and a name among them, and one of a chapter it wasn't sent.
StyleDescribe::Asker model(QList<AiRequest> &asked, int tension = 3) {
    return [&asked, tension](const AiRequest &request) -> std::expected<QString, Failure> {
        asked << request;
        QJsonArray chapters;
        static const QRegularExpression number(u"<chapter number=\"(\\d+)\">"_s);
        for (auto found = number.globalMatch(request.messages.first().text); found.hasNext();) {
            const int section = found.next().captured(1).toInt();
            chapters << QJsonObject{{"section", section},
                                    {"tension", tension + section},
                                    {"pace", "brisk"},
                                    {"turn", section == 2 ? "climax" : "none"},
                                    {"tone", QJsonArray{"warm", "Mira"}},
                                    {"voice", QJsonArray{"plain"}},
                                    {"tropes", QJsonArray{"quest", "the drowned crown of Mira"}}};
        }
        chapters << QJsonObject{{"section", 99}, {"tension", 10}};
        return u"Here it is:\n"_s + QString::fromUtf8(QJsonDocument(QJsonObject{{"chapters", chapters}}).toJson());
    };
}

QList<int> sections(const QJsonObject &profile) {
    QList<int> found;
    for (const QJsonValue &chapter : profile.value("described"_L1)["chapters"_L1].toArray())
        found << chapter["section"_L1].toInt();
    return found;
}

QJsonObject profileOf(const Library &library, qint64 book) {
    return StyleProfile::toJson(StyleProfile::of(Graph::ofReader(library, book), book));
}

StyleMeasure::Counts measure(const QString &text, const QString &language = u"en"_s) {
    StyleMeasure::Measurer measurer(language, false);
    measurer.section(text);
    return measurer.take();
}

} // namespace

class StyleTests : public QObject {
    Q_OBJECT

private slots:
    void aTextIsMeasuredToKnownNumbers() {
        const StyleMeasure::Counts counts = measure(u"I walked to the harbour. I saw the lanterns.\n"
                                                    "“Come here,” she said. “Quickly.”\n"
                                                    "The night was long and dark.\n"
                                                    "She knew he had gone."_s);
        QCOMPARE(counts.words, qint64{25});
        QCOMPARE(counts.sentences, qint64{6});
        QCOMPARE(counts.longWords, qint64{3}); // harbour, lanterns, Quickly
        QCOMPARE(counts.dialogueWords, qint64{3});
        QCOMPARE(counts.paragraphs, qint64{4});
        QCOMPARE(counts.sceneWords, qint64{5});
        const QJsonObject measures = StyleMeasure::metrics(counts, u"en"_s);
        const QJsonObject sentence = measures.value("sentence_length"_L1).toObject();
        QCOMPARE(sentence.value("mean"_L1).toDouble(), 4.2);
        QCOMPARE(sentence.value("median"_L1).toInt(), 4);
        QCOMPARE(sentence.value("p90"_L1).toInt(), 6);
        QCOMPARE(sentence.value("histogram"_L1).toArray().at(0)["count"_L1].toInt(), 5);
        QCOMPARE(sentence.value("histogram"_L1).toArray().at(1)["count"_L1].toInt(), 1);
        QCOMPARE(measures.value("dialogue_share"_L1).toDouble(), 0.12);
        QCOMPARE(measures.value("scene_share"_L1).toDouble(), 0.2);
        QCOMPARE(measures.value("paragraph_length"_L1)["mean"_L1].toDouble(), 6.3);
        QCOMPARE(measures.value("reading_level"_L1)["lix"_L1].toDouble(), 16.2);
        QCOMPARE(measures.value("reading_level"_L1)["band"_L1].toString(), u"very-easy"_s);
        QCOMPARE(measures.value("point_of_view"_L1).toString(), u"first"_s);
        QCOMPARE(measures.value("tense"_L1).toString(), u"past"_s);
        QCOMPARE(measures.value("chapter_words"_L1).toArray(), QJsonArray{25});
        QVERIFY(!measures.contains("vocabulary"_L1)); // under a window of words
    }

    void thePointOfViewTheTenseAndTheVarietyAreTold() {
        QString close, told;
        for (int i = 0; i < 10; ++i) {
            close += u"He walks on and he thinks of her. She is there, he knows it.\n"_s;
            told += u"He walked on to the town. She was at the mill with her brother.\n"_s;
        }
        QJsonObject measures = StyleMeasure::metrics(measure(close), u"en"_s);
        QCOMPARE(measures.value("point_of_view"_L1).toString(), u"third-close"_s);
        QCOMPARE(measures.value("tense"_L1).toString(), u"present"_s);
        QCOMPARE(StyleMeasure::metrics(measure(told), u"en"_s).value("point_of_view"_L1).toString(), u"third-distant"_s);
        // Ten different words, over and over: ten in every window of a hundred.
        const StyleMeasure::Counts repeated = measure(QString(u"one two three four five six seven eight nine ten. "_s).repeated(30));
        QCOMPARE(repeated.windows, qint64{3});
        QCOMPARE(StyleMeasure::metrics(repeated, u"en"_s).value("vocabulary"_L1)["variety"_L1].toDouble(), 0.1);
        // A language without word lists has no point of view, tense or level.
        measures = StyleMeasure::metrics(measure(close, {}), {});
        QVERIFY(!measures.contains("point_of_view"_L1) && !measures.contains("tense"_L1) && !measures.contains("reading_level"_L1));
        QCOMPARE(StyleMeasure::languageOf(u"nl-NL", {}), u"nl"_s);
        QCOMPARE(StyleMeasure::languageOf(u"ja", u"the and of the"), QString());
        QCOMPARE(StyleMeasure::languageOf({}, u"Der Mann ist nicht mit der Frau auf dem Weg zu den anderen."), u"de"_s);
    }

    void speechIsFoundInEveryKindOfQuotation_data() {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("spoken");
        QTest::newRow("straight") << u"\"Go,\" she said."_s << u"Go,"_s;
        QTest::newRow("curly") << u"“Go,” she said."_s << u"Go,"_s;
        QTest::newRow("single, with an apostrophe") << u"‘Don’t,’ she said."_s << u"Don’t,"_s;
        QTest::newRow("apostrophe alone") << u"It’s the miller’s."_s << QString();
        QTest::newRow("german") << u"„Geh“, sagte sie."_s << u"Geh"_s;
        QTest::newRow("french") << u"« Pars », dit-elle."_s << u" Pars "_s;
        QTest::newRow("dashes") << u"—Vete —dijo ella—. Ya."_s << u"Vete . Ya."_s;
    }
    void speechIsFoundInEveryKindOfQuotation() {
        QFETCH(QString, text);
        QFETCH(QString, spoken);
        const QList<bool> speech = StyleMeasure::speechIn(text);
        QString found;
        for (qsizetype at = 0; at < text.size(); ++at)
            if (speech.at(at))
                found += text.at(at);
        QCOMPARE(found, spoken);
    }

    void countsOfPartsAddUp() {
        const QString one = u"He walked. “Yes,” she said."_s, two = u"She went to the harbour with him."_s;
        StyleMeasure::Counts parts = measure(one);
        parts += StyleMeasure::Counts::fromJson(measure(two).toJson());
        QCOMPARE(parts, measure(one + u'\n' + two));
    }

    // The spoiler: what is measured and described past the reader's place is
    // kept, and told only once they are there.
    void aProfileStopsWhereTheReaderIs() {
        const QTemporaryDir dir;
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        QVERIFY(writeBook(dir.filePath("quay.epub")));
        const qint64 book = library.add(dir.filePath("quay.epub")).id;
        QVERIFY(book > 0);

        QCOMPARE(StyleProfile::keep(library, book).value_or(false), true);
        QCOMPARE(Graph(library).styleFacts(book).size(), 3);
        QCOMPARE(StyleProfile::keep(library, book).value_or(true), false); // measured already
        QCOMPARE(StyleProfile::keep(library, book, true).value_or(false), true);
        QCOMPARE(Graph(library).styleFacts(book).size(), 3);
        // Not begun: nothing is told of it.
        QJsonObject profile = profileOf(library, book);
        QCOMPARE(profile.value("begun"_L1).toBool(), false);
        QVERIFY(!profile.contains("measures"_L1));

        // The first chapter read: only it is sent, and only it is told.
        QVERIFY(readTo(library, book, 1));
        QList<AiRequest> asked;
        auto done = StyleDescribe::describe(library, book, false, false, model(asked));
        QVERIFY2(done.has_value(), qPrintable(Fixtures::whyNot(done)));
        QCOMPARE(done->chapters, 1);
        QCOMPARE(asked.size(), 1);
        QCOMPARE(asked.first().tier, AiRequest::Quick);
        QVERIFY(!asked.first().format.isEmpty());
        QVERIFY(asked.first().messages.first().text.contains(u"Mira"_s));
        QVERIFY(!asked.first().messages.first().text.contains(u"Oren"_s));
        profile = profileOf(library, book);
        const qint64 first = profile.value("measures"_L1)["words"_L1].toInteger();
        QVERIFY(first > 0);
        QCOMPARE(profile.value("measures"_L1)["chapter_words"_L1].toArray().size(), 1);
        QCOMPARE(sections(profile), QList<int>{0});

        // The whole book described: the tension past the place stays hidden.
        asked.clear();
        done = StyleDescribe::describe(library, book, true, false, model(asked));
        QVERIFY(done.has_value());
        QCOMPARE(done->chapters, 2);
        QVERIFY(!asked.first().messages.first().text.contains(u"Mira"_s)); // described already
        profile = profileOf(library, book);
        QCOMPARE(sections(profile), QList<int>{0});
        QVERIFY(profile.value("described"_L1)["turns"_L1].toArray().isEmpty());
        // Only the words of the lists were kept: no name, nothing of the model's own.
        const QByteArray told = QJsonDocument(profile).toJson();
        QVERIFY2(!told.contains("Mira") && !told.contains("crown") && !told.contains("Oren"), told.constData());
        QCOMPARE(profile.value("described"_L1)["tone"_L1].toArray(), QJsonArray{"warm"});
        for (const GraphFact &fact : Graph(library).styleFacts(book))
            QVERIFY(!fact.value.contains(u"Mira"_s));

        QVERIFY(library.setReading(book, "read", 0, {}));
        profile = profileOf(library, book);
        QCOMPARE(sections(profile), (QList<int>{0, 1, 2}));
        QCOMPARE(profile.value("described"_L1)["turns"_L1].toArray(), (QJsonArray{QJsonObject{{"section", 2}, {"turn", "climax"}}}));
        QVERIFY(profile.value("measures"_L1)["words"_L1].toInteger() > 2 * first);
        // The graph's timeline of the book's node shows none of it.
        Graph graph(library);
        for (const GraphReveal &step : graph.timeline(graph.bookNode(book)))
            QVERIFY(!GraphFact::isStyle(step.what));
    }

    void aBookNotMeasuredYetIsReadWithoutKeeping() {
        const QTemporaryDir dir;
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        QVERIFY(writeBook(dir.filePath("quay.epub")));
        const qint64 book = library.add(dir.filePath("quay.epub")).id;
        QVERIFY(readTo(library, book, 2));
        const QJsonObject profile = profileOf(library, book);
        QCOMPARE(profile.value("measures"_L1)["chapter_words"_L1].toArray().size(), 2);
        QVERIFY(Graph(library).styleFacts(book).isEmpty());
    }

    // Said, dropped and said again: it stays, when the log is read anew too.
    void aDescriptionSaidAgainIsKept() {
        const QTemporaryDir dir;
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        QVERIFY(writeBook(dir.filePath("quay.epub")));
        const qint64 book = library.add(dir.filePath("quay.epub")).id;
        QVERIFY(library.setReading(book, "read", 0, {}));
        for (const int tension : {5, 6, 5}) {
            QList<AiRequest> asked;
            QVERIFY(StyleDescribe::describe(library, book, false, true, model(asked, tension)).has_value());
        }
        QVERIFY(SpaceReplay::replay(library));
        const QJsonArray chapters = profileOf(library, book).value("described"_L1)["chapters"_L1].toArray();
        QCOMPARE(chapters.size(), 3);
        QCOMPARE(chapters.at(0)["tension"_L1].toInt(), 5);
    }

    void aProfileGoesToTheOtherComputer() {
        const QTemporaryDir dir;
        Library here(dir.filePath("Here")), there(dir.filePath("There"));
        QVERIFY(here.open() && there.open());
        QVERIFY(writeBook(dir.filePath("quay.epub")));
        const qint64 mine = here.add(dir.filePath("quay.epub")).id;
        const qint64 theirs = there.add(dir.filePath("quay.epub")).id;
        QVERIFY(mine > 0 && theirs > 0);
        QVERIFY(here.setReading(mine, "read", 0, {}));
        QVERIFY(StyleProfile::keep(here, mine).has_value());
        QList<AiRequest> asked;
        QVERIFY(StyleDescribe::describe(here, mine, false, false, model(asked)).has_value());
        const QString ssh = Fixtures::standInSsh(dir.path(), OMABOOK_BINARY);
        const SyncSummary summary = syncLibrary(here, Remote("laptop:" + dir.filePath("There"), {ssh}));
        QVERIFY2(summary.problems.isEmpty(), qPrintable(summary.problems.join('\n')));
        QVERIFY(StyleProfile::kept(there, theirs));
        QCOMPARE(Graph(there).styleFacts(theirs).size(), 6);
        QCOMPARE(sections(profileOf(there, theirs)), (QList<int>{0, 1, 2}));
        QCOMPARE(profileOf(there, theirs).value("measures"_L1), profileOf(here, mine).value("measures"_L1));
        // Another sync has nothing more to bring.
        QVERIFY(syncLibrary(here, Remote("laptop:" + dir.filePath("There"), {ssh})).problems.isEmpty());
        QCOMPARE(Graph(here).styleFacts(mine).size(), 6);
    }

    // A style profile is of the owner's own reading: no published space holds it.
    void noSpaceCarriesAProfile() {
        const QTemporaryDir dir;
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        QVERIFY(writeBook(dir.filePath("quay.epub")));
        const qint64 book = library.add(dir.filePath("quay.epub")).id;
        const auto shelf = library.addCollection("Quays");
        QVERIFY(book > 0 && shelf && library.putInCollection(*shelf, book, true));
        QVERIFY(library.setReading(book, "read", 0, {}));
        QVERIFY(StyleProfile::keep(library, book).has_value());
        PublishedSpace::Parts parts;
        parts.graph = true;
        const auto held = PublishedSpace::operations(library, *shelf, parts, u"published:quays"_s);
        QVERIFY2(held.has_value(), qPrintable(Fixtures::whyNot(held)));
        QVERIFY(std::ranges::any_of(*held, [](const SpaceOperation &op) { return op.entity == "node"_L1; }));
        for (const SpaceOperation &op : *held)
            QVERIFY2(!op.value.contains(u"\"kind\":\"style"_s), qPrintable(op.value));
    }

    void aPluginIsToldAsFarAsTheReaderIs() {
        const QTemporaryDir dir;
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        QVERIFY(writeBook(dir.filePath("quay.epub")) && writeBook(dir.filePath("mill.epub"), u"The Mill"_s));
        const qint64 book = library.add(dir.filePath("quay.epub")).id;
        const qint64 unread = library.add(dir.filePath("mill.epub")).id;
        QVERIFY(book > 0 && unread > 0 && book != unread);
        QVERIFY(readTo(library, book, 1));
        QList<AiRequest> asked;
        QVERIFY(StyleDescribe::describe(library, book, true, false, model(asked)).has_value());

        const QString folder = dir.filePath("plugins/writer");
        QVERIFY(QDir().mkpath(folder));
        QVERIFY(Fixtures::write(folder + "/plugin.json", R"({"name": "Writer", "version": "1.0", "script": "main.js"})"));
        QVERIFY(Fixtures::write(folder + "/main.js", "function style(id) { return omabook.library.style(id); }\n"
                                                     "function author(name) { return omabook.library.authorStyle(name); }\n"));
        ScriptServices services;
        services.library = [&library] { return &library; };
        ScriptPlugins plugins(services, dir.filePath("plugins"), nullptr, false);
        ScriptPlugin *writer = plugins.plugin("writer");
        QVERIFY(writer);
        QString problem;
        const QJsonObject told = writer->callNow("style", {book}, &problem).toObject();
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
        QCOMPARE(sections(told), QList<int>{0});
        QCOMPARE(told.value("measures"_L1)["chapter_words"_L1].toArray().size(), 1);
        QCOMPARE(writer->callNow("style", {unread}, &problem).toObject().value("begun"_L1).toBool(), false);
        const QJsonObject author = writer->callNow("author", {u"Ann Author"_s}, &problem).toObject();
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
        QCOMPARE(author.value("books"_L1).toArray().size(), 1);
        QCOMPARE(author.value("measures"_L1)["words"_L1], told.value("measures"_L1)["words"_L1]);
        QCOMPARE(author.value("described"_L1)["tone"_L1].toArray(), QJsonArray{"warm"});
        QVERIFY(writer->callNow("style", {999}, &problem).isUndefined() || !problem.isEmpty());
    }

    void theCommandLineTellsAndMeasures() {
        const QTemporaryDir dir;
        qint64 book = 0;
        {
            Library library(dir.filePath("Library"));
            QVERIFY(library.open());
            QVERIFY(writeBook(dir.filePath("quay.epub")));
            book = library.add(dir.filePath("quay.epub")).id;
            QVERIFY(library.setReading(book, "read", 0, {}));
        }
        const auto run = [&dir](const QStringList &arguments) {
            QProcess omabook;
            omabook.start(OMABOOK_BINARY, arguments + QStringList{"--json", "--library", dir.filePath("Library")});
            if (!omabook.waitForFinished(60'000) || omabook.exitCode() != 0)
                return QJsonObject{{"error", QString::fromUtf8(omabook.readAllStandardError())}};
            return QJsonDocument::fromJson(omabook.readAllStandardOutput()).object();
        };
        const QJsonObject measured = run({"graph", "style", "measure", "--all"});
        QCOMPARE(measured.value("measured"_L1).toInt(), 1);
        const QJsonObject told = run({"graph", "style", QString::number(book)});
        QCOMPARE(told.value("measures"_L1)["chapter_words"_L1].toArray().size(), 3);
        const QJsonObject author = run({"graph", "style", "author", "Ann", "Author"});
        QCOMPARE(author.value("books"_L1).toArray().size(), 1);
    }
};

QTEST_MAIN(StyleTests)
#include "style_tests.moc"
