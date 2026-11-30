// Books brought up to date with newer AI features (#318, aiupdate.h): what
// each was made with, which are behind and what it takes, and doing it. The
// models are stand-ins throughout.

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>
#include <algorithm>

#include "aiupdate.h"
#include "bookops.h"
#include "chronology.h"
#include "fixtures.h"
#include "graph.h"
#include "graphbuilder.h"
#include "graphlinks.h"
#include "graphtools.h"
#include "library.h"
#include "mcpharness.h"
#include "styledescribe.h"
#include "styleprofile.h"
#include "sync.h"

using namespace Qt::StringLiterals;

namespace {

using AiVersions::Feature;

// A graph of the story as a person has it: two keepers, a place, a craft.
const char *const keepers = R"json({"nodes": [
 {"kind": "character", "name": "Mara Venn", "summary": "Keeper of the lighthouse.", "section": 0},
 {"kind": "character", "name": "Old Tobin", "summary": "The keeper before her.", "section": 0},
 {"kind": "place", "name": "Saltmere", "summary": "A harbour town.", "section": 0},
 {"kind": "concept", "name": "Tide-binding", "summary": "Holding the sea back.", "section": 0},
 {"kind": "concept", "name": "Knot lore", "summary": "The knots of it.", "section": 0},
 {"kind": "event", "name": "The harbour freezes", "summary": "Ice.", "section": 0, "when": {"calendar": "gregorian", "at": "1600"}}],
"edges": [{"from": "Old Tobin", "to": "Mara Venn", "relation": "mentor of", "section": 0},
 {"from": "Mara Venn", "to": "Tide-binding", "relation": "practises", "section": 0}]})json";

// What a newer model says of the same pages: all of it again, differently, and something new.
const char *const keepersAgain = R"json({"nodes": [
 {"kind": "character", "name": "Mara Venn", "summary": "A new summary of Mara.", "section": 0},
 {"kind": "character", "name": "Old Tobin", "summary": "A new summary of Tobin.", "section": 0},
 {"kind": "place", "name": "Saltmere", "summary": "Back again.", "section": 0},
 {"kind": "concept", "name": "Tide-binding", "summary": "Folded back in.", "section": 0},
 {"kind": "event", "name": "The harbour freezes", "summary": "Ice.", "section": 0, "when": {"calendar": "gregorian", "at": "1900"}},
 {"kind": "item", "name": "The lamp", "summary": "It turns.", "section": 0}],
"edges": [{"from": "Old Tobin", "to": "Mara Venn", "relation": "mentor of", "section": 0},
 {"from": "Old Tobin", "to": "Mara Venn", "relation": "teaches", "section": 0},
 {"from": "Mara Venn", "to": "Tide-binding", "relation": "practises", "section": 0},
 {"from": "Mara Venn", "to": "The lamp", "relation": "tends", "section": 0}]})json";

// A made-up story in three chapters, each with a word of its own, so a test
// can tell which were sent. `repeats` sets how long a chapter is: 30 fits all
// of it in one request, 400 makes two of each chapter.
[[nodiscard]] QByteArray story(int repeats) {
    const QByteArray sea = QByteArray("The gulls wheeled over the grey water and the lamp turned through the night. ").repeated(repeats);
    return "Chapter One\n\nMara Venn kept the lighthouse at Saltmere. FIRSTMARK. Old Tobin taught her tide-binding.\n\n" + sea
           + "\n\nChapter Two\n\nThe Tidewardens came to Saltmere. SECONDMARK. Corin Ash wanted the drowned bell.\n\n" + sea
           + "\n\nChapter Three\n\nCorin Ash was Old Tobin's son. THIRDMARK. The harbour froze.\n\n" + sea + "\n";
}

// A model that answers by what it is asked, and keeps every request.
struct Model {
    QList<AiRequest> asked;
    QString graph = u"{\"nodes\": [], \"edges\": []}"_s;
    int failAfter = -1; // fails once this many were answered

    [[nodiscard]] static bool datesOnly(const AiRequest &request) { return request.messages.value(0).text.contains(u"<events>"_s); }

    GraphBuild::Asker asker() {
        // The signature of GraphBuild::Asker, which it stands in for.
        // ast-grep-ignore: prefer-expected-over-error-out-param
        return [this](const AiRequest &request, QString *answer, QString *error) {
            if (failAfter >= 0 && asked.size() >= failAfter) {
                *error = u"The model is away."_s;
                return false;
            }
            asked << request;
            const QString text = request.messages.value(0).text;
            if (text.contains(u"<chapter "_s)) {
                QStringList chapters;
                for (int section = 0; section < 3; ++section)
                    if (text.contains(u"<chapter number=\"%1\">"_s.arg(section)))
                        chapters << u"{\"section\": %1, \"tension\": 3, \"pace\": \"slow\"}"_s.arg(section);
                *answer = u"{\"chapters\": [%1]}"_s.arg(chapters.join(u','));
                return true;
            }
            if (!datesOnly(request)) {
                *answer = graph;
                return true;
            }
            QStringList nodes;
            const QStringList events = text.section(u"<events>\n"_s, 1).section(u"</events>"_s, 0, 0).split(u'\n', Qt::SkipEmptyParts);
            for (const QString &event : events)
                nodes << u"{\"kind\": \"event\", \"name\": \"%1\", \"when\": {\"calendar\": \"gregorian\", \"at\": \"1815\"}}"_s.arg(
                    event.section(u':', 0, 0));
            *answer = u"{\"nodes\": [%1], \"edges\": []}"_s.arg(nodes.join(u','));
            return true;
        };
    }
    // Everything sent, as one text.
    [[nodiscard]] QString sent() const {
        QString all;
        for (const AiRequest &request : asked)
            all += request.messages.value(0).text;
        return all;
    }
};

[[nodiscard]] qint64 addStory(Library &library, const QString &folder, const QString &title, int repeats) {
    const QString file = folder + u'/' + title + u".txt"_s;
    Fixtures::write(file, story(repeats) + "\nThe end of " + title.toUtf8() + ".\n");
    return library.add(file).id;
}

void readTo(Library &library, qint64 book, const BookPlace &place) {
    const double percent = std::min(100.0, (place.section + place.fraction) * 100 / 3);
    library.setProgress(book, {.place = place, .percent = percent, .updated = QDateTime::currentSecsSinceEpoch()});
}

// A graph as it was made before versions were kept: an event in each
// chapter without a time, and how far it goes, but no record. Only of its
// chapters' descriptions (#342, graphdescribe_tests) is it noted that none are
// missing, so a test here sees the other features alone.
void builtBefore(Library &library, qint64 book, const BookPlace &upTo = {.section = 2, .fraction = 1.0}) {
    Graph graph(library);
    const QStringList events{u"The lamp is lit"_s, u"The wardens land"_s, u"The harbour freezes"_s};
    for (int section = 0; section <= upTo.section && section < events.size(); ++section)
        graph.upsert({}, u"event"_s, events.at(section), u"It happens."_s, {}, GraphPlace{book, section, 0.01});
    GraphBuild::setBuiltTo(library, book, {book, upTo});
    AiVersions::write(library, book, Feature::Style, {.version = AiVersions::current(Feature::Style), .to = upTo, .older = {}});
}

// A record of an older graph than there is now, as a raised version finds it.
void olderGraph(Library &library, qint64 book) {
    const auto built = GraphBuild::builtTo(library, book);
    AiVersions::write(library, book, Feature::Graph, {.version = 0, .to = built->inBook(), .older = {}});
}

[[nodiscard]] int timesOf(const Library &library, const QString &event) {
    const Graph graph(library);
    const qint64 id = graph.named({}, u"event"_s, event);
    return int(std::ranges::count(graph.facts(id), Chronology::whenFact(), &GraphFact::kind));
}

[[nodiscard]] QList<Feature> behindOf(const Library &library, qint64 book) {
    const auto behind = AiUpdate::behind(library, QList<qint64>{book});
    return behind.isEmpty() ? QList<Feature>() : behind.first().features;
}

[[nodiscard]] AiUpdate::Done bring(Library &library, qint64 book, Model &model) {
    return AiUpdate::run(library, AiUpdate::plan(library, {book}), model.asker());
}

struct Shelf {
    QTemporaryDir dir;
    Library library{dir.filePath(u"Library"_s)};
    qint64 book = 0;

    // Read to its end, unless the test says how far.
    explicit Shelf(int repeats = 30, bool read = true) {
        library.open();
        book = addStory(library, dir.path(), u"The Keeper of Saltmere"_s, repeats);
        if (read)
            readTo(library, book, {.section = 2, .fraction = 1.0});
    }
};

} // namespace

class AiUpdateTests : public QObject {
    Q_OBJECT

private slots:
    void aBookRecordsWhatItWasMadeWith() {
        Shelf shelf;
        Model model;
        const auto built = GraphOps::build(shelf.library, shelf.book, {.whole = true}, model.asker());
        QVERIFY(!GraphOps::failed(built));
        for (const Feature feature : {Feature::Graph, Feature::Chronology}) {
            const auto record = AiVersions::of(shelf.library, shelf.book, feature);
            QVERIFY(record);
            QCOMPARE(record->version, AiVersions::current(feature));
            QVERIFY(record->to && !record->older);
        }
        QVERIFY(behindOf(shelf.library, shelf.book).isEmpty());
        // Nor is a graph made now behind for the connections nobody asked for.
        const qint64 other = addStory(shelf.library, shelf.dir.path(), u"Another Harbour"_s, 30);
        readTo(shelf.library, other, {.section = 2, .fraction = 1.0});
        model.graph = QString::fromLatin1(keepers);
        QVERIFY(!GraphOps::failed(GraphOps::build(shelf.library, other, {.whole = true}, model.asker())));
        QVERIFY(!GraphOps::failed(GraphOps::build(shelf.library, shelf.book, {.whole = true, .again = true}, model.asker())));
        QVERIFY(AiUpdate::behind(shelf.library).isEmpty());
        // Made with an older one, it is behind, and says what it would gain.
        olderGraph(shelf.library, shelf.book);
        const auto behind = AiUpdate::behind(shelf.library);
        QCOMPARE(behind.size(), 1);
        QCOMPARE(behind.first().features, QList<Feature>{Feature::Graph});
        QVERIFY(!behind.first().gains.isEmpty());
    }

    void aGraphFromBeforeTheChronologyIsOnlyDated() {
        Shelf shelf(400);
        builtBefore(shelf.library, shelf.book);
        QCOMPARE(behindOf(shelf.library, shelf.book), QList<Feature>{Feature::Chronology});
        const int things = int(Graph(shelf.library).ofBook(shelf.book).nodes.size());

        // The estimate sends nothing, and a stretch with no event in it isn't counted.
        const AiUpdate::Plan plan = AiUpdate::plan(shelf.library, {shelf.book});
        QCOMPARE(plan.books, 1);
        // Three stretches of text, and one request held for telling real events of the same name apart (#321).
        QCOMPARE(plan.requests, 4);
        QVERIFY(plan.tokens() > plan.characters / 4);
        QVERIFY(!AiVersions::of(shelf.library, shelf.book, Feature::Chronology));

        Model model;
        const AiUpdate::Done done = AiUpdate::run(shelf.library, plan, model.asker());
        QVERIFY2(done.problems.isEmpty(), qPrintable(done.problems.join(u'\n')));
        QCOMPARE(model.asked.size(), plan.requests - 1); // no event was named as real
        QVERIFY(std::ranges::all_of(model.asked, Model::datesOnly));
        QCOMPARE(done.times, 3);
        for (const char *event : {"The lamp is lit", "The wardens land", "The harbour freezes"})
            QCOMPARE(timesOf(shelf.library, QString::fromLatin1(event)), 1);
        // Only times came of it.
        QCOMPARE(Graph(shelf.library).ofBook(shelf.book).nodes.size() - things,
                 qsizetype(std::ranges::count(Graph(shelf.library).ofBook(shelf.book).nodes, u"timeline"_s, &GraphNode::kind)));
        QVERIFY(behindOf(shelf.library, shelf.book).isEmpty());
        // The same plan again sends nothing.
        QCOMPARE(AiUpdate::run(shelf.library, plan, model.asker()).requests, 0);
        QCOMPARE(model.asked.size(), plan.requests - 1);
    }

    void nothingPastThePlaceIsSent_data() {
        QTest::addColumn<bool>("readAgain");
        QTest::newRow("only the times") << false;
        QTest::newRow("the graph read again") << true;
    }
    void nothingPastThePlaceIsSent() {
        QFETCH(const bool, readAgain);
        Shelf shelf(400, false);
        builtBefore(shelf.library, shelf.book); // built whole, further than it is read
        Graph graph(shelf.library);
        // What a whole build learned of a thing further on.
        const qint64 mara = graph.upsert({}, u"character"_s, u"Mara Venn"_s, u"Keeper."_s, {}, GraphPlace{shelf.book, 0, 0.0});
        graph.learn(mara, u"summary"_s, u"SPOILERWORD she is the heir."_s, GraphMoment{{shelf.book, 2, 0.5}, {}});
        graph.upsert({}, u"character"_s, u"LATECOMER"_s, u"Met at the end."_s, {}, GraphPlace{shelf.book, 2, 0.9});
        if (readAgain)
            olderGraph(shelf.library, shelf.book);
        readTo(shelf.library, shelf.book, {.section = 1, .fraction = 0.3});

        Model model;
        AiUpdate::Done done = bring(shelf.library, shelf.book, model);
        QVERIFY2(done.problems.isEmpty(), qPrintable(done.problems.join(u'\n')));
        QVERIFY(model.sent().contains(u"FIRSTMARK"_s));
        QVERIFY(model.sent().contains(u"SECONDMARK"_s));
        QVERIFY(!model.sent().contains(u"THIRDMARK"_s));
        QVERIFY(!model.sent().contains(u"SPOILERWORD"_s));
        QVERIFY(!model.sent().contains(u"LATECOMER"_s));
        // Nothing more can go now, and it says why.
        QVERIFY(behindOf(shelf.library, shelf.book).isEmpty());
        const AiUpdate::Plan plan = AiUpdate::plan(shelf.library, {shelf.book});
        QCOMPARE(plan.requests, 0);
        QVERIFY(plan.items.first().skipped.contains(u"past the place"_s));
        // Read on, and the rest goes, and only the rest.
        readTo(shelf.library, shelf.book, {.section = 2, .fraction = 1.0});
        QVERIFY(!behindOf(shelf.library, shelf.book).isEmpty());
        model.asked.clear();
        done = bring(shelf.library, shelf.book, model);
        QVERIFY(model.sent().contains(u"THIRDMARK"_s));
        QVERIFY(!model.sent().contains(u"FIRSTMARK"_s));
        QVERIFY(behindOf(shelf.library, shelf.book).isEmpty());
        QVERIFY(!AiVersions::of(shelf.library, shelf.book, readAgain ? Feature::Graph : Feature::Chronology)->older);
    }

    void aBookNotBegunIsLeftAlone() {
        Shelf shelf(30, false);
        builtBefore(shelf.library, shelf.book);
        QVERIFY(behindOf(shelf.library, shelf.book).isEmpty());
        Model model;
        QCOMPARE(bring(shelf.library, shelf.book, model).requests, 0);
        QVERIFY(model.asked.isEmpty());
    }

    void noMoreIsSentThanThePlanSaid() {
        Shelf shelf(400, false);
        builtBefore(shelf.library, shelf.book);
        readTo(shelf.library, shelf.book, {.section = 0, .fraction = 1.0});
        const AiUpdate::Plan plan = AiUpdate::plan(shelf.library, {shelf.book});
        QCOMPARE(plan.requests, 2); // the text, and the one held for namesakes (#321)
        // Read on between the estimate and the yes: still only what was estimated.
        readTo(shelf.library, shelf.book, {.section = 2, .fraction = 1.0});
        QVERIFY(AiUpdate::plan(shelf.library, {shelf.book}).mark() != plan.mark());
        Model model;
        AiUpdate::run(shelf.library, plan, model.asker());
        QCOMPARE(model.asked.size(), 1);
        QVERIFY(!model.sent().contains(u"SECONDMARK"_s));
        // A plan allowed fewer requests makes no more.
        Shelf back(400);
        builtBefore(back.library, back.book);
        const AiUpdate::Plan whole = AiUpdate::plan(back.library, {back.book});
        AiUpdate::Plan fewer = whole;
        fewer.items.first().requests = 1;
        Model counted;
        AiUpdate::run(back.library, fewer, counted.asker());
        QCOMPARE(counted.asked.size(), 1);
    }

    void handWorkSurvives_data() {
        QTest::addColumn<bool>("again");
        QTest::newRow("an update") << false;
        QTest::newRow("graph build --again") << true;
    }
    void handWorkSurvives() {
        QFETCH(const bool, again);
        Shelf shelf;
        Model model;
        model.graph = QString::fromLatin1(keepers);
        QVERIFY(!GraphOps::failed(GraphOps::build(shelf.library, shelf.book, {.whole = true}, model.asker())));

        Graph graph(shelf.library);
        const auto id = [&graph](const char *kind, const char *name) {
            return graph.named({}, QString::fromLatin1(kind), QString::fromLatin1(name));
        };
        const qint64 mara = id("character", "Mara Venn"), tobin = id("character", "Old Tobin");
        // Changed by hand,
        QVERIFY(graph.edit(mara, u"Mara Venn"_s, u"Mine: she keeps the light."_s));
        QVERIFY(Chronology::setWhen(graph, id("event", "The harbour freezes"),
                                    *EventTime::parse(QJsonObject{{"calendar", "gregorian"}, {"at", "1700"}})));
        // removed,
        QVERIFY(graph.remove(id("place", "Saltmere")));
        const auto edges = graph.around(tobin).edges;
        const auto mentor = std::ranges::find(edges, u"mentor of"_s, &GraphEdge::kind);
        QVERIFY(mentor != edges.end());
        QVERIFY(graph.unlink(mentor->id));
        // merged,
        const qint64 knots = id("concept", "Knot lore");
        QVERIFY(graph.merge(knots, id("concept", "Tide-binding")));
        // and added.
        const qint64 added = graph.upsert({}, u"item"_s, u"My own thing"_s, u"Added by hand."_s, {}, GraphPlace{shelf.book, 0, 0.5});

        model.graph = QString::fromLatin1(keepersAgain);
        model.asked.clear();
        if (again) {
            QVERIFY(!GraphOps::failed(GraphOps::build(shelf.library, shelf.book, {.whole = true, .again = true}, model.asker())));
        } else {
            olderGraph(shelf.library, shelf.book);
            const AiUpdate::Done done = bring(shelf.library, shelf.book, model);
            QVERIFY2(done.problems.isEmpty(), qPrintable(done.problems.join(u'\n')));
        }
        QVERIFY(!model.asked.isEmpty());

        QVERIFY(id("item", "The lamp") > 0); // it did read again
        QCOMPARE(graph.node(mara)->summary, u"Mine: she keeps the light."_s);
        QCOMPARE(graph.asOf(*graph.node(mara), shelf.book, GraphPlace{shelf.book, 2, 1.0}).summary, u"Mine: she keeps the light."_s);
        // A summary the model gave stays in an update, and may be given anew by --again.
        QCOMPARE(graph.node(tobin)->summary, again ? u"A new summary of Tobin."_s : u"The keeper before her."_s);
        QCOMPARE(id("place", "Saltmere"), 0);
        QCOMPARE(id("concept", "Tide-binding"), knots);
        QCOMPARE(std::ranges::count(graph.ofBook(shelf.book).nodes, u"concept"_s, &GraphNode::kind), 1);
        for (const GraphEdge &edge : graph.around(tobin).edges)
            QVERIFY2(!(edge.target == mara || edge.source == mara), qPrintable(u"a relation is back: "_s + edge.kind));
        QVERIFY(graph.node(added));
        QCOMPARE(graph.node(added)->summary, u"Added by hand."_s);
        const auto known = Chronology::of(graph, id("event", "The harbour freezes"), [](const GraphPlace &) { return true; });
        QCOMPARE(known->latest()->time.on.at->text(), u"1700"_s);
    }

    void aThingTakenOutOfTheBookStaysOut() {
        Shelf shelf;
        Model model;
        model.graph = QString::fromLatin1(keepers);
        QVERIFY(!GraphOps::failed(GraphOps::build(shelf.library, shelf.book, {.whole = true}, model.asker())));
        Graph graph(shelf.library);
        const qint64 town = graph.named({}, u"place"_s, u"Saltmere"_s);
        QVERIFY(graph.unsee(town, shelf.book));
        olderGraph(shelf.library, shelf.book);
        const AiUpdate::Done done = bring(shelf.library, shelf.book, model);
        QCOMPARE(done.requests, 1);
        QVERIFY(!graph.firstMet(town, shelf.book));
    }

    void itStopsAndGoesOnWhereItStopped_data() {
        QTest::addColumn<bool>("readAgain");
        QTest::addColumn<bool>("stopped");
        QTest::newRow("times, stopped") << false << true;
        QTest::newRow("times, the model away") << false << false;
        QTest::newRow("graph, stopped") << true << true;
        QTest::newRow("graph, the model away") << true << false;
    }
    void itStopsAndGoesOnWhereItStopped() {
        QFETCH(const bool, readAgain);
        QFETCH(const bool, stopped);
        Shelf shelf(400);
        builtBefore(shelf.library, shelf.book);
        if (readAgain)
            olderGraph(shelf.library, shelf.book);
        const AiUpdate::Plan whole = AiUpdate::plan(shelf.library, {shelf.book});
        QVERIFY(whole.requests >= 3);

        Model model;
        model.failAfter = stopped ? -1 : 1;
        const AiUpdate::Done first = AiUpdate::run(shelf.library, whole, model.asker(), [&] { return stopped && !model.asked.isEmpty(); });
        QCOMPARE(first.requests, 1);
        QCOMPARE(first.stopped, stopped);
        QCOMPARE(first.problems.isEmpty(), stopped);
        QVERIFY(!behindOf(shelf.library, shelf.book).isEmpty());

        const AiUpdate::Plan rest = AiUpdate::plan(shelf.library, {shelf.book});
        QVERIFY(rest.requests < whole.requests);
        QVERIFY(rest.characters < whole.characters);
        model.failAfter = -1;
        AiUpdate::run(shelf.library, rest, model.asker());
        QVERIFY(behindOf(shelf.library, shelf.book).isEmpty());
        // No page went twice.
        for (const char *mark : {"FIRSTMARK", "SECONDMARK", "THIRDMARK"})
            QCOMPARE(model.sent().count(QString::fromLatin1(mark)), 1);
    }

    void onlyOlderChaptersAreDescribedAgain() {
        Shelf shelf;
        StyleProfile::keepChapters(shelf.library, shelf.book, {{.end = {.section = 0, .fraction = 1.0}, .tension = 1}});
        Graph graph(shelf.library);
        graph.learn(graph.bookNode(shelf.book), u"style.chapter"_s, u"{\"at\":1,\"tension\":9,\"v\":0}"_s,
                    GraphMoment{{shelf.book, 1, 1.0}, {}});
        QCOMPARE(behindOf(shelf.library, shelf.book), QList<Feature>{Feature::Style});
        const AiUpdate::Plan plan = AiUpdate::plan(shelf.library, {shelf.book});
        QCOMPARE(plan.requests, 1);
        Model model;
        const AiUpdate::Done done = AiUpdate::run(shelf.library, plan, model.asker());
        QCOMPARE(done.chapters, 1);
        QVERIFY(model.sent().contains(u"SECONDMARK"_s));
        QVERIFY(!model.sent().contains(u"FIRSTMARK"_s));
        QVERIFY(!model.sent().contains(u"THIRDMARK"_s));
        QVERIFY(behindOf(shelf.library, shelf.book).isEmpty());
    }

    void connectionsAreComparedAgainAndARemovedOneStaysRemoved() {
        Shelf shelf;
        const qint64 other = addStory(shelf.library, shelf.dir.path(), u"Another Harbour"_s, 30);
        readTo(shelf.library, other, {.section = 2, .fraction = 1.0});
        Graph graph(shelf.library);
        const qint64 mine = graph.upsert({}, u"theme"_s, u"Inheritance"_s, u"Handed down."_s, {}, GraphPlace{shelf.book, 0, 0.1});
        const qint64 theirs = graph.upsert({}, u"theme"_s, u"Legacy"_s, u"What is left."_s, {}, GraphPlace{other, 0, 0.1});
        for (const qint64 book : {shelf.book, other}) {
            GraphBuild::setBuiltTo(shelf.library, book, {book, 2, 1.0});
            for (const Feature feature : {Feature::Graph, Feature::Chronology, Feature::Style})
                AiVersions::write(shelf.library, book, feature, {.version = AiVersions::current(feature), .to = {}, .older = {}});
        }
        const qint64 edge = graph.link(mine, theirs, GraphEdge::acrossMark() + u"echoes"_s, {}, GraphPlace{shelf.book, 2, 1.0});
        QVERIFY(graph.unlink(edge));
        QCOMPARE(behindOf(shelf.library, shelf.book), QList<Feature>{Feature::Connections});
        Model model;
        model.graph = u"{\"links\": [{\"from\": %1, \"to\": %2, \"relation\": \"same idea as\"}]}"_s.arg(mine).arg(theirs);
        const AiUpdate::Done done = bring(shelf.library, shelf.book, model);
        QCOMPARE(done.requests, 1);
        QVERIFY(graph.beyond(shelf.book).edges.isEmpty()
                || std::ranges::none_of(graph.beyond(shelf.book).edges, [](const GraphEdge &one) { return one.across(); }));
        QVERIFY(behindOf(shelf.library, shelf.book).isEmpty());
    }

    void whatAnotherComputerMadeIsNotMadeAgain_data() {
        QTest::addColumn<bool>("readAgain");
        QTest::newRow("times") << false;
        QTest::newRow("graph") << true;
    }
    void whatAnotherComputerMadeIsNotMadeAgain() {
        QFETCH(const bool, readAgain);
        QTemporaryDir dir;
        const QString ssh = Fixtures::standInSsh(dir.path(), OMABOOK_BINARY);
        Library here(dir.filePath(u"Here"_s)), there(dir.filePath(u"There"_s));
        QVERIFY(here.open() && there.open());
        const qint64 mine = addStory(here, dir.path(), u"The Keeper of Saltmere"_s, 400);
        const qint64 theirs = there.add(dir.filePath(u"The Keeper of Saltmere.txt"_s)).id;
        QVERIFY(mine > 0 && theirs > 0);
        const auto sync = [&] { return syncLibrary(here, Remote(u"laptop:"_s + dir.filePath(u"There"_s), {ssh})); };
        readTo(here, mine, {.section = 2, .fraction = 1.0});
        builtBefore(here, mine);
        if (readAgain)
            olderGraph(here, mine);
        QVERIFY(sync().problems.isEmpty());
        // The other computer had the same graph, from before.
        GraphBuild::setBuiltTo(there, theirs, {theirs, 2, 1.0});
        QVERIFY(!behindOf(there, theirs).isEmpty());
        const int whole = AiUpdate::plan(there, {theirs}).requests;

        // Half of it here: the other goes on from there.
        Model model;
        AiUpdate::run(here, AiUpdate::plan(here, {mine}), model.asker(), [&model] { return !model.asked.isEmpty(); });
        QVERIFY(sync().problems.isEmpty());
        const int rest = AiUpdate::plan(there, {theirs}).requests;
        QVERIFY2(rest < whole, qPrintable(u"%1 of %2"_s.arg(rest).arg(whole)));

        bring(here, mine, model);
        QVERIFY(sync().problems.isEmpty());
        QVERIFY(behindOf(there, theirs).isEmpty());
        Model other;
        QCOMPARE(bring(there, theirs, other).requests, 0);
        QVERIFY(other.asked.isEmpty());
    }

    void aGraphReadElsewhereIsNotBuiltAgain() {
        QTemporaryDir dir;
        const QString ssh = Fixtures::standInSsh(dir.path(), OMABOOK_BINARY);
        Library here(dir.filePath(u"Here"_s)), there(dir.filePath(u"There"_s));
        QVERIFY(here.open() && there.open());
        const qint64 mine = addStory(here, dir.path(), u"The Keeper of Saltmere"_s, 30);
        const qint64 theirs = there.add(dir.filePath(u"The Keeper of Saltmere.txt"_s)).id;
        readTo(here, mine, {.section = 2, .fraction = 1.0});
        Model model;
        model.graph = QString::fromLatin1(keepers);
        QVERIFY(!GraphOps::failed(GraphOps::build(here, mine, {.whole = true}, model.asker())));
        QVERIFY(syncLibrary(here, Remote(u"laptop:"_s + dir.filePath(u"There"_s), {ssh})).problems.isEmpty());
        QVERIFY(GraphBuild::builtTo(there, theirs).has_value());
        QCOMPARE(GraphBuild::builtTo(there, theirs)->section, GraphBuild::builtTo(here, mine)->section);
        Model other;
        QVERIFY(!GraphOps::failed(GraphOps::build(there, theirs, {.whole = true}, other.asker())));
        QVERIFY(other.asked.isEmpty());
    }

    void theCommandAndTheToolsSendOnlyAfterAYes() {
        McpHarness::Machine machine;
        const QString model = machine.dir.filePath(u"model"_s);
        Fixtures::write(model,
                        "#!/bin/bash\ncat >> '" + machine.dir.filePath(u"sent"_s).toUtf8() + "'\necho '{\"nodes\": [], \"edges\": []}'\n");
        QFile::setPermissions(model, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        Fixtures::write(machine.dir.filePath(u"home/.config/omabook/config.json"_s),
                        QJsonDocument(QJsonObject{{"ai_provider", "command"}, {"ai_command", model}}).toJson());
        qint64 book = 0;
        {
            Library library(machine.library);
            QVERIFY(library.open());
            book = addStory(library, machine.dir.path(), u"The Keeper of Saltmere"_s, 30);
            readTo(library, book, {.section = 2, .fraction = 1.0});
            builtBefore(library, book);
        }
        const QStringList in{u"--library"_s, machine.library};
        const auto sent = [&machine] { return QFile::exists(machine.dir.filePath(u"sent"_s)); };

        auto ran = machine.omabook(QStringList{u"ai"_s, u"behind"_s} + in);
        QVERIFY2(ran.code == 0, qPrintable(ran.errors));
        QVERIFY(ran.output.contains(u"The Keeper of Saltmere"_s));
        ran = machine.omabook(QStringList{u"ai"_s, u"update"_s, u"--behind"_s} + in);
        QVERIFY(ran.output.contains(u"1 books, 2 requests"_s));
        QVERIFY(ran.output.contains(u"Nothing was sent"_s));
        ran = machine.omabook(QStringList{u"ai"_s, u"update"_s, QString::number(book), u"--estimate"_s, u"--yes"_s, u"--json"_s} + in);
        const QString mark = QJsonDocument::fromJson(ran.output.toUtf8()).object().value("plan").toString();
        QVERIFY(!mark.isEmpty());
        ran = machine.omabook(QStringList{u"ai"_s, u"update"_s, u"--behind"_s, u"--yes"_s, u"--plan"_s, u"stale"_s} + in);
        QCOMPARE(ran.code, 1);
        QVERIFY(!sent());
        {
            McpHarness::Server server(machine);
            const QJsonObject estimate = server.data(u"ai_update_estimate"_s);
            QCOMPARE(estimate.value("plan").toString(), mark);
            QVERIFY(!server.failure(u"ai_update"_s, {}).isEmpty());
            QVERIFY(server.failure(u"ai_update"_s, {{"plan", "stale"}}).contains(u"nothing was sent"_s));
            QVERIFY(!sent());
            const QJsonObject done = server.data(u"ai_update"_s, {{"plan", mark}});
            QCOMPARE(done.value("requests").toInt(), 1);
        }
        QVERIFY(sent());
        ran = machine.omabook(QStringList{u"ai"_s, u"behind"_s} + in);
        QVERIFY(ran.output.contains(u"up to date"_s));
    }
};

QTEST_GUILESS_MAIN(AiUpdateTests)
#include "aiupdate_tests.moc"
