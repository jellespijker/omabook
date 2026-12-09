// Spots put right, and searched by (#397): a spot renamed, moved with all in
// it, or removed, what stood in it going to the spot above, through the tools
// an agent has and the command they name; and `spot:` in a search finding the
// books with a copy in a spot or in any spot inside it, in `omabook list` and
// `omabook search`, in books_search, and refused as a collection's rule.

#include <QtTest>
#include <algorithm>

#include "mcpharness.h"

using McpHarness::Machine;
using McpHarness::Server;
using namespace Qt::StringLiterals;

namespace {

// The paths of the spots there are, as the tool lists them, in its order.
[[nodiscard]] QStringList paths(Server &server) {
    QStringList found;
    for (const QJsonValue &spot : server.data("spots_list").value("spots").toArray())
        found << spot.toObject().value("path").toString();
    return found;
}

// A book with no file and no copy.
[[nodiscard]] qint64 wished(Server &server, const QString &title) {
    return server.data("book_add_entry", {{"title", title}, {"paper", false}}).value("id").toInteger();
}

// A copy of the book put in the spot words name; its number.
qint64 placed(Server &server, qint64 book, const QString &spot) {
    return server.data("copy_add", {{"book", book}, {"spot", spot}}).value("id").toInteger();
}

// Where each of a book's copies stands, as the tool lists them.
[[nodiscard]] QStringList standing(Server &server, qint64 book) {
    QStringList lines;
    for (const QJsonValue &listed : server.data("copies_list", {{"book", book}}).value("copies").toArray())
        lines << listed.toObject().value("spot_path").toString();
    return lines;
}

// The books a search finds, by their numbers: as the tool finds them.
[[nodiscard]] QList<qint64> found(Server &server, const QString &search) {
    QList<qint64> ids;
    for (const QJsonValue &book : server.data("books_search", {{"query", search}}).value("books").toArray())
        ids << book.toObject().value("id").toInteger();
    std::ranges::sort(ids);
    return ids;
}

// And as a command finds them (`list` or `search`), printed as JSON.
[[nodiscard]] QList<qint64> listed(const Machine &machine, const QString &command, const QString &search) {
    QList<qint64> ids;
    const Machine::Ran ran = machine.omabook({command, search, "--json", "--library", machine.library});
    for (const QJsonValue &book : QJsonDocument::fromJson(ran.output.toUtf8()).array())
        ids << book.toObject().value("id").toInteger();
    std::ranges::sort(ids);
    return ids;
}

// A small house: a study with a cabinet of two shelves, an attic, and a book on each shelf and in the attic.
struct House {
    explicit House(Server &server) {
        server.data("spot_add", {{"name", "Study > Left cabinet > Shelf 1"}});
        server.data("spot_add", {{"name", "Study > Left cabinet > Shelf 2"}});
        server.data("spot_add", {{"name", "Attic"}});
        optics = wished(server, "Optics");
        physics = wished(server, "Physics");
        letters = wished(server, "Letters");
        loose = wished(server, "Loose");
        placed(server, optics, "Shelf 1");
        placed(server, physics, "Shelf 2");
        placed(server, letters, "Attic");
        placed(server, loose, "");
    }
    qint64 optics = 0, physics = 0, letters = 0, loose = 0;
};

} // namespace

class SpotChangesTests : public QObject {
    Q_OBJECT

private slots:
    // A rename is one fix: the path of every spot and copy under it follows,
    // and a name that is taken there, or that is a path, is refused.
    void aRenamedSpotsPathChangesOnEveryCopyUnderIt() {
        const Machine machine;
        Server server(machine);
        const House house(server);
        const QJsonObject renamed = server.data("spot_rename", {{"spot", "Left cabinet"}, {"name", "Glass cabinet"}});
        QCOMPARE(renamed.value("path").toString(), "Study › Glass cabinet");
        QCOMPARE(standing(server, house.optics), QStringList{"Study › Glass cabinet › Shelf 1"});
        QCOMPARE(standing(server, house.physics), QStringList{"Study › Glass cabinet › Shelf 2"});
        QCOMPARE(paths(server), (QStringList{"Attic", "Study", "Study › Glass cabinet", "Study › Glass cabinet › Shelf 1",
                                             "Study › Glass cabinet › Shelf 2"}));

        QVERIFY2(server.failure("spot_rename", {{"spot", "Shelf 1"}, {"name", "shelf 2"}})
                     .contains("There is a spot Study › Glass cabinet › Shelf 2 already"),
                 "a name taken in the same spot");
        QVERIFY2(server.failure("spot_rename", {{"spot", "Shelf 1"}, {"name", "Row > 1"}}).contains("is a path"), "a path for a name");
        QVERIFY2(server.failure("spot_rename", {{"spot", "Garage"}, {"name", "Shed"}}).contains("There is no spot “Garage”"), "no spot");
        // Another case of its own name is a rename too.
        QCOMPARE(server.data("spot_rename", {{"spot", "attic"}, {"name", "ATTIC"}}).value("path").toString(), "ATTIC");

        // The command does the same.
        const Machine::Ran ran = machine.omabook({"spots", "rename", "Study", "Library room", "--library", machine.library});
        QCOMPARE(ran.code, 0);
        QCOMPARE(ran.output.trimmed(), "Renamed the spot: Library room.");
        QCOMPARE(standing(server, house.optics), QStringList{"Library room › Glass cabinet › Shelf 1"});
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // A move takes the spots and copies in it along; a spot can't be moved
    // into itself or into a spot inside it, nor where its name is taken.
    void aMovedSpotTakesWhatIsInItAlong() {
        const Machine machine;
        Server server(machine);
        const House house(server);
        QCOMPARE(server.data("spot_move", {{"spot", "Left cabinet"}, {"in", "Attic"}}).value("path").toString(), "Attic › Left cabinet");
        QCOMPARE(paths(server), (QStringList{"Attic", "Attic › Left cabinet", "Attic › Left cabinet › Shelf 1",
                                             "Attic › Left cabinet › Shelf 2", "Study"}));
        QCOMPARE(standing(server, house.physics), QStringList{"Attic › Left cabinet › Shelf 2"});

        QVERIFY2(server.failure("spot_move", {{"spot", "Attic"}, {"in", "Attic"}}).contains("Attic can't go in Attic"), "into itself");
        const QString under = server.failure("spot_move", {{"spot", "Attic"}, {"in", "Shelf 2"}});
        QVERIFY2(under.contains("Attic can't go in Attic › Left cabinet › Shelf 2, which is inside it"), qPrintable(under));
        server.data("spot_add", {{"name", "Shelf 1"}, {"in", "Study"}});
        QVERIFY2(server.failure("spot_move", {{"spot", "Left cabinet > Shelf 1"}, {"in", "Study"}})
                     .contains("There is a spot Study › Shelf 1 already"),
                 "a name taken where it goes");
        QCOMPARE(standing(server, house.optics), QStringList{"Attic › Left cabinet › Shelf 1"});

        // To the top, without "in"; and by the command, with --in or --top and never neither.
        QCOMPARE(server.data("spot_move", {{"spot", "Left cabinet"}}).value("path").toString(), "Left cabinet");
        QCOMPARE(standing(server, house.optics), QStringList{"Left cabinet › Shelf 1"});
        const Machine::Ran moved = machine.omabook({"spots", "move", "Left cabinet", "--in", "Study", "--library", machine.library});
        QCOMPARE(moved.code, 0);
        QCOMPARE(moved.output.trimmed(), "Moved the spot: Study › Left cabinet.");
        QCOMPARE(machine.omabook({"spots", "move", "Left cabinet", "--library", machine.library}).code, 1);
        const Machine::Ran loop =
            machine.omabook({"spots", "move", "Study", "--in", "Left cabinet", "--json", "--library", machine.library});
        QCOMPARE(loop.code, 1);
        QVERIFY2(loop.output.contains("\"code\": \"SpotUnderItself\""), qPrintable(loop.output));
        QCOMPARE(standing(server, house.physics), QStringList{"Study › Left cabinet › Shelf 2"});
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // Removing a spot removes no copy: its copies and the spots in it go to
    // the spot above it, or, from the top, the copies to no spot and the
    // spots to the top.
    void aRemovedSpotsCopiesAndSpotsGoToTheSpotAbove() {
        const Machine machine;
        Server server(machine);
        const House house(server);
        const qint64 cabinet = placed(server, house.loose, "Left cabinet");
        const QJsonObject removed = server.data("spot_remove", {{"spot", "Left cabinet"}});
        QCOMPARE(removed.value("path").toString(), "Study › Left cabinet");
        QCOMPARE(removed.value("into_path").toString(), "Study");
        QCOMPARE(removed.value("copies").toInt(), 1);
        QCOMPARE(removed.value("spots").toInt(), 2);
        QCOMPARE(paths(server), (QStringList{"Attic", "Study", "Study › Shelf 1", "Study › Shelf 2"}));
        QCOMPARE(standing(server, house.optics), QStringList{"Study › Shelf 1"});
        QCOMPARE(standing(server, house.loose), (QStringList{"", "Study"}));
        QVERIFY(cabinet > 0);

        // From the top: the copies in no spot, the spots at the top; every copy still there.
        const Machine::Ran ran = machine.omabook({"spots", "remove", "Study", "--library", machine.library});
        QCOMPARE(ran.code, 0);
        QCOMPARE(ran.output.trimmed(), "Removed the spot Study. What stood in it is now in no spot, and the spots in it are at the top.");
        QCOMPARE(paths(server), (QStringList{"Attic", "Shelf 1", "Shelf 2"}));
        QCOMPARE(standing(server, house.loose), (QStringList{"", ""}));
        QCOMPARE(standing(server, house.physics), QStringList{"Shelf 2"});
        QCOMPARE(standing(server, house.letters), QStringList{"Attic"});
        // A removed spot is no spot any more.
        QVERIFY2(server.failure("spot_remove", {{"spot", "Study"}}).contains("There is no spot “Study”"), "removed twice");
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // spot: finds the books with a copy in the spot or under it, wherever
    // books are searched for, and follows a move; a collection's rule refuses it.
    void spotFindsWhatIsInASpotAndUnderIt() {
        const Machine machine;
        Server server(machine);
        const House house(server);
        const QList<qint64> study{house.optics, house.physics};
        QCOMPARE(found(server, "spot:Study"), study);
        QCOMPARE(found(server, "spot:\"Left cabinet > Shelf 2\""), QList<qint64>{house.physics});
        QCOMPARE(found(server, "spot:attic"), QList<qint64>{house.letters});
        QCOMPARE(found(server, "spot:Garage"), QList<qint64>{});
        QCOMPARE(found(server, "Optics -spot:Attic"), QList<qint64>{house.optics});
        QCOMPARE(listed(machine, "list", "spot:Study"), study);
        QCOMPARE(listed(machine, "search", "spot:Study"), study);

        server.data("spot_move", {{"spot", "Shelf 2"}, {"in", "Attic"}});
        QCOMPARE(found(server, "spot:Study"), QList<qint64>{house.optics});
        QCOMPARE(found(server, "spot:Attic"), (QList<qint64>{house.physics, house.letters}));
        server.data("spot_remove", {{"spot", "Left cabinet"}});
        QCOMPARE(found(server, "spot:Study"), QList<qint64>{house.optics});

        const Machine::Ran refused = machine.omabook({"collections", "add", "Study", "--rule", "spot:Study", "--library", machine.library});
        QCOMPARE(refused.code, 1);
        QVERIFY2(refused.errors.contains("spot: is for the search"), qPrintable(refused.errors));
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }
};

QTEST_GUILESS_MAIN(SpotChangesTests)
#include "spotchanges_tests.moc"
