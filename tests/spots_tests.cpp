// Where paper copies stand (#396): a tree of spots of one's own, of any depth
// and with any names, built through the tools an agent has and the command
// they name; a copy stands in one spot or in none; and a book's copies say
// the path of each one's spot.

#include <QtTest>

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

// Of each of a book's copies what it is called and where it stands, as the tool lists them.
[[nodiscard]] QStringList standing(Server &server, qint64 book) {
    QStringList lines;
    for (const QJsonValue &listed : server.data("copies_list", {{"book", book}}).value("copies").toArray())
        lines << listed.toObject().value("name").toString() + u": "_s + listed.toObject().value("spot_path").toString();
    return lines;
}

} // namespace

class SpotsTests : public QObject {
    Q_OBJECT

private slots:
    // A tree of any depth: a path adds each spot in it that isn't there yet,
    // a spot is added inside another by its path or the end of it, and the
    // list says each by its path from the top, in their order.
    void aTreeOfSpotsOfAnyDepthIsBuilt() {
        const Machine machine;
        Server server(machine);
        QVERIFY(paths(server).isEmpty());
        const QJsonObject shelf = server.data("spot_add", {{"name", "Study > Left cabinet > Shelf 2"}});
        QCOMPARE(shelf.value("name").toString(), "Shelf 2");
        QCOMPARE(shelf.value("path").toString(), "Study › Left cabinet › Shelf 2");
        QVERIFY2(shelf.value("id").toString().startsWith("sp:"), qPrintable(shelf.value("id").toString()));
        QVERIFY(!shelf.value("parent").toString().isEmpty());
        server.data("spot_add", {{"name", "Shelf 1"}, {"in", "Study › left CABINET"}});
        server.data("spot_add", {{"name", "Attic › Box of Grandfather's"}});
        server.data("spot_add", {{"name", "Office"}});
        // As deep as one likes, inside a spot named by the end of its path alone.
        const QJsonObject deep = server.data("spot_add", {{"name", "Tray › Folder"}, {"in", "Box of Grandfather's"}});
        QCOMPARE(deep.value("path").toString(), "Attic › Box of Grandfather's › Tray › Folder");
        QCOMPARE(paths(server), (QStringList{"Attic", "Attic › Box of Grandfather's", "Attic › Box of Grandfather's › Tray",
                                             "Attic › Box of Grandfather's › Tray › Folder", "Office", "Study", "Study › Left cabinet",
                                             "Study › Left cabinet › Shelf 1", "Study › Left cabinet › Shelf 2"}));

        // Each spot once: a path that is there already adds nothing, in any case; a spot needs a name, and what it is put in must be there.
        QVERIFY2(server.failure("spot_add", {{"name", "study > left cabinet"}}).contains("There is a spot Study › Left cabinet already"),
                 "a path there already");
        QVERIFY2(server.failure("spot_add", {{"name", " > "}}).contains("A spot needs a name"), "no name");
        QVERIFY2(server.failure("spot_add", {{"name", "Box"}, {"in", "Garage"}}).contains("There is no spot “Garage”"), "no such spot");
        QCOMPARE(paths(server).size(), 9);

        // The command says the same, a spot a line: its path and its id.
        const Machine::Ran listed = machine.omabook({"spots", "--library", machine.library});
        QCOMPARE(listed.code, 0);
        const QStringList lines = listed.output.trimmed().split('\n');
        QCOMPARE(lines.size(), 9);
        QCOMPARE(lines.last(), u"Study › Left cabinet › Shelf 2\t"_s + shelf.value("id").toString());
        const Machine::Ran added = machine.omabook({"spots", "add", "Hall", "--library", machine.library});
        QCOMPARE(added.code, 0);
        QCOMPARE(added.output.trimmed(), "Added the spot Hall.");
        const Machine::Ran again = machine.omabook({"spots", "add", "hall", "--json", "--library", machine.library});
        QCOMPARE(again.code, 1);
        QVERIFY2(again.output.contains("\"code\": \"SpotThere\""), qPrintable(again.output));
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // A copy stands in one spot or in none: put there when it is added or
    // changed, by the spot's path, the end of it or its id; moved; taken out.
    // A book's copies say where each stands, and one with no edition and no
    // note is called by its spot's name. What names no spot, or more than one,
    // is refused, and the copy stays where it was.
    void aCopyStandsInOneSpotOrInNone() {
        const Machine machine;
        Server server(machine);
        const QString two = server.data("spot_add", {{"name", "Study > Left cabinet > Shelf 2"}}).value("id").toString();
        server.data("spot_add", {{"name", "Study > Right cabinet > Shelf 2"}});
        server.data("spot_add", {{"name", "Attic > Box"}});
        const qint64 book = wished(server, "Physics");

        const QJsonObject first = server.data("copy_add", {{"book", book}, {"edition", "6th"}, {"spot", "Left cabinet > Shelf 2"}});
        QCOMPARE(first.value("spot").toString(), two);
        QCOMPARE(first.value("spot_path").toString(), "Study › Left cabinet › Shelf 2");
        QCOMPARE(first.value("name").toString(), "6th");
        const qint64 second = server.data("copy_add", {{"book", book}, {"spot", "box"}}).value("id").toInteger();
        const qint64 third = server.data("copy_add", {{"book", book}}).value("id").toInteger();
        QVERIFY(second > 0 && third > 0);
        QCOMPARE(standing(server, book), (QStringList{"6th: Study › Left cabinet › Shelf 2", "Box: Attic › Box", "Copy 3: "}));

        // Moved by its id, and taken out again; the name follows.
        QCOMPARE(server.data("copy_set", {{"copy", third}, {"spot", two}}).value("name").toString(), "Shelf 2");
        QCOMPARE(server.data("copy_set", {{"copy", second}, {"spot", ""}}).value("name").toString(), "Copy 2");
        QCOMPARE(standing(server, book),
                 (QStringList{"6th: Study › Left cabinet › Shelf 2", "Copy 2: ", "Shelf 2: Study › Left cabinet › Shelf 2"}));
        // What else is said of a copy leaves its spot as it was.
        QCOMPARE(server.data("copy_set", {{"copy", third}, {"note", "water damage"}}).value("spot").toString(), two);

        const QString which = server.failure("copy_set", {{"copy", second}, {"spot", "Shelf 2"}});
        QVERIFY2(which.contains("More than one spot is called “Shelf 2”: Study › Left cabinet › Shelf 2; Study › Right cabinet › Shelf 2"),
                 qPrintable(which));
        QVERIFY2(server.failure("copy_add", {{"book", book}, {"spot", "Garage"}}).contains("There is no spot “Garage”"), "no such spot");
        QCOMPARE(standing(server, book),
                 (QStringList{"6th: Study › Left cabinet › Shelf 2", "Copy 2: ", "water damage: Study › Left cabinet › Shelf 2"}));

        // The command takes --spot, and lists where each copy stands.
        const Machine::Ran set =
            machine.omabook({"copies", "set", QString::number(second), "--spot", "Right cabinet › Shelf 2", "--library", machine.library});
        QCOMPARE(set.code, 0);
        QCOMPARE(set.output.trimmed(), u"Paper copy %1 of book %2 is now: Shelf 2."_s.arg(second).arg(book));
        const Machine::Ran listed = machine.omabook({"copies", QString::number(book), "--library", machine.library});
        QCOMPARE(listed.code, 0);
        const QStringList lines = listed.output.trimmed().split('\n');
        QCOMPARE(lines.size(), 3);
        QVERIFY2(lines.at(1).contains("\tShelf 2\t") && lines.at(1).endsWith("in Study › Right cabinet › Shelf 2"),
                 qPrintable(lines.at(1)));
        const Machine::Ran refused =
            machine.omabook({"copies", "add", QString::number(book), "--spot", "Cellar", "--library", machine.library});
        QCOMPARE(refused.code, 1);
        QVERIFY2(refused.errors.contains("There is no spot “Cellar”"), qPrintable(refused.errors));
        QCOMPARE(standing(server, book).size(), 3);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }
};

QTEST_GUILESS_MAIN(SpotsTests)
#include "spots_tests.moc"
