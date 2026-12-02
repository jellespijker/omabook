// What each paper copy carries of its own (#395): its ISBN, edition, year,
// publisher and a note, set and changed through the tools an agent has and
// the command they name; what a copy is called; and what the yes or no of a
// book does once its copies carry something.

#include <QtTest>

#include "mcpharness.h"

using McpHarness::Machine;
using McpHarness::Server;
using namespace Qt::StringLiterals;

namespace {

// A book's copies, as the tool lists them.
[[nodiscard]] QList<QJsonObject> copiesOf(Server &server, qint64 book) {
    QList<QJsonObject> copies;
    for (const QJsonValue &copy : server.data("copies_list", {{"book", book}}).value("copies").toArray())
        copies << copy.toObject();
    return copies;
}

// A book with no file and no copy.
[[nodiscard]] qint64 wished(Server &server, const QString &title) {
    return server.data("book_add_entry", {{"title", title}, {"paper", false}}).value("id").toInteger();
}

// 978-0-306-40615-7 is 0-306-40615-2 as ten digits.
const QString isbn = "9780306406157";

} // namespace

class CopyDetailsTests : public QObject {
    Q_OBJECT

private slots:
    // A copy is added with what sets it apart, and each of those is changed
    // by itself afterwards: what is not named stays, what is named empty goes.
    void aCopyCarriesItsEditionDetailsAndANote() {
        const Machine machine;
        Server server(machine);
        const qint64 book = wished(server, "Physics");
        const QJsonObject added = server.data(
            "copy_add",
            {{"book", book}, {"isbn", "0-306-40615-2"}, {"edition", "6th"}, {"year", 1974}, {"publisher", "Harper"}, {"note", "signed"}});
        const qint64 copy = added.value("id").toInteger();
        QVERIFY2(copy > 0, qPrintable(server.noise().join('\n')));
        // The ISBN is kept as its 13 digits, however it was typed.
        QCOMPARE(added.value("isbn").toString(), isbn);
        QCOMPARE(added.value("edition").toString(), "6th");
        QCOMPARE(added.value("year").toInt(), 1974);
        QCOMPARE(added.value("publisher").toString(), "Harper");
        QCOMPARE(added.value("note").toString(), "signed");
        QCOMPARE(copiesOf(server, book), QList<QJsonObject>{added});
        // They are the copy's: the book's own details say nothing of them.
        const QJsonObject details = server.data("book_get", {{"id", book}});
        QCOMPARE(details.value("isbn").toString(), QString());
        QCOMPARE(details.value("publisher").toString(), QString());

        const QJsonObject changed = server.data("copy_set", {{"copy", copy}, {"edition", "8th"}, {"note", ""}, {"year", 0}});
        QCOMPARE(changed.value("id").toInteger(), copy);
        QCOMPARE(changed.value("edition").toString(), "8th");
        QCOMPARE(changed.value("note").toString(), QString());
        QCOMPARE(changed.value("year").toInt(), 0);
        QCOMPARE(changed.value("isbn").toString(), isbn);
        QCOMPARE(changed.value("publisher").toString(), "Harper");
        QCOMPARE(copiesOf(server, book), QList<QJsonObject>{changed});

        // What is no ISBN is refused, and so is a copy there is none of; nothing changes.
        QVERIFY2(server.failure("copy_set", {{"copy", copy}, {"isbn", "9780306406158"}, {"edition", "9th"}}).contains("not an ISBN"),
                 "a wrong check digit");
        QVERIFY2(server.failure("copy_add", {{"book", book}, {"isbn", "12345"}}).contains("not an ISBN"), "too short");
        QVERIFY2(server.failure("copy_set", {{"copy", 99}, {"note", "lost"}}).contains("no paper copy"), "a copy there is none of");
        QCOMPARE(copiesOf(server, book), QList<QJsonObject>{changed});
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // A copy is called by the first thing that sets it apart: its edition,
    // else its note, else its place among the book's copies in the order they
    // were added. Its ISBN, year and publisher name nothing. Where it stands
    // comes between the note and the place once a copy stands somewhere
    // (#396): until then a copy says nothing of a spot.
    void aCopyIsCalledByWhatSetsItApart() {
        const Machine machine;
        Server server(machine);
        const qint64 book = wished(server, "Physics");
        QCOMPARE(server.data("copy_add", {{"book", book}, {"edition", "6th"}, {"note", "signed"}}).value("name").toString(), "6th");
        QCOMPARE(server.data("copy_add", {{"book", book}, {"note", "grandfather's"}}).value("name").toString(), "grandfather's");
        const QJsonObject plain = server.data("copy_add", {{"book", book}, {"isbn", isbn}, {"year", 1974}, {"publisher", "Harper"}});
        QCOMPARE(plain.value("name").toString(), "Copy 3");
        QVERIFY2(!plain.contains("spot"), "a copy stands nowhere yet: its spot is #396's, between its note and its place");
        QStringList names;
        for (const QJsonObject &copy : copiesOf(server, book))
            names << copy.value("name").toString();
        QCOMPARE(names, (QStringList{"6th", "grandfather's", "Copy 3"}));

        // What it is called follows what is said of it.
        const qint64 third = plain.value("id").toInteger();
        QCOMPARE(server.data("copy_set", {{"copy", third}, {"note", "water damage"}}).value("name").toString(), "water damage");
        QCOMPARE(server.data("copy_set", {{"copy", third}, {"edition", "8th"}}).value("name").toString(), "8th");
        QCOMPARE(server.data("copy_set", {{"copy", third}, {"edition", ""}, {"note", ""}}).value("name").toString(), "Copy 3");

        // The command says the same, a copy a line: its number, what it is called, and what else is known of it.
        const Machine::Ran listed = machine.omabook({"copies", QString::number(book), "--library", machine.library});
        QCOMPARE(listed.code, 0);
        const QStringList lines = listed.output.trimmed().split('\n');
        QCOMPARE(lines.size(), 3);
        QVERIFY2(lines.at(0).contains("\t6th\t") && lines.at(0).contains("signed"), qPrintable(lines.at(0)));
        QVERIFY2(lines.at(2).contains("\tCopy 3\t") && lines.at(2).contains("ISBN " + isbn) && lines.at(2).contains("Harper")
                     && lines.at(2).contains("1974"),
                 qPrintable(lines.at(2)));
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // "No paper copy" said of a book removes its copies only while none of
    // them carries anything: what was said of a copy is not lost to a yes or
    // no. It is refused, with the reason, and nothing else asked with it is
    // done; each copy can still be removed by itself.
    void noPaperCopyIsRefusedOfABookWhoseCopiesCarryDetails() {
        const Machine machine;
        Server server(machine);
        const qint64 book = wished(server, "Kept");
        const qint64 plain = server.data("copy_add", {{"book", book}}).value("id").toInteger();
        const qint64 signedOne = server.data("copy_add", {{"book", book}, {"note", "signed"}}).value("id").toInteger();
        QVERIFY(plain > 0 && signedOne > 0);

        const QString refused = server.failure("book_set_reading", {{"id", book}, {"paper", false}, {"rating", 4}});
        QVERIFY2(refused.contains("details of their own"), qPrintable(refused));
        const Machine::Ran set =
            machine.omabook({"set", QString::number(book), "--paper", "no", "--title", "Lost", "--library", machine.library});
        QCOMPARE(set.code, 1);
        QVERIFY2(set.errors.contains("details of their own"), qPrintable(set.errors));
        const QJsonObject still = server.data("book_get", {{"id", book}});
        QCOMPARE(still.value("held").toString(), "paper");
        QCOMPARE(still.value("title").toString(), "Kept");
        QCOMPARE(still.value("rating").toInt(), 0);
        QCOMPARE(copiesOf(server, book).size(), 2);
        // Yes of a book that has copies changes nothing.
        QCOMPARE(server.data("book_set_reading", {{"id", book}, {"paper", true}}).value("held").toString(), "paper");
        QCOMPARE(copiesOf(server, book).size(), 2);

        // The copy with the note removed by itself, the yes or no is the book's again.
        QCOMPARE(server.data("copy_remove", {{"copy", signedOne}}).value("name").toString(), "signed");
        QCOMPARE(server.data("book_set_reading", {{"id", book}, {"paper", false}}).value("held").toString(), "none");
        QVERIFY(copiesOf(server, book).isEmpty());
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }
};

QTEST_GUILESS_MAIN(CopyDetailsTests)
#include "copydetails_tests.moc"
