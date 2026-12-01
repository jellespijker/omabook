// A relation's note is told no earlier than it was learned (#341): said again
// further on in its book, the relation keeps the note of the place it was
// learned at, here and from another computer.

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include "changelog.h"
#include "chronology.h"
#include "edgenotes.h"
#include "fixtures.h"
#include "graph.h"
#include "graphcontext.h"
#include "graphmodel.h"
#include "graphtools.h"
#include "library.h"
#include "librarymigrations.h"
#include "publishedspace.h"
#include "relationnotes.h"
#include "spacereplay.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

namespace {

// The note of the relation in a view as a command answers it.
[[nodiscard]] QString noteOf(const QJsonObject &view) {
    for (const auto &edge : view.value(u"edges"_s).toArray())
        if (edge.toObject().value(u"kind"_s).toString() == "knows"_L1)
            return edge.toObject().value(u"note"_s).toString();
    return u"-"_s;
}

// A book read to its end by nobody yet, and two people in it.
struct Story {
    QTemporaryDir dir;
    std::unique_ptr<Library> library;
    qint64 book = 0, mara = 0, tobin = 0;

    Story() {
        open();
        Fixtures::write(dir.filePath(u"story.txt"_s), "Chapter One\n\nMara met Tobin.\n\nChapter Two\n\nThey fell out.\n");
        book = library->add(dir.filePath(u"story.txt"_s)).id;
        Graph graph(*library);
        mara = graph.upsert({}, u"character"_s, u"Mara"_s, {}, {}, at(0));
        tobin = graph.upsert({}, u"character"_s, u"Tobin"_s, {}, {}, at(0));
        library->setProgress(book, {.place = {.section = 0, .fraction = 1.0}, .percent = 30, .updated = 0});
    }
    void open() {
        library = std::make_unique<Library>(dir.filePath(u"Library"_s));
        QVERIFY(library->open());
    }
    [[nodiscard]] GraphPlace at(int section) const { return {book, section, 0.5}; }
    void say(const QString &note, int section) const { Graph(*library).link(mara, tobin, u"knows"_s, note, at(section)); }
    // The relation as it is kept.
    [[nodiscard]] GraphEdge kept() const { return Graph(*library).relationsFrom(mara).value(0); }
    void readTo(qint64 which, int section) const {
        library->setProgress(which, {.place = {.section = section, .fraction = 1.0}, .percent = 40, .updated = 0});
    }
    // A second book, not begun.
    [[nodiscard]] qint64 another() const {
        Fixtures::write(dir.filePath(u"sequel.txt"_s), "Chapter One\n\nMara again.\n\nChapter Two\n\nTobin too.\n");
        return library->add(dir.filePath(u"sequel.txt"_s)).id;
    }
    // The note of Mara's relation as the window (of the book and of the whole
    // graph), `graph show`, `graph node` and a plugin's view tell it.
    [[nodiscard]] QStringList everywhere() const {
        const Graph graph = Graph::ofReader(*library, book);
        GraphBrowser window;
        window.setLibrary(library.get());
        const auto inWindow = [&] {
            window.select(mara);
            return window.details().value(u"relations"_s).toList().value(0).toMap().value(u"note"_s).toString();
        };
        window.showBook(book);
        const QString ofBook = inWindow();
        window.showScope();
        const QString ofAll = inWindow();
        return {ofBook, ofAll, noteOf(GraphOps::show(graph, book, {}, std::nullopt, 50, false)),
                noteOf(GraphOps::node(graph, mara, 1, false, 0, std::nullopt)), noteOf(graph.ofBook(book).toJson())};
    }
    // The note a question asked in this section of the book would be told.
    [[nodiscard]] QString toldIn(int section) const {
        const GraphView view = GraphContext::story(Graph(*library), book, GraphPlace{book, section, 1.0});
        return view.edges.value(0).note;
    }
};

[[nodiscard]] QString linkText(const QString &note, int section) {
    return QString::fromUtf8(QJsonDocument(QJsonObject{{u"source"_s, u"a"_s},
                                                       {u"target"_s, u"b"_s},
                                                       {u"kind"_s, u"knows"_s},
                                                       {u"note"_s, note},
                                                       {u"book"_s, u"book"_s},
                                                       {u"section"_s, section},
                                                       {u"fraction"_s, 0.5}})
                                 .toJson(QJsonDocument::Compact));
}

} // namespace

class GraphNotePlaceTests : public QObject {
    Q_OBJECT

private slots:
    void aLaterPassageLeavesTheEarlierNote() {
        const Story story;
        story.say(u"They are friends."_s, 0);
        story.say(u"LATER they are enemies."_s, 1);
        QCOMPARE(story.kept().note, u"They are friends."_s);
        QCOMPARE(story.kept().learned.section, 0);
        QCOMPARE(story.toldIn(0), u"They are friends."_s);
    }
    void aLaterNoteIsNotPutAtAnEarlierPlace() {
        const Story story;
        story.say({}, 0);
        story.say(u"LATER they are enemies."_s, 1);
        QCOMPARE(story.kept().learned.section, 0);
        QCOMPARE(story.toldIn(0), QString());
    }
    // Said earlier with no note, the later note doesn't come along.
    void aPlaceMovedEarlierLeavesTheLaterNoteBehind() {
        const Story story;
        story.say(u"LATER they are enemies."_s, 1);
        story.say({}, 0);
        QCOMPARE(story.kept().learned.section, 0);
        QCOMPARE(story.toldIn(0), QString());
    }
    void theEarliestPlaceHasItsOwnLatestNote() {
        const Story story;
        story.say(u"LATER they are enemies."_s, 1);
        story.say(u"They meet."_s, 0);
        QCOMPARE(story.kept().note, u"They meet."_s);
        // The same passage read again: its words now.
        story.say(u"They meet at sea."_s, 0);
        QCOMPARE(story.kept().note, u"They meet at sea."_s);
        story.say({}, 0);
        QCOMPARE(story.kept().note, u"They meet at sea."_s);
    }
    // What another computer tells, taken in by keepTold.
    void whatIsToldFromElsewhereKeepsItsPlaceToo() {
        const Story story;
        story.say({}, 0);
        Graph graph(*story.library);
        const GraphTold told{.source = story.mara,
                             .target = story.tobin,
                             .kind = u"knows"_s,
                             .note = u"LATER they are enemies."_s,
                             .learned = story.at(1),
                             .anchor = {},
                             .noted = {}};
        QVERIFY(graph.keepTold(told));
        QCOMPARE(story.toldIn(0), QString());
        QCOMPARE(story.toldIn(1), u"LATER they are enemies."_s);
        QVERIFY(!graph.keepTold(told));
    }
    // Two computers' words in a shared log, folded: the note goes with the
    // place, in whatever order they were written.
    void theLogsNoteIsThatOfItsPlace_data() {
        QTest::addColumn<QString>("early");
        QTest::newRow("with a note") << u"They meet."_s;
        QTest::newRow("with none") << QString();
    }
    void theLogsNoteIsThatOfItsPlace() {
        QFETCH(QString, early);
        for (const bool laterFirst : {false, true}) {
            ReducedEdge edge;
            const SpaceStamp earlier{laterFirst ? 2 : 1, u"one"_s, 1, linkText(early, 0)};
            const SpaceStamp later{laterFirst ? 1 : 2, u"two"_s, 1, linkText(u"LATER they are enemies."_s, 1)};
            edge.said = {{u"link"_s, earlier}, {u"link"_s, later}};
            edge.alive = {2, u"one"_s, 1, {}};
            EdgeNotes::settle(edge);
            QCOMPARE(edge.learned.place.section, 0);
            QCOMPARE(edge.note.value, early);
        }
    }
    // The window, a command, a tool and a plugin read a book's graph, a thing
    // and its relations alike: the latest note up to the reader's place (#347).
    void aLaterPassagesNoteIsToldOnceReached() {
        const Story story;
        story.say(u"They are friends."_s, 0);
        story.say(u"LATER they are enemies."_s, 1);
        QCOMPARE(story.everywhere(), QStringList(5, u"They are friends."_s));
        story.readTo(story.book, 1);
        QCOMPARE(story.everywhere(), QStringList(5, u"LATER they are enemies."_s));
        // Asked up to an earlier place, the note of that place.
        const QJsonObject shown =
            GraphOps::show(Graph::ofReader(*story.library, story.book), story.book, {}, GraphPlace{story.book, 0, 0.9}, 50, false);
        QCOMPARE(noteOf(shown), u"They are friends."_s);
    }
    void anotherBooksNoteWaitsForItsPlace() {
        Story story;
        const qint64 other = story.another();
        story.say({}, 0);
        Graph(*story.library).link(story.mara, story.tobin, u"knows"_s, u"LATER from the sequel."_s, GraphPlace{other, 1, 0.5});
        // Never opened, it has no spoilers in the window's graph of everything,
        // as the rest of it; beside the book being read, and to any command or
        // tool, it says nothing.
        QCOMPARE(story.everywhere(), (QStringList{{}, u"LATER from the sequel."_s, {}, {}, {}}));
        story.readTo(other, 0);
        QCOMPARE(story.everywhere(), QStringList(5, QString()));
        story.readTo(other, 1);
        QCOMPARE(story.everywhere(), QStringList(5, u"LATER from the sequel."_s));
    }
    // As an Omabook from before places were kept writes it: another book's
    // note with none.
    void aNoteKeptWithNoPlaceWaitsForItsBooksEnd() {
        Story story;
        const qint64 other = story.another();
        story.say({}, 0);
        QVERIFY(ChangeLog::exec(*story.library, u"UPDATE graph_edges SET notes = ?"_s,
                                {EdgeNotes::json({{u"books:"_s + Spaces::bookId(*story.library, other), u"LATER from the sequel."_s}})}));
        story.readTo(other, 1);
        QCOMPARE(story.everywhere(), QStringList(5, QString()));
        QVERIFY(story.library->setReading(other, u"read"_s, 0, {}));
        QCOMPARE(story.everywhere(), QStringList(5, u"LATER from the sequel."_s));
    }
    void aNoteByHandReplacesNothingEarlier() {
        const Story story;
        story.say(u"They are friends."_s, 0);
        story.readTo(story.book, 1);
        // At no place, of no tenant: the whole graph, as the library's one.
        Graph(*story.library).link(story.mara, story.tobin, u"knows"_s, u"LATER by hand."_s);
        QCOMPARE(story.kept().note, u"They are friends."_s);
        QCOMPARE(story.toldIn(0), u"They are friends."_s);
        QCOMPARE(story.toldIn(1), u"LATER by hand."_s);
    }
    void twoThingsMadeOneKeepThePlaces() {
        const Story story;
        const qint64 twin = Graph(*story.library).upsert({}, u"character"_s, u"Toby"_s, {}, {}, story.at(0));
        story.say(u"They are friends."_s, 0);
        Graph(*story.library).link(story.mara, twin, u"knows"_s, u"LATER they are enemies."_s, story.at(1));
        QVERIFY(Graph(*story.library).merge(story.tobin, twin));
        QCOMPARE(story.toldIn(0), u"They are friends."_s);
        QCOMPARE(story.toldIn(1), u"LATER they are enemies."_s);
    }
    void aCopiedWorldKeepsThePlaces() {
        const Story story;
        story.say(u"They are friends."_s, 0);
        story.say(u"LATER they are enemies."_s, 1);
        QVERIFY(Graph::ofReader(*story.library, story.book).copyScope({}, u"world:1"_s));
        const auto told = [&] {
            const GraphView view = Graph::ofScope(*story.library, u"world:1"_s).whole(u"world:1"_s);
            for (const GraphEdge &edge : view.edges)
                if (edge.kind == "knows"_L1)
                    return edge.note;
            return u"-"_s;
        };
        QCOMPARE(told(), u"They are friends."_s);
        story.readTo(story.book, 1);
        QCOMPARE(told(), u"LATER they are enemies."_s);
    }
    void theChronologyTellsTheNoteReached() {
        const Story story;
        Graph graph(*story.library);
        const qint64 first = graph.upsert({}, u"event"_s, u"The meeting"_s, {}, {}, story.at(0));
        const qint64 second = graph.upsert({}, u"event"_s, u"The storm"_s, {}, {}, story.at(0));
        graph.link(first, second, u"before"_s, u"A day before."_s, story.at(0));
        graph.link(first, second, u"before"_s, u"LATER it was a year."_s, story.at(1));
        const auto told = [&] {
            const auto known =
                Chronology::of(Graph::ofReader(*story.library, story.book), first, GraphContext::readerKnows(*story.library));
            return known && !known->order.isEmpty() ? known->order.first().note : u"-"_s;
        };
        QCOMPARE(told(), u"A day before."_s);
        story.readTo(story.book, 1);
        QCOMPARE(told(), u"LATER it was a year."_s);
    }
    // Another computer, which has only this one's log, keeps each note's place.
    void thePlacesTravelWithTheNotes() {
        const Story story;
        story.say(u"They are friends."_s, 0);
        story.say(u"LATER they are enemies."_s, 1);
        ChangeLog::reconcile(*story.library);
        Library there(story.dir.filePath(u"There"_s));
        QVERIFY(there.open());
        QVERIFY(SpaceReplay::apply(there, SpaceReplay::operations(*story.library)));
        const qint64 book = there.books().value(0).id;
        const Graph graph(there);
        const qint64 mara = graph.named({}, u"character"_s, u"Mara"_s);
        const auto told = [&](int section) {
            QList<GraphEdge> edges = graph.relationsFrom(mara);
            graph.knowing([&](const GraphPlace &at) { return at.section <= section; }).told(edges);
            return edges.value(0).note;
        };
        QCOMPARE(told(0), u"They are friends."_s);
        QCOMPARE(told(1), u"LATER they are enemies."_s);
        QVERIFY(book > 0);
    }
    // A published or shared collection carries a relation's own note and
    // nothing that other books or tenants noted of it, and none of no sure place.
    void whatIsSharedCarriesNoOtherNote() {
        Story story;
        const qint64 other = story.another();
        const qint64 shelf = story.library->addCollection(u"Shared"_s).value_or(0);
        QVERIFY(shelf > 0 && story.library->putInCollection(shelf, story.book, true));
        story.say(u"They are friends."_s, 0);
        story.say(u"LATER they are enemies."_s, 1);
        Graph(*story.library).link(story.mara, story.tobin, u"knows"_s, u"LATER from the sequel."_s, GraphPlace{other, 0, 0.5});
        ChangeLog::reconcile(*story.library);
        const auto said = [&] {
            const auto ops = PublishedSpace::operations(*story.library, shelf, {.graph = true}, u"published:test"_s);
            QStringList links;
            for (const SpaceOperation &op : ops.value_or(QList<SpaceOperation>()))
                if (op.entity == "edge"_L1)
                    links << op.value;
            return links.join(u'\n');
        };
        QVERIFY(said().contains(u"They are friends."_s));
        QVERIFY(!said().contains(u"LATER"_s));
        // Listed as from before places were kept, its book not read that far.
        QVERIFY(ChangeLog::exec(*story.library, u"INSERT INTO unplaced_notes (note, section, fraction) VALUES (?, 1, 1.0)"_s,
                                {u"They are friends."_s}));
        QVERIFY(said().contains(u"knows"_s));
        QVERIFY(!said().contains(u"They are friends."_s));
        story.readTo(story.book, 2);
        QVERIFY(said().contains(u"They are friends."_s));
    }
    // A graph from before: which of its notes were learned where they are kept
    // can't be told, so a model is told one only from where the graph had been
    // built to. Nothing is thrown away.
    void aNoteFromBeforeWaitsForAllThatWasBuilt() {
        Story story;
        story.say(u"LATER they are enemies."_s, 0);
        story.library->setNotes(story.book, u"graph"_s, {.place = {.section = 1, .fraction = 1.0}, .text = u"built"_s, .updated = 0});
        // As the Omabook before this one left it, which kept no note's place.
        QVERIFY(ChangeLog::exec(*story.library, u"UPDATE graph_edges SET notes = ''"_s));
        QVERIFY(ChangeLog::exec(*story.library, u"DROP TABLE IF EXISTS unplaced_notes"_s));
        QVERIFY(ChangeLog::exec(*story.library, u"PRAGMA user_version = %1"_s.arg(LibraryMigrations::currentFormat() - 1)));
        story.library.reset();
        story.open();
        QCOMPARE(story.kept().note, u"LATER they are enemies."_s);
        QCOMPARE(story.toldIn(0), QString());
        // The relation itself is told.
        QCOMPARE(GraphContext::story(Graph(*story.library), story.book, GraphPlace{story.book, 0, 1.0}).edges.size(), 1);
        QCOMPARE(story.toldIn(1), u"LATER they are enemies."_s);
        // What is learned from now on is kept with its place.
        story.say(u"They meet."_s, 0);
        QCOMPARE(story.toldIn(0), u"They meet."_s);
    }
};

QTEST_MAIN(GraphNotePlaceTests)
#include "graphnoteplace_tests.moc"
