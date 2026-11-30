// A relation's note is told no earlier than it was learned (#341): said again
// further on in its book, the relation keeps the note of the place it was
// learned at, here and from another computer.

#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include "changelog.h"
#include "edgenotes.h"
#include "fixtures.h"
#include "graph.h"
#include "graphcontext.h"
#include "library.h"
#include "librarymigrations.h"

using namespace Qt::StringLiterals;

namespace {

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
        QVERIFY(!graph.keepTold(told));
        QCOMPARE(story.toldIn(0), QString());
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
    // A graph from before: which of its notes were learned where they are kept
    // can't be told, so a model is told one only from where the graph had been
    // built to. Nothing is thrown away.
    void aNoteFromBeforeWaitsForAllThatWasBuilt() {
        Story story;
        story.say(u"LATER they are enemies."_s, 0);
        story.library->setNotes(story.book, u"graph"_s, {.place = {.section = 1, .fraction = 1.0}, .text = u"built"_s, .updated = 0});
        // As the Omabook before this one left it.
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

QTEST_GUILESS_MAIN(GraphNotePlaceTests)
#include "graphnoteplace_tests.moc"
