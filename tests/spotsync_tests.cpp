// Spots between one's own computers (#396): the tree of spots and where each
// paper copy stands travel in the personal space's change log, a move made on
// either computer reaches the other, and no spot, nor its name, is in a space
// that is shared or published. A spot renamed, moved or removed reaches the
// other too, also where the two changed the tree while apart (#397). As an agent meets it: the tools of two
// computers and `omabook sync` between them; the spaces as the library has them.

#include <QDir>
#include <QTemporaryDir>
#include <QtTest>
#include <algorithm>

#include "fixtures.h"
#include "library.h"
#include "mcpharness.h"
#include "papercopies.h"
#include "publishedspace.h"
#include "replication.h"
#include "sharedspace.h"
#include "sharedspaces.h"
#include "spaceparts.h"
#include "spots.h"

using McpHarness::Machine;
using McpHarness::Server;
using namespace Qt::StringLiterals;

namespace {

// Two computers of one person. The desk's ssh reaches the laptop: this
// build's omabook, in a home of its own.
struct TwoComputers {
    TwoComputers() { desk.program("ssh", "exec '" + Fixtures::standInSsh(laptop.dir.path(), OMABOOK_BINARY).toUtf8() + "' \"$@\"\n"); }
    // A sync from the desk; what it said when it went wrong.
    [[nodiscard]] QString sync() const {
        const Machine::Ran ran = desk.omabook({"sync", "laptop:" + laptop.library, "--library", desk.library});
        return ran.code == 0 ? QString() : ran.output + ran.errors;
    }
    Machine desk, laptop;
};

// A book with no file and no copy, by its title.
[[nodiscard]] qint64 wished(Server &server, const QString &title) {
    return server.data("book_add_entry", {{"title", title}, {"authors", QJsonArray{"Ann Writer"}}, {"paper", false}})
        .value("id")
        .toInteger();
}

// The paths of the spots there are, in order.
[[nodiscard]] QStringList paths(Server &server) {
    QStringList found;
    for (const QJsonValue &spot : server.data("spots_list").value("spots").toArray())
        found << spot.toObject().value("path").toString();
    return found;
}

// Of each of a book's copies what it is called and where it stands.
[[nodiscard]] QStringList standing(Server &server, qint64 book) {
    QStringList lines;
    for (const QJsonValue &listed : server.data("copies_list", {{"book", book}}).value("copies").toArray())
        lines << listed.toObject().value("name").toString() + u": "_s + listed.toObject().value("spot_path").toString();
    return lines;
}

[[nodiscard]] qint64 copyOf(Server &server, qint64 book) {
    return server.data("copies_list", {{"book", book}}).value("copies").toArray().first().toObject().value("id").toInteger();
}

// Whether any of the operations is of a spot, or says one of `words`.
[[nodiscard]] bool speaksOfSpots(const QList<SpaceOperation> &ops, const QStringList &words) {
    return std::ranges::any_of(ops, [&words](const SpaceOperation &op) {
        return op.entity == "spot" || op.field == "spot"
               || std::ranges::any_of(words, [&op](const QString &word) { return op.id.contains(word) || op.value.contains(word); });
    });
}

} // namespace

class SpotSyncTests : public QObject {
    Q_OBJECT

private slots:
    // The spots made on one computer are on the other, and so is where a copy
    // stands; a spot added and a copy moved there come back; and a sync with
    // nothing new to bring leaves both as they are.
    void spotsAndWhereACopyStandsTravel() {
        const TwoComputers two;
        qint64 mine = 0, theirs = 0;
        {
            Server here(two.desk), there(two.laptop);
            mine = wished(here, "On Two Shelves");
            theirs = wished(there, "On Two Shelves");
            QVERIFY(mine > 0 && theirs > 0);
            here.data("spot_add", {{"name", "Study > Left cabinet > Row 2"}});
            here.data("copy_add", {{"book", mine}, {"spot", "Row 2"}});
            here.data("copy_add", {{"book", mine}, {"note", "signed"}});
            QVERIFY2(here.noise().isEmpty() && there.noise().isEmpty(), qPrintable((here.noise() + there.noise()).join('\n')));
        }
        QCOMPARE(two.sync(), QString());
        const QStringList tree{"Study", "Study › Left cabinet", "Study › Left cabinet › Row 2"};
        {
            Server there(two.laptop);
            QCOMPARE(paths(there), tree);
            QCOMPARE(standing(there, theirs), (QStringList{"Row 2: Study › Left cabinet › Row 2", "signed: "}));
            // There: a spot of its own, and the first copy moved into it.
            there.data("spot_add", {{"name", "Box"}, {"in", "Left cabinet"}});
            there.data("copy_set", {{"copy", copyOf(there, theirs)}, {"spot", "Study > Left cabinet > Box"}});
            QVERIFY2(there.noise().isEmpty(), qPrintable(there.noise().join('\n')));
        }
        // Now, and after a sync that has nothing new to bring.
        for (int sync = 0; sync < 2; ++sync) {
            QCOMPARE(two.sync(), QString());
            Server here(two.desk), there(two.laptop);
            for (Server *server : {&here, &there})
                QCOMPARE(paths(*server),
                         (QStringList{"Study", "Study › Left cabinet", "Study › Left cabinet › Box", "Study › Left cabinet › Row 2"}));
            QCOMPARE(standing(here, mine), (QStringList{"Box: Study › Left cabinet › Box", "signed: "}));
            QCOMPARE(standing(there, theirs), (QStringList{"Box: Study › Left cabinet › Box", "signed: "}));
        }
    }

    // A spot renamed, moved and removed on one computer is so on the other.
    // A copy the other put meanwhile in a spot since removed stands in the
    // spot above it, there as here; and the copies of a spot removed there
    // stand in the spot above it here too. No copy is lost on either.
    void renamedMovedAndRemovedSpotsTravel() {
        const TwoComputers two;
        qint64 mine = 0, theirs = 0;
        {
            Server here(two.desk), there(two.laptop);
            mine = wished(here, "Moving House");
            theirs = wished(there, "Moving House");
            here.data("spot_add", {{"name", "Study > Left cabinet > Row 2"}});
            here.data("spot_add", {{"name", "Attic"}});
            here.data("copy_add", {{"book", mine}, {"spot", "Row 2"}});
            QVERIFY2(here.noise().isEmpty() && there.noise().isEmpty(), qPrintable((here.noise() + there.noise()).join('\n')));
        }
        QCOMPARE(two.sync(), QString());
        {
            // Here the cabinet is renamed and taken to the attic, and the study removed; there, meanwhile, a copy is put in the study.
            Server here(two.desk), there(two.laptop);
            here.data("spot_rename", {{"spot", "Left cabinet"}, {"name", "Glass cabinet"}});
            here.data("spot_move", {{"spot", "Glass cabinet"}, {"in", "Attic"}});
            here.data("spot_remove", {{"spot", "Study"}});
            there.data("copy_add", {{"book", theirs}, {"note", "signed"}, {"spot", "Study"}});
            QVERIFY2(here.noise().isEmpty() && there.noise().isEmpty(), qPrintable((here.noise() + there.noise()).join('\n')));
        }
        const QStringList tree{"Attic", "Attic › Glass cabinet", "Attic › Glass cabinet › Row 2"};
        for (int sync = 0; sync < 2; ++sync) {
            QCOMPARE(two.sync(), QString());
            Server here(two.desk), there(two.laptop);
            for (Server *server : {&here, &there})
                QCOMPARE(paths(*server), tree);
            QCOMPARE(standing(here, mine), (QStringList{"Row 2: Attic › Glass cabinet › Row 2", "signed: "}));
            QCOMPARE(standing(there, theirs), (QStringList{"Row 2: Attic › Glass cabinet › Row 2", "signed: "}));
        }
        {
            Server there(two.laptop);
            there.data("spot_remove", {{"spot", "Row 2"}});
            QVERIFY2(there.noise().isEmpty(), qPrintable(there.noise().join('\n')));
        }
        QCOMPARE(two.sync(), QString());
        Server here(two.desk);
        QCOMPARE(paths(here), (QStringList{"Attic", "Attic › Glass cabinet"}));
        QCOMPARE(standing(here, mine), (QStringList{"Glass cabinet: Attic › Glass cabinet", "signed: "}));
        QVERIFY2(here.noise().isEmpty(), qPrintable(here.noise().join('\n')));
    }

    // Two computers apart can each move a spot into the other's (#396 reads
    // such a tree to a finite path): the spots are still listed, each once,
    // and a move to the top on either puts the tree right on both.
    void spotsMovedIntoEachOtherApartArePutRightByAMove() {
        const TwoComputers two;
        {
            // The laptop's library is made by its first use.
            Server here(two.desk), there(two.laptop);
            here.data("spot_add", {{"name", "Attic"}});
            here.data("spot_add", {{"name", "Hall"}});
        }
        QCOMPARE(two.sync(), QString());
        {
            Server here(two.desk), there(two.laptop);
            here.data("spot_move", {{"spot", "Attic"}, {"in", "Hall"}});
            there.data("spot_move", {{"spot", "Hall"}, {"in", "Attic"}});
            QVERIFY2(here.noise().isEmpty() && there.noise().isEmpty(), qPrintable((here.noise() + there.noise()).join('\n')));
        }
        QCOMPARE(two.sync(), QString());
        {
            Server here(two.desk);
            QCOMPARE(paths(here).size(), 2);
            const QJsonArray listed = here.data("spots_list").value("spots").toArray();
            here.data("spot_move", {{"spot", listed.first().toObject().value("id").toString()}});
            QVERIFY2(here.noise().isEmpty(), qPrintable(here.noise().join('\n')));
        }
        QCOMPARE(two.sync(), QString());
        Server here(two.desk), there(two.laptop);
        QCOMPARE(paths(here).size(), 2);
        QCOMPARE(paths(there), paths(here));
        QVERIFY2(paths(here).first() == "Attic" || paths(here).first() == "Hall", qPrintable(paths(here).join(", ")));
    }

    // Spots are one's own: with every part of a published space on, and in a
    // space shared with others, there is no spot, nor where a copy stands.
    void spotsGoIntoNoPublishedOrSharedSpace() {
        QTemporaryDir dir;
        Library library(dir.filePath("ada/Library"));
        library.usePersonFile(dir.filePath("ada/home/omabook/person.key"));
        QVERIFY(library.open());
        BookMeta meta;
        meta.title = "On My Own Shelf";
        meta.authors = {"Ann Writer"};
        const qint64 book = library.addEntry(meta, true).id;
        const auto spot = Spots::add(library, "Zolder > Doos van opa");
        QVERIFY2(spot, qPrintable(Fixtures::whyNot(spot)));
        const PaperCopy copy = PaperCopies::of(library, book).value(0);
        QVERIFY(PaperCopies::change(library, copy.id, {.spot = spot->id}));
        const QStringList words{"Zolder", "Doos van opa", spot->id};
        QVERIFY(speaksOfSpots(Replication::operations(library), words));
        const auto shelf = library.addCollection("Our books");
        QVERIFY(shelf && library.putInCollection(*shelf, book, true));

        const PublishedSpace::Parts everything = SpaceParts::Parts::fromNames(SpaceParts::names());
        const auto published = PublishedSpace::operations(library, *shelf, everything, "published:test");
        QVERIFY2(published, qPrintable(Fixtures::whyNot(published)));
        QVERIFY(std::ranges::any_of(*published, [](const SpaceOperation &op) { return op.value == "On My Own Shelf"; }));
        QVERIFY(!speaksOfSpots(*published, words));

        const QString folder = dir.filePath("Share");
        QVERIFY(QDir().mkpath(folder));
        const auto created = SharedSpaces::create(library, "Home", SpaceParts::names(), "Our books");
        QVERIFY2(created, qPrintable(Fixtures::whyNot(created)));
        const auto synced = SharedSpaces::sync(library, created->space.space, folder);
        QVERIFY2(synced, qPrintable(Fixtures::whyNot(synced)));
        const QList<SpaceOperation> held = SharedSpace::state(library, created->space.space).accepted;
        QVERIFY(std::ranges::any_of(held, [](const SpaceOperation &op) { return op.value == "On My Own Shelf"; }));
        QVERIFY(!speaksOfSpots(held, words));
    }
};

QTEST_GUILESS_MAIN(SpotSyncTests)
#include "spotsync_tests.moc"
