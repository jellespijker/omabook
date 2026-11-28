// What is written by hand in a tenant of the knowledge graph (#109, #110),
// carried between two computers by a sync (#305): a thing's name there, what
// is said of it and the other names given it, in that tenant alone.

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
// collections Fiction and Study, and a theme met in it that both have.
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
        return Graph(here).upsert({}, "theme", "Inheritance", "Handed down.", {}, GraphPlace{book, 1, 0.2}) > 0;
    }
    SyncSummary sync() { return syncLibrary(here, Remote("laptop:" + dir.filePath("There"), {ssh})); }
};

// The graph of a tenant of `library`, by its collection's name.
[[nodiscard]] Graph tenantGraph(const Library &library, const QString &collection) {
    const auto found = library.collectionNamed(collection);
    return Graph::forTenant(library, Tenant::ofCollection(found ? Spaces::collectionId(library, found->id) : QString()));
}

// The theme, by the name the books gave it.
[[nodiscard]] qint64 themeIn(const Library &library) { return Graph(library).named({}, "theme", "Inheritance"); }

[[nodiscard]] QString nameIn(const Library &library, const QString &collection) {
    const auto node = tenantGraph(library, collection).node(themeIn(library));
    return node ? node->name : QString("-");
}

[[nodiscard]] bool rename(const Library &library, const QString &collection, const QString &name) {
    Graph graph = tenantGraph(library, collection);
    const auto node = graph.node(themeIn(library));
    return node && graph.edit(node->id, name, node->summary);
}

// Every name any tenant gave a thing by hand.
[[nodiscard]] QStringList namesGiven(const Library &library) {
    QStringList names;
    for (const GraphFact &fact : Graph(library).facts(themeIn(library)))
        if (fact.kind == "name")
            names << fact.value;
    return names;
}

} // namespace

class TenantSyncTests : public QObject {
    Q_OBJECT

private slots:
    void aRenameReachesTheOtherComputer_data() {
        QTest::addColumn<bool>("renamedHere");
        QTest::newRow("renamed on the computer that syncs") << true;
        QTest::newRow("renamed on the computer asked") << false;
    }
    void aRenameReachesTheOtherComputer() {
        QFETCH(const bool, renamedHere);
        TwoTenants two;
        QVERIFY(two.open());
        QVERIFY(two.sync().problems.isEmpty());
        Library &renamed = renamedHere ? two.here : two.there;
        Library &other = renamedHere ? two.there : two.here;
        QCOMPARE(nameIn(other, "Fiction"), QString("Inheritance"));
        QVERIFY(rename(renamed, "Fiction", "Legacy"));
        const SyncSummary summary = two.sync();
        QVERIFY2(summary.problems.isEmpty(), qPrintable(summary.problems.join('\n')));
        // Both computers, after this sync and after another: the writer keeps
        // its rename, and nothing it learned is taken back.
        for (int round = 0; round < 2; ++round) {
            for (const Library *library : {&renamed, &other}) {
                ChangeLog::reconcile(*library);
                QCOMPARE(nameIn(*library, "Fiction"), QString("Legacy"));
                QCOMPARE(nameIn(*library, "Study"), QString("Inheritance"));
                QCOMPARE(Graph(*library).node(themeIn(*library))->name, QString("Inheritance"));
            }
            const SyncSummary again = two.sync();
            QVERIFY2(again.problems.isEmpty(), qPrintable(again.problems.join('\n')));
            QCOMPARE(again.graphTaken, 0);
            QCOMPARE(again.graphSent, 0);
        }
    }

    void whatIsSaidByHandInATenantStaysThereOnTheOtherComputer() {
        TwoTenants two;
        QVERIFY(two.open());
        QVERIFY(two.sync().problems.isEmpty());
        Graph fiction = tenantGraph(two.here, "Fiction");
        QVERIFY(fiction.learn(themeIn(two.here), "summary", "What the keepers leave.") > 0);
        QVERIFY(fiction.learn(themeIn(two.here), "alias", "The Bequest") > 0);
        const SyncSummary summary = two.sync();
        QVERIFY2(summary.problems.isEmpty(), qPrintable(summary.problems.join('\n')));
        const qint64 theme = themeIn(two.there);
        const GraphNode inFiction = tenantGraph(two.there, "Fiction").node(theme).value_or(GraphNode());
        const GraphNode inStudy = tenantGraph(two.there, "Study").node(theme).value_or(GraphNode());
        QCOMPARE(inFiction.summary, QString("What the keepers leave."));
        QVERIFY(inFiction.aliases().contains("The Bequest"));
        QCOMPARE(inStudy.summary, QString("Handed down."));
        QVERIFY(!inStudy.aliases().contains("The Bequest"));
    }
    void aThingRenamedBackIsCalledSoOnBoth() {
        TwoTenants two;
        QVERIFY(two.open());
        QVERIFY(two.sync().problems.isEmpty());
        for (const char *name : {"Legacy", "Bequest", "Legacy"}) {
            QVERIFY(rename(two.here, "Fiction", name));
            QVERIFY(two.sync().problems.isEmpty());
            QCOMPARE(nameIn(two.here, "Fiction"), QString(name));
            QCOMPARE(nameIn(two.there, "Fiction"), QString(name));
        }
        // The log says so too, to a computer that has nothing but it.
        QTemporaryDir third;
        Library replayed(third.filePath("Library"));
        QVERIFY(replayed.open());
        QVERIFY(SpaceReplay::apply(replayed, SpaceReplay::operations(two.here)));
        const QStringList names = namesGiven(replayed);
        QVERIFY2(names.contains("Legacy") && names.contains("Bequest"), qPrintable(names.join(", ")));
    }

    void ofTwoRenamesTheLaterStandsOnBoth_data() { aRenameReachesTheOtherComputer_data(); }
    void ofTwoRenamesTheLaterStandsOnBoth() {
        QFETCH(const bool, renamedHere);
        TwoTenants two;
        QVERIFY(two.open());
        QVERIFY(two.sync().problems.isEmpty());
        Library &first = renamedHere ? two.here : two.there;
        Library &later = renamedHere ? two.there : two.here;
        QVERIFY(rename(first, "Fiction", "Legacy"));
        QTest::qWait(1100);
        QVERIFY(rename(later, "Fiction", "Bequest"));
        for (int round = 0; round < 2; ++round) {
            QVERIFY(two.sync().problems.isEmpty());
            QCOMPARE(nameIn(two.here, "Fiction"), QString("Bequest"));
            QCOMPARE(nameIn(two.there, "Fiction"), QString("Bequest"));
        }
    }

    // Said in one second, the later still stands, whatever the names are.
    void ofTwoRenamesAtOnceTheLaterStands() {
        TwoTenants two;
        QVERIFY(two.open());
        QVERIFY(two.sync().problems.isEmpty());
        QVERIFY(rename(two.here, "Fiction", "Zeal"));
        QVERIFY(rename(two.here, "Fiction", "Ardour"));
        QVERIFY(two.sync().problems.isEmpty());
        QCOMPARE(nameIn(two.here, "Fiction"), QString("Ardour"));
        QCOMPARE(nameIn(two.there, "Fiction"), QString("Ardour"));
    }

    // Kept anew, a fact is not taken for removed by a computer reading the log.
    void aFactSaidAgainByHandStaysInTheLog() {
        TwoTenants two;
        QVERIFY(two.open());
        Graph graph(two.here);
        QVERIFY(graph.learn(themeIn(two.here), "alias", "Heirloom") > 0);
        QVERIFY(graph.learn(themeIn(two.here), "alias", "Heirloom") > 0);
        QTemporaryDir third;
        Library replayed(third.filePath("Library"));
        QVERIFY(replayed.open());
        QVERIFY(SpaceReplay::apply(replayed, SpaceReplay::operations(two.here)));
        QVERIFY(std::ranges::contains(Graph(replayed).facts(themeIn(replayed)), QString("Heirloom"), &GraphFact::value));
    }

    // An Omabook from before #305 kept the rename in its log and made nothing
    // of it: the next sync after updating does.
    void aRenameTakenInBeforeIsShownAfterTheNextSync() {
        TwoTenants two;
        QVERIFY(two.open());
        QVERIFY(two.sync().problems.isEmpty());
        QVERIFY(rename(two.here, "Fiction", "Legacy"));
        QVERIFY(two.sync().problems.isEmpty());
        {
            const ChangeLog::Scope guard;
            ChangeLog::exec(two.there, "DELETE FROM graph_facts WHERE kind = 'name'");
            ChangeLog::exec(two.there, "DELETE FROM log_dirty");
            ChangeLog::markLogged(two.there);
        }
        QCOMPARE(nameIn(two.there, "Fiction"), QString("Inheritance"));
        QVERIFY(two.sync().problems.isEmpty());
        QCOMPARE(nameIn(two.there, "Fiction"), QString("Legacy"));
        QCOMPARE(nameIn(two.here, "Fiction"), QString("Legacy"));
    }

    // An author is made of the books on each computer, never carried by the
    // sync; what a tenant calls them is.
    void anAuthorsNameInATenantReachesTheOtherComputer() {
        TwoTenants two;
        QVERIFY(two.open());
        QVERIFY(Graph(two.here).bookNode(two.here.books().first().id) > 0);
        QVERIFY(two.sync().problems.isEmpty());
        const QString author = two.here.books().first().meta.authors.value(0);
        Graph fiction = tenantGraph(two.here, "Fiction");
        const qint64 here = Graph(two.here).named({}, "author", author);
        QVERIFY(here > 0 && fiction.edit(here, "A Pen Name", {}));
        QVERIFY(two.sync().problems.isEmpty());
        const qint64 there = Graph(two.there).named({}, "author", author);
        QVERIFY(there > 0);
        QCOMPARE(tenantGraph(two.there, "Fiction").node(there).value_or(GraphNode()).name, QString("A Pen Name"));
        QCOMPARE(tenantGraph(two.there, "Study").node(there).value_or(GraphNode()).name, author);
    }
};

QTEST_GUILESS_MAIN(TenantSyncTests)
#include "tenantsync_tests.moc"
