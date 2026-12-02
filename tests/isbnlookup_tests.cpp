// A book looked up by a bare ISBN and added (#380): through the tools an agent
// has and the command they name, with a catalog of the test's own in place of
// the real ones, which are switched off: nothing here asks a site.

#include <QtTest>

#include "mcpharness.h"

using McpHarness::Machine;
using McpHarness::Server;
using namespace Qt::StringLiterals;

namespace {

// What a catalog answers when asked for an ISBN (13 digits), as a plugin prints it.
struct Answer {
    QString isbn;
    QByteArray answer;
};

// Switches Omabook's own catalogs and Calibre's off on the machine: they would ask the real sites.
void noRealCatalogs(const Machine &machine) {
    QJsonObject off;
    for (const char *plugin : {"builtin:Open Library", "builtin:Google Books", "builtin:Apple Books", "builtin:Crossref",
                               "builtin:Goodreads", "builtin:Hardcover", "calibre"})
        off.insert(plugin, false);
    Fixtures::write(machine.dir.filePath("home/.config/omabook/config.json"),
                    QJsonDocument(QJsonObject{{"ai_provider", "off"}, {"plugins", off}}).toJson());
}

// A catalog of the test's own, as a metadata plugin in the machine's plugin
// folder: a program that writes down the details it was asked with and
// answers by the ISBN in them, with no candidate for any other.
[[nodiscard]] bool catalog(const Machine &machine, const QString &name, const QList<Answer> &answers) {
    const QString folder = machine.dir.filePath("home/.config/omabook/plugins/" + name);
    QByteArray body = "asked=$(cat)\necho \"$asked\" >> '" + machine.dir.filePath(name + ".asked").toUtf8() + "'\ncase \"$asked\" in\n";
    for (const Answer &answer : answers)
        body += "*'\"isbn\":\"" + answer.isbn.toUtf8() + "\"'*) echo '" + answer.answer + "' ;;\n";
    body += "*) echo '{\"candidates\": []}' ;;\nesac\n";
    if (!QDir().mkpath(folder) || Fixtures::script(folder + "/lookup", body).isEmpty())
        return false;
    Fixtures::write(
        folder + "/plugin.json",
        QJsonDocument(QJsonObject{{"name", name}, {"fields", QJsonArray{"title"}}, {"command", QJsonArray{folder + "/lookup"}}}).toJson());
    // A program written into the folder waits to be approved.
    return machine.omabook({"plugin", "enable", name, "--yes"}).code == 0;
}

// The details the catalog was asked with, one object for each time it was asked.
[[nodiscard]] QList<QJsonObject> askedOf(const Machine &machine, const QString &name) {
    QList<QJsonObject> details;
    QFile file(machine.dir.filePath(name + ".asked"));
    if (file.open(QIODevice::ReadOnly))
        for (const QByteArray &line : file.readAll().split('\n'))
            if (!line.trimmed().isEmpty())
                details << QJsonDocument::fromJson(line).object();
    return details;
}

// The numbers of a book's paper copies, as the tool lists them.
[[nodiscard]] QList<qint64> copiesOf(Server &server, qint64 book) {
    QList<qint64> numbers;
    for (const QJsonValue &copy : server.data("copies_list", {{"book", book}}).value("copies").toArray())
        numbers << copy.toObject().value("id").toInteger();
    return numbers;
}

// How many books the library has.
[[nodiscard]] int books(Server &server) { return server.data("books_search").value("total").toInt(); }

// 978-0-306-40615-7 is 0-306-40615-2 as ten digits; 978-1-86197-271-2 is another edition's.
const QString asked = "9780306406157";
const QString otherEdition = "9781861972712";
const QByteArray dispossessed = R"({"candidates": [{"title": "The Dispossessed", "authors": ["Ursula K. Le Guin"], "isbn": "9780306406157",
    "publisher": "Harper", "published": "1974", "language": "en", "description": "Two worlds, one physicist."}]})";
// As a catalog of works answers: with the first ISBN it has of any edition.
const QByteArray ofTheWork = R"({"candidates": [{"title": "The Dispossessed: An Ambiguous Utopia", "authors": ["Ursula K. Le Guin"],
    "isbn": "9781861972712"}]})";

} // namespace

class IsbnLookupTests : public QObject {
    Q_OBJECT

private slots:
    void aBookNotInTheLibraryIsAddedWithOnePaperCopy() {
        const Machine machine;
        noRealCatalogs(machine);
        QVERIFY(catalog(machine, "shelf", {{asked, dispossessed}}));
        Server server(machine);

        const QJsonObject added = server.data("isbn_add", {{"isbn", "978-0-306-40615-7"}});
        const qint64 book = added.value("book").toInteger();
        QVERIFY2(book > 0, qPrintable(server.noise().join('\n')));
        QCOMPARE(added.value("new_book").toBool(), true);
        QCOMPARE(added.value("isbn").toString(), asked);
        QCOMPARE(added.value("title").toString(), "The Dispossessed");
        // The copy that was made is the book's one copy.
        const qint64 copy = added.value("copy").toObject().value("id").toInteger();
        QVERIFY(copy > 0);
        QCOMPARE(added.value("copy").toObject().value("book").toInteger(), book);
        QCOMPARE(copiesOf(server, book), QList<qint64>{copy});

        // The book has what the catalog says of the work, and is on paper.
        const QJsonObject details = server.data("book_get", {{"id", book}});
        QCOMPARE(details.value("title").toString(), "The Dispossessed");
        QCOMPARE(details.value("authors").toArray(), QJsonArray{"Ursula K. Le Guin"});
        QCOMPARE(details.value("description").toString(), "Two worlds, one physicist.");
        QCOMPARE(details.value("held").toString(), "paper");
        // The ISBN is its copy's, not the book's own: it is no part of what the book is across computers (ADR 0009).
        QCOMPARE(details.value("isbn").toString(), QString());

        // The catalog was asked with details that hold only the ISBN.
        const QList<QJsonObject> questions = askedOf(machine, "shelf");
        QCOMPARE(questions.size(), 1);
        QCOMPARE(questions.first().value("isbn").toString(), asked);
        QCOMPARE(questions.first().value("title").toString(), QString());
        QCOMPARE(questions.first().value("authors").toArray(), QJsonArray{});
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    void anIsbnOfTenDigitsIsAskedAsItsThirteen() {
        const Machine machine;
        noRealCatalogs(machine);
        QVERIFY(catalog(machine, "shelf", {{asked, dispossessed}}));
        Server server(machine);

        const QJsonObject added = server.data("isbn_add", {{"isbn", "0-306-40615-2"}});
        QCOMPARE(added.value("isbn").toString(), asked);
        QCOMPARE(added.value("title").toString(), "The Dispossessed");
        QCOMPARE(added.value("new_book").toBool(), true);
        QCOMPARE(askedOf(machine, "shelf").value(0).value("isbn").toString(), asked);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    void whatIsNoIsbnIsRefused_data() {
        QTest::addColumn<QString>("typed");
        QTest::newRow("a wrong check digit of thirteen") << "978-0-306-40615-8";
        QTest::newRow("a wrong check digit of ten") << "0-306-40615-3";
        QTest::newRow("thirteen digits that are no book's") << "4006381333931"; // a pen's barcode, check digit right
        QTest::newRow("too few digits") << "97803064061";
        QTest::newRow("words") << "the dispossessed";
    }
    void whatIsNoIsbnIsRefused() {
        QFETCH(QString, typed);
        const Machine machine;
        noRealCatalogs(machine);
        QVERIFY(catalog(machine, "shelf", {{asked, dispossessed}}));
        Server server(machine);

        const QString refusal = u"“%1” is not an ISBN"_s.arg(typed);
        for (const char *tool : {"isbn_lookup", "isbn_add"}) {
            const QString why = server.failure(tool, {{"isbn", typed}});
            QVERIFY2(why.contains(refusal), qPrintable(why));
        }
        // Nobody was asked and nothing was added.
        QVERIFY(askedOf(machine, "shelf").isEmpty());
        QCOMPARE(books(server), 0);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    void theIsbnAskedForIsKeptWhenACatalogAnswersWithAnotherEditions() {
        const Machine machine;
        noRealCatalogs(machine);
        QVERIFY(catalog(machine, "works", {{asked, ofTheWork}}));
        Server server(machine);

        // What the catalog says is shown as it said it, beside the ISBN that was asked for.
        const QJsonObject found = server.data("isbn_lookup", {{"isbn", asked}});
        QCOMPARE(found.value("isbn").toString(), asked);
        QCOMPARE(found.value("candidate").toObject().value("isbn").toString(), otherEdition);
        QCOMPARE(found.value("candidate").toObject().value("source").toString(), "works");

        const QJsonObject added = server.data("isbn_add", {{"isbn", asked}});
        QCOMPARE(added.value("isbn").toString(), asked);
        // Neither ISBN is the new book's own.
        const QJsonObject details = server.data("book_get", {{"id", added.value("book").toInteger()}});
        QCOMPARE(details.value("title").toString(), "The Dispossessed: An Ambiguous Utopia");
        QCOMPARE(details.value("isbn").toString(), QString());
        QCOMPARE(details.value("identifiers").toObject(), QJsonObject{});
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    void theAnswerThatNamesTheIsbnAskedForIsTaken() {
        const Machine machine;
        noRealCatalogs(machine);
        // Listed first, and answering with the work.
        QVERIFY(catalog(machine, "alpha", {{asked, ofTheWork}}));
        QVERIFY(catalog(machine, "beta", {{asked, dispossessed}}));
        Server server(machine);

        const QJsonObject candidate = server.data("isbn_lookup", {{"isbn", asked}}).value("candidate").toObject();
        QCOMPARE(candidate.value("source").toString(), "beta");
        QCOMPARE(candidate.value("title").toString(), "The Dispossessed");
        QCOMPARE(askedOf(machine, "alpha").size(), 1);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    void anIsbnNoCatalogKnowsIsRefused() {
        const Machine machine;
        noRealCatalogs(machine);
        QVERIFY(catalog(machine, "shelf", {{asked, dispossessed}, {"9780000000002", R"({"error": "The shelf is closed today."})"}}));
        Server server(machine);

        for (const char *tool : {"isbn_lookup", "isbn_add"}) {
            const QString unknown = server.failure(tool, {{"isbn", otherEdition}});
            QVERIFY2(unknown.contains("No catalog that is on knows a book with the ISBN 9781861972712"), qPrintable(unknown));
            // A catalog that could not answer is said, with its reason.
            const QString closed = server.failure(tool, {{"isbn", "978-0-00-000000-2"}});
            QVERIFY2(closed.contains("The ISBN 9780000000002 could not be looked up") && closed.contains("The shelf is closed today."),
                     qPrintable(closed));
        }
        QCOMPARE(askedOf(machine, "shelf").size(), 4);
        QCOMPARE(books(server), 0);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    void aBookTheLibraryHasAsAFileGainsAPaperCopy() {
        const Machine machine;
        noRealCatalogs(machine);
        // The file's own ISBN is 978-0-00-000000-2, and it is by Ann Author and Bo Writer (Fixtures::epub).
        QVERIFY(
            catalog(machine, "shelf",
                    {{"9780000000002", R"({"candidates": [{"title": "Sea Of Glass: The Anniversary Edition", "authors": ["A. Author"]}]})"},
                     {asked, R"({"candidates": [{"title": "Sea of Glass", "authors": ["Ann Author", "Bo Writer"], "isbn": "9780306406157",
                                     "description": "From the catalog."}]})"}}));
        QVERIFY(Fixtures::epub(machine.dir.filePath("glass.epub"), "Sea Of Glass"));
        Server server(machine);
        const qint64 book = server.data("book_add", {{"paths", QJsonArray{machine.dir.filePath("glass.epub")}}})
                                .value("added")
                                .toArray()
                                .first()
                                .toObject()
                                .value("id")
                                .toInteger();
        QVERIFY2(book > 0, qPrintable(server.noise().join('\n')));
        const QJsonObject before = server.data("book_get", {{"id", book}});

        // Found by the ISBN asked for, which is the book's own, whatever the catalog calls it.
        const QJsonObject byIsbn = server.data("isbn_lookup", {{"isbn", "9780000000002"}});
        QCOMPARE(byIsbn.value("new_book").toBool(), false);
        QCOMPARE(byIsbn.value("book").toInteger(), book);
        QCOMPARE(byIsbn.value("matched_by").toString(), "an identifier");
        // And for another edition's ISBN, by the title and authors the catalog gives.
        const QJsonObject byTitle = server.data("isbn_lookup", {{"isbn", asked}});
        QCOMPARE(byTitle.value("book").toInteger(), book);
        QCOMPARE(byTitle.value("matched_by").toString(), "title and authors");
        QVERIFY(copiesOf(server, book).isEmpty());

        const QJsonObject added = server.data("isbn_add", {{"isbn", asked}});
        QCOMPARE(added.value("new_book").toBool(), false);
        QCOMPARE(added.value("book").toInteger(), book);
        QCOMPARE(added.value("isbn").toString(), asked);
        QCOMPARE(added.value("title").toString(), "Sea Of Glass");
        QCOMPARE(copiesOf(server, book), QList<qint64>{added.value("copy").toObject().value("id").toInteger()});
        QCOMPARE(books(server), 1);
        // The book is now held both ways, and no detail of it changed.
        QJsonObject after = server.data("book_get", {{"id", book}});
        QCOMPARE(after.value("held").toString(), "both");
        for (const char *field : {"title", "authors", "isbn", "description", "identifiers", "details_at"})
            QCOMPARE(after.value(QLatin1StringView(field)), before.value(QLatin1StringView(field)));
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    void aBookTheLibraryHasOnPaperGainsAnotherCopy() {
        const Machine machine;
        noRealCatalogs(machine);
        QVERIFY(catalog(
            machine, "shelf",
            {{asked, dispossessed}, {otherEdition, R"({"candidates": [{"title": "The Dispossessed", "authors": ["Ursula K. Le Guin"],
                                            "isbn": "9781861972712", "publisher": "Gollancz"}]})"}}));
        Server server(machine);
        const QJsonObject first = server.data("isbn_add", {{"isbn", asked}});
        const qint64 book = first.value("book").toInteger();

        // The same ISBN again is a second copy only when that is said (#395); another edition of the book is one at once.
        const QJsonObject second = server.data("isbn_add", {{"isbn", asked}, {"another", true}});
        const QJsonObject third = server.data("isbn_add", {{"isbn", otherEdition}});
        for (const QJsonObject &added : {second, third}) {
            QCOMPARE(added.value("new_book").toBool(), false);
            QCOMPARE(added.value("book").toInteger(), book);
        }
        QCOMPARE(third.value("isbn").toString(), otherEdition);
        QCOMPARE(copiesOf(server, book), (QList<qint64>{first.value("copy").toObject().value("id").toInteger(),
                                                        second.value("copy").toObject().value("id").toInteger(),
                                                        third.value("copy").toObject().value("id").toInteger()}));
        QCOMPARE(books(server), 1);
        QCOMPARE(server.data("book_get", {{"id", book}}).value("title").toString(), "The Dispossessed");
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    void aDryRunShowsWhatWasFoundAndAddsNothing() {
        const Machine machine;
        noRealCatalogs(machine);
        QVERIFY(catalog(machine, "shelf", {{asked, dispossessed}}));
        Server server(machine);

        const QJsonObject found = server.data("isbn_lookup", {{"isbn", "978 0 306 40615 7"}});
        QCOMPARE(found.value("isbn").toString(), asked);
        QCOMPARE(found.value("new_book").toBool(), true);
        QVERIFY(!found.contains("book"));
        const QJsonObject candidate = found.value("candidate").toObject();
        QCOMPARE(candidate.value("title").toString(), "The Dispossessed");
        QCOMPARE(candidate.value("authors").toArray(), QJsonArray{"Ursula K. Le Guin"});
        QCOMPARE(candidate.value("publisher").toString(), "Harper");
        QCOMPARE(candidate.value("source").toString(), "shelf");
        QCOMPARE(books(server), 0);

        // The command says the same in a line, and what adding would do.
        const QStringList dry{"isbn", "0306406152", "--dry-run", "--library", machine.library};
        Machine::Ran ran = machine.omabook(dry);
        QCOMPARE(ran.code, 0);
        QCOMPARE(ran.output.trimmed(), "9780306406157\tshelf\tThe Dispossessed\tUrsula K. Le Guin\twould be a new book");
        QCOMPARE(books(server), 0);

        ran = machine.omabook({"isbn", "0306406152", "--library", machine.library});
        QCOMPARE(ran.code, 0);
        QCOMPARE(ran.output.trimmed(), "Added book 1 with paper copy 1: The Dispossessed");
        ran = machine.omabook(dry);
        QCOMPARE(ran.output.trimmed(),
                 "9780306406157\tshelf\tThe Dispossessed\tUrsula K. Le Guin\tbook 1 already has a paper copy with this ISBN, copy 1 "
                 "(--another adds one more)");
        QCOMPARE(copiesOf(server, 1).size(), 1);
        // The same ISBN again adds nothing and says why (#395), unless another copy is what is meant.
        ran = machine.omabook({"isbn", "0306406152", "--library", machine.library});
        QCOMPARE(ran.code, 1);
        QVERIFY2(ran.errors.contains("Book 1 already has a paper copy with the ISBN 9780306406157: copy 1.")
                     && ran.errors.contains("--another"),
                 qPrintable(ran.errors));
        QCOMPARE(copiesOf(server, 1).size(), 1);
        ran = machine.omabook({"isbn", "0306406152", "--another", "--library", machine.library});
        QCOMPARE(ran.output.trimmed(), "Added paper copy 2 of book 1: The Dispossessed");
        // What is no ISBN fails the command, with the reason on standard error.
        ran = machine.omabook({"isbn", "0306406153", "--library", machine.library});
        QCOMPARE(ran.code, 1);
        QVERIFY2(ran.errors.contains("“0306406153” is not an ISBN"), qPrintable(ran.errors));
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // The ISBN asked for is the copy's, and so are the year and the
    // publisher the catalog gave: they are the edition's, not the work's, so a
    // new book has none of the three itself (#395).
    void theIsbnAskedForAndTheEditionsYearAndPublisherAreTheCopys() {
        const Machine machine;
        noRealCatalogs(machine);
        QVERIFY(catalog(machine, "shelf", {{asked, dispossessed}}));
        Server server(machine);

        const QJsonObject added = server.data("isbn_add", {{"isbn", "0-306-40615-2"}});
        const qint64 book = added.value("book").toInteger();
        const QJsonObject copy = added.value("copy").toObject();
        QCOMPARE(copy.value("isbn").toString(), asked);
        QCOMPARE(copy.value("year").toInt(), 1974);
        QCOMPARE(copy.value("publisher").toString(), "Harper");
        const QJsonObject listed = server.data("copies_list", {{"book", book}}).value("copies").toArray().first().toObject();
        QCOMPARE(listed.value("isbn").toString(), asked);
        QCOMPARE(listed.value("year").toInt(), 1974);
        QCOMPARE(listed.value("publisher").toString(), "Harper");
        const QJsonObject details = server.data("book_get", {{"id", book}});
        QCOMPARE(details.value("isbn").toString(), QString());
        QCOMPARE(details.value("publisher").toString(), QString());
        QCOMPARE(details.value("published").toString(), QString());
        QCOMPARE(details.value("language").toString(), "en");
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // An ISBN the book already has a copy of adds no second copy by itself:
    // looking it up names the copy, adding says the book has it, and another
    // copy of the same edition is added when that is asked for (#395).
    void anIsbnTheBookHasACopyOfAddsNoSecondCopyUnlessAsked() {
        const Machine machine;
        noRealCatalogs(machine);
        QVERIFY(catalog(machine, "shelf", {{asked, dispossessed}}));
        Server server(machine);
        const QJsonObject first = server.data("isbn_add", {{"isbn", asked}});
        const qint64 book = first.value("book").toInteger();
        const qint64 copy = first.value("copy").toObject().value("id").toInteger();

        const QJsonObject found = server.data("isbn_lookup", {{"isbn", asked}});
        QCOMPARE(found.value("book").toInteger(), book);
        QCOMPARE(found.value("copy").toInteger(), copy);
        const QString why = server.failure("isbn_add", {{"isbn", "0-306-40615-2"}});
        QVERIFY2(why.contains(u"Book %1 already has a paper copy with the ISBN %2: copy %3."_s.arg(book).arg(asked).arg(copy)),
                 qPrintable(why));
        QCOMPARE(copiesOf(server, book), QList<qint64>{copy});

        const QJsonObject second = server.data("isbn_add", {{"isbn", asked}, {"another", true}});
        QCOMPARE(second.value("book").toInteger(), book);
        QCOMPARE(second.value("copy").toObject().value("isbn").toString(), asked);
        QCOMPARE(copiesOf(server, book).size(), 2);
        QCOMPARE(books(server), 1);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // A copy's ISBN finds its book: a book the library has under another
    // title, of which one has the edition with this ISBN, is the book the
    // catalog's answer is a copy of, whatever the catalog calls it (#395).
    void aCopysIsbnFindsItsBook() {
        const Machine machine;
        noRealCatalogs(machine);
        QVERIFY(catalog(machine, "shelf", {{asked, dispossessed}}));
        Server server(machine);
        const qint64 book =
            server.data("book_add_entry", {{"title", "De ontheemde"}, {"authors", QJsonArray{"U. K. Le Guin"}}, {"paper", false}})
                .value("id")
                .toInteger();
        const qint64 copy = server.data("copy_add", {{"book", book}, {"isbn", asked}, {"note", "in Dutch"}}).value("id").toInteger();
        QVERIFY2(book > 0 && copy > 0, qPrintable(server.noise().join('\n')));

        const QJsonObject found = server.data("isbn_lookup", {{"isbn", "0-306-40615-2"}});
        QCOMPARE(found.value("new_book").toBool(), false);
        QCOMPARE(found.value("book").toInteger(), book);
        QCOMPARE(found.value("matched_by").toString(), "an identifier");
        QCOMPARE(found.value("copy").toInteger(), copy);
        // The book's own ISBN is still none: the copy's is no detail of the book.
        QCOMPARE(server.data("book_get", {{"id", book}}).value("isbn").toString(), QString());
        QCOMPARE(books(server), 1);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    void aNewBookTakesTheCatalogsCover() {
        const Machine machine;
        noRealCatalogs(machine);
        QVERIFY(Fixtures::write(machine.dir.filePath("cover.png"), Fixtures::picture(120, 180, Qt::darkCyan)));
        QVERIFY(catalog(machine, "shelf",
                        {{asked, R"({"candidates": [{"title": "The Dispossessed", "authors": ["Ursula K. Le Guin"], "cover_url": ")"
                                     + QUrl::fromLocalFile(machine.dir.filePath("cover.png")).toString().toUtf8() + R"("}]})"}}));
        Server server(machine);

        const qint64 book = server.data("isbn_add", {{"isbn", asked}}).value("book").toInteger();
        const QString cover = server.data("book_get", {{"id", book}}).value("cover").toString();
        QVERIFY2(QFile::exists(cover), qPrintable(cover));
        QCOMPARE(QImage(cover).width(), 120);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }
};

QTEST_GUILESS_MAIN(IsbnLookupTests)
#include "isbnlookup_tests.moc"
