// A relation of the knowledge graph written by hand in a tenant (#109),
// carried between two computers by a sync with its tenant and note (#306);
// and a relation taken away and written again, which the change log brings
// back on every computer (#306).

#include <QTemporaryDir>
#include <QtTest>

#include "changelog.h"
#include "fixtures.h"
#include "graph.h"
#include "library.h"
#include "spacereplay.h"
#include "spaces.h"
#include "sync.h"
#include "tenancy.h"

namespace {

// Two libraries that are two computers, with the same book in the top-level
// collections Fiction and Study, and two things met in it that both have.
struct TwoTenants {
    QTemporaryDir dir;
    QString ssh;
    Library here, there;

    TwoTenants() : ssh(Fixtures::standInSsh(dir.path(), OMABOOK_BINARY)), here(dir.filePath("Here")), there(dir.filePath("There")) {}

    bool open() {
        if (!here.open() || !there.open() || !Fixtures::epub(dir.filePath("book.epub"), "The Ash and the Mists"))
            return false;
        const qint64 book = here.add(dir.filePath("book.epub")).id;
        if (book == 0 || there.add(dir.filePath("book.epub")).id == 0)
            return false;
        for (const char *name : {"Fiction", "Study"}) {
            const auto collection = here.addCollection(name);
            if (!collection || !here.putInCollection(*collection, book, true))
                return false;
        }
        Graph graph(here);
        return graph.upsert({}, "theme", "Inheritance", {}, {}, GraphPlace{book, 1, 0.2}) > 0
               && graph.upsert({}, "character", "Aldo", {}, {}, GraphPlace{book, 1, 0.3}) > 0;
    }
    SyncSummary sync() { return syncLibrary(here, Remote("laptop:" + dir.filePath("There"), {ssh})); }
};

// The graph of a tenant of `library`, by its collection's name.
[[nodiscard]] Graph tenantGraph(const Library &library, const QString &collection) {
    const auto found = library.collectionNamed(collection);
    return Graph::forTenant(library, Tenant::ofCollection(found ? Spaces::collectionId(library, found->id) : QString()));
}

[[nodiscard]] qint64 themeIn(const Library &library) { return Graph(library).named({}, "theme", "Inheritance"); }
[[nodiscard]] qint64 aldoIn(const Library &library) { return Graph(library).named({}, "character", "Aldo"); }

[[nodiscard]] qint64 relate(const Library &library, const QString &collection, const QString &note) {
    Graph graph = collection.isEmpty() ? Graph(library) : tenantGraph(library, collection);
    return graph.link(aldoIn(library), themeIn(library), "heir of", note);
}

// The note of the relation as a tenant reads it, "-" where it doesn't see it.
[[nodiscard]] QString noteIn(const Library &library, const QString &collection) {
    const Graph graph = tenantGraph(library, collection);
    for (const GraphEdge &edge : graph.around(aldoIn(library), 1, 100).edges)
        if (edge.kind == "heir of")
            return edge.note;
    return "-";
}

[[nodiscard]] bool related(const Library &library) {
    return std::ranges::any_of(Graph(library).around(aldoIn(library), 1, 100).edges,
                               [](const GraphEdge &edge) { return edge.kind == "heir of"; });
}

// What a computer that has nothing but this one's log makes of it.
struct Replayed {
    QTemporaryDir dir;
    Library library{dir.filePath("Library")};

    bool of(const Library &from) { return library.open() && SpaceReplay::apply(library, SpaceReplay::operations(from)); }
};

} // namespace

class TenantRelationTests : public QObject {
    Q_OBJECT

private slots:
    void aRelationWrittenInATenantStaysThereOnTheOtherComputer_data() {
        QTest::addColumn<bool>("writtenHere");
        QTest::newRow("written on the computer that syncs") << true;
        QTest::newRow("written on the computer asked") << false;
    }
    void aRelationWrittenInATenantStaysThereOnTheOtherComputer() {
        QFETCH(const bool, writtenHere);
        TwoTenants two;
        QVERIFY(two.open());
        QVERIFY(two.sync().problems.isEmpty());
        Library &written = writtenHere ? two.here : two.there;
        Library &other = writtenHere ? two.there : two.here;
        QVERIFY(relate(written, "Fiction", "Named in the will.") > 0);
        const SyncSummary summary = two.sync();
        QVERIFY2(summary.problems.isEmpty(), qPrintable(summary.problems.join('\n')));
        for (int round = 0; round < 2; ++round) {
            for (const Library *library : {&written, &other}) {
                ChangeLog::reconcile(*library);
                QCOMPARE(noteIn(*library, "Fiction"), QString("Named in the will."));
                QCOMPARE(noteIn(*library, "Study"), QString("-"));
            }
            const SyncSummary again = two.sync();
            QVERIFY2(again.problems.isEmpty(), qPrintable(again.problems.join('\n')));
            QCOMPARE(again.graphTaken, 0);
            QCOMPARE(again.graphSent, 0);
        }
        Replayed third;
        QVERIFY(third.of(other));
        QCOMPARE(noteIn(third.library, "Fiction"), QString("Named in the will."));
        QCOMPARE(noteIn(third.library, "Study"), QString("-"));
    }

    void eachComputersTenantKeepsItsNote() {
        TwoTenants two;
        QVERIFY(two.open());
        QVERIFY(two.sync().problems.isEmpty());
        QVERIFY(relate(two.here, "Fiction", "Named in the will.") > 0);
        QVERIFY(relate(two.there, "Study", "A figure of succession.") > 0);
        QVERIFY(two.sync().problems.isEmpty());
        for (const Library *library : {&two.here, &two.there}) {
            QCOMPARE(noteIn(*library, "Fiction"), QString("Named in the will."));
            QCOMPARE(noteIn(*library, "Study"), QString("A figure of succession."));
        }
        // Changed in one tenant there, then in the other here, before either
        // heard of it: each note's later word stands, not the older one the
        // other change carried along.
        QVERIFY(relate(two.there, "Fiction", "Struck from the will.") > 0);
        QVERIFY(relate(two.here, "Study", "Succession, again.") > 0);
        for (int round = 0; round < 2; ++round) {
            const SyncSummary summary = two.sync();
            QVERIFY2(summary.problems.isEmpty(), qPrintable(summary.problems.join('\n')));
            for (const Library *library : {&two.here, &two.there}) {
                QCOMPARE(noteIn(*library, "Fiction"), QString("Struck from the will."));
                QCOMPARE(noteIn(*library, "Study"), QString("Succession, again."));
            }
        }
        Replayed third;
        QVERIFY(third.of(two.here));
        QCOMPARE(noteIn(third.library, "Fiction"), QString("Struck from the will."));
        QCOMPARE(noteIn(third.library, "Study"), QString("Succession, again."));
    }

    // An author is made of the books on each computer: one the other computer
    // hasn't made yet is made for a relation written by hand, as it is for a
    // name given by hand (#305).
    void aRelationWithAnAuthorNotYetMadeThereArrives() {
        TwoTenants two;
        QVERIFY(two.open());
        QVERIFY(Graph(two.here).bookNode(two.here.books().first().id) > 0);
        QVERIFY(two.sync().problems.isEmpty());
        const QString author = two.here.books().first().meta.authors.value(0);
        QCOMPARE(Graph(two.there).named({}, "author", author), 0);
        const qint64 writer = Graph(two.here).named({}, "author", author);
        QVERIFY(writer > 0);
        QVERIFY(tenantGraph(two.here, "Fiction").link(writer, themeIn(two.here), "returns to", "In every book.") > 0);
        const SyncSummary summary = two.sync();
        QVERIFY2(summary.problems.isEmpty(), qPrintable(summary.problems.join('\n')));
        const qint64 there = Graph(two.there).named({}, "author", author);
        QVERIFY(there > 0);
        const auto noted = [&](const QString &collection) -> QString {
            for (const GraphEdge &edge : tenantGraph(two.there, collection).around(themeIn(two.there), 1, 100).edges)
                if (edge.kind == "returns to" && edge.source == there)
                    return edge.note;
            return "-";
        };
        QCOMPARE(noted("Fiction"), QString("In every book."));
        QCOMPARE(noted("Study"), QString("-"));
        const SyncSummary again = two.sync();
        QVERIFY2(again.problems.isEmpty(), qPrintable(again.problems.join('\n')));
        QCOMPARE(again.graphTaken, 0);
        QCOMPARE(again.graphSent, 0);
    }

    // An Omabook from before #306 made the relation with no tenant and no
    // note, and said so in its log: the next sync after updating puts both right.
    void aRelationTakenInBeforeGetsItsTenantAndNoteAtTheNextSync() {
        TwoTenants two;
        QVERIFY(two.open());
        QVERIFY(two.sync().problems.isEmpty());
        QVERIFY(relate(two.here, "Fiction", "Named in the will.") > 0);
        QTest::qWait(1100);
        QVERIFY(relate(two.there, {}, {}) > 0);
        QCOMPARE(noteIn(two.there, "Study"), QString());
        QVERIFY(two.sync().problems.isEmpty());
        for (const Library *library : {&two.here, &two.there}) {
            QCOMPARE(noteIn(*library, "Fiction"), QString("Named in the will."));
            QCOMPARE(noteIn(*library, "Study"), QString("-"));
        }
    }

    void aRelationWrittenAgainIsBackOnEveryComputer_data() {
        QTest::addColumn<QString>("tenant");
        QTest::newRow("of no tenant") << QString();
        QTest::newRow("by hand in a tenant") << QString("Fiction");
    }
    void aRelationWrittenAgainIsBackOnEveryComputer() {
        QFETCH(const QString, tenant);
        TwoTenants two;
        QVERIFY(two.open());
        QVERIFY(two.sync().problems.isEmpty());
        // Written, taken away and written again, twice over, as the very same.
        for (int round = 0; round < 2; ++round) {
            const qint64 written = relate(two.here, tenant, "Named in the will.");
            QVERIFY(written > 0);
            Replayed back;
            QVERIFY(back.of(two.here));
            QVERIFY(related(back.library));
            QCOMPARE(noteIn(back.library, "Fiction"), QString("Named in the will."));
            QVERIFY(Graph(two.here).unlink(written));
            Replayed gone;
            QVERIFY(gone.of(two.here));
            QVERIFY(!related(gone.library));
        }
        QVERIFY(relate(two.here, tenant, "Named in the will.") > 0);
        QVERIFY(two.sync().problems.isEmpty());
        QVERIFY(related(two.there));
        QCOMPARE(noteIn(two.there, "Fiction"), QString("Named in the will."));
    }

    // What was noted before it was taken away doesn't come back with it.
    void aNoteTakenAwayWithItsRelationStaysGone() {
        TwoTenants two;
        QVERIFY(two.open());
        const qint64 written = relate(two.here, "Fiction", "Named in the will.");
        QVERIFY(written > 0 && Graph(two.here).unlink(written));
        QVERIFY(relate(two.here, "Study", {}) > 0);
        Replayed third;
        QVERIFY(third.of(two.here));
        QCOMPARE(noteIn(third.library, "Study"), QString());
        QCOMPARE(noteIn(third.library, "Fiction"), QString("-"));
    }

    // Still here on a computer that didn't take it away, a relation is not
    // said again just because that computer reads its whole graph into the log.
    void aRelationTakenAwayElsewhereIsNotBroughtBackByReadingTheGraph() {
        TwoTenants two;
        QVERIFY(two.open());
        QVERIFY(relate(two.here, {}, {}) > 0);
        QVERIFY(two.sync().problems.isEmpty());
        QVERIFY(related(two.there));
        const GraphView view = Graph(two.here).around(aldoIn(two.here), 1, 100);
        QCOMPARE(view.edges.size(), 1);
        QVERIFY(Graph(two.here).unlink(view.edges.first().id));
        QVERIFY(two.sync().problems.isEmpty());
        ChangeLog::writeBaseline(two.there);
        Replayed third;
        QVERIFY(third.of(two.there));
        QVERIFY(!related(third.library));
    }

    // Each passage's note travels with the place it was said at (#347).
    void aSyncCarriesEachNotesPlace() {
        TwoTenants two;
        QVERIFY(two.open());
        QVERIFY(two.sync().problems.isEmpty());
        const qint64 book = two.here.books().first().id;
        Graph graph(two.here);
        for (const auto &[note, section] : {std::pair{"Named in the will.", 1}, std::pair{"Struck from it later.", 3}})
            QVERIFY(graph.link(aldoIn(two.here), themeIn(two.here), "heir of", note, GraphPlace{book, section, 0.5}) > 0);
        const SyncSummary summary = two.sync();
        QVERIFY2(summary.problems.isEmpty(), qPrintable(summary.problems.join('\n')));
        const qint64 there = two.there.books().first().id;
        for (const auto &[section, note] : {std::pair{2, "Named in the will."}, std::pair{4, "Struck from it later."}}) {
            QVERIFY(two.there.setProgress(there, {.place = {.section = section, .fraction = 0.0}, .percent = 10 * section, .updated = 0}));
            QCOMPARE(noteIn(two.there, "Fiction"), QString(note));
        }
        const SyncSummary again = two.sync();
        QVERIFY2(again.problems.isEmpty(), qPrintable(again.problems.join('\n')));
        QCOMPARE(again.graphTaken, 0);
        QCOMPARE(again.graphSent, 0);
    }

    // The same of a fact (#176): said again it is back, and taken away again it goes.
    void aFactTakenAwayAgainStaysAway() {
        TwoTenants two;
        QVERIFY(two.open());
        Graph graph(two.here);
        for (int round = 0; round < 2; ++round) {
            const qint64 fact = graph.learn(themeIn(two.here), "alias", "The Bequest");
            QVERIFY(fact > 0);
            QVERIFY(graph.forgetFact(fact));
        }
        Replayed third;
        QVERIFY(third.of(two.here));
        QVERIFY(!std::ranges::contains(Graph(third.library).facts(themeIn(third.library)), QString("The Bequest"), &GraphFact::value));
    }
};

QTEST_GUILESS_MAIN(TenantRelationTests)
#include "tenantrelations_tests.moc"
