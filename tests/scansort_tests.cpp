// Collections suggested for the books of a scan (#386): the sorting of books
// into collections, limited to the books that came from one scan, nothing
// applied until the person accepts. As an agent meets it: a photo the test
// draws is scanned by the real binary, with a catalog and a model of the
// test's own, and collections_sort is asked for that scan's books.

#include <QtTest>

#include "catalogstandin.h"
#include "ean13.h"
#include "mcpharness.h"
#include "scanpictures.h"

using CatalogStandIn::catalog;
using CatalogStandIn::noRealCatalogs;
using McpHarness::Machine;
using McpHarness::Server;
using namespace Qt::StringLiterals;

namespace {

// A book the catalog knows by its ISBN, and one no catalog knows.
const QString lathe = "9781416556961";
const QString unknown = "9791090636071";
const QByteArray latheAnswer =
    R"({"candidates": [{"title": "The Lathe of Heaven", "authors": ["Ursula K. Le Guin"], "isbn": "9781416556961"}]})";

// A machine with a catalog that knows one book, a photo of its back cover and
// one of a book no catalog knows, and a model that writes down what it was
// asked and puts every book it is asked about in Fiction/Utopias.
struct Shelf {
    Machine machine;
    QString photo = machine.dir.filePath("shelf.png");
    QString nothing = machine.dir.filePath("nothing.png");
    QString asked = machine.dir.filePath("model.asked");
    bool set = false;

    Shelf() {
        noRealCatalogs(machine);
        const QList<CatalogStandIn::Answer> knows{{lathe, latheAnswer}};
        set = catalog(machine, "shelf", knows) && ScanPictures::photo({1200, 800}, {{Ean13::picture(lathe), {100, 100}}}).save(photo)
              && ScanPictures::photo({1200, 800}, {{Ean13::picture(unknown), {100, 100}}}).save(nothing) && model();
    }

    // The model: a command that answers with a place for each book of the request.
    bool model() const {
        const QString program = Fixtures::script(machine.dir.filePath("model"),
                                                 "asked=$(cat)\necho \"$asked\" >> '" + asked.toUtf8()
                                                     + "'\n"
                                                       "echo \"$asked\" | grep -o '\"id\":[0-9]*' | grep -o '[0-9]*' | "
                                                       "sed 's/.*/{\"id\": &, \"collection\": \"Fiction\\/Utopias\", \"new\": true, "
                                                       "\"why\": \"a utopia\"}/' | paste -sd, | sed 's/^/[/; s/$/]/'\n");
        if (program.isEmpty())
            return false;
        QFile file(machine.dir.filePath("home/.config/omabook/config.json"));
        if (!file.open(QIODevice::ReadOnly))
            return false;
        QJsonObject config = QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        config.insert("ai_provider", "command");
        config.insert("ai_command", program);
        // A command is someone else's computer as far as Omabook can tell: sorting is allowed to use it.
        config.insert("capabilities", QJsonObject{{"quick", QJsonObject{{"provider", "command"}, {"hosted", true}}}});
        Fixtures::write(file.fileName(), QJsonDocument(config).toJson());
        return true;
    }

    // Everything the model was asked, or nothing when it was never asked.
    [[nodiscard]] QString told() const {
        QFile file(asked);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }
};

// The titles of the proposals collections_sort lists, each with the collection proposed.
[[nodiscard]] QStringList proposalsOf(const QJsonObject &sorted) {
    QStringList proposals;
    for (const QJsonValue &proposal : sorted.value("proposals").toArray())
        proposals << proposal.toObject().value("title").toString() + " -> " + proposal.toObject().value("collection").toString();
    return proposals;
}

} // namespace

class ScanSortTests : public QObject {
    Q_OBJECT

private slots:
    void aScansBooksAloneAreSortedAndNothingIsAppliedUntilAccepted() {
        const Shelf shelf;
        QVERIFY(shelf.set);
        Server server(shelf.machine);
        // A book the library had before, in no collection either.
        QVERIFY(
            server.data("book_add_entry", {{"title", "The Dispossessed"}, {"authors", QJsonArray{"Ursula K. Le Guin"}}, {"paper", false}})
                .value("id")
                .toInteger()
            > 0);
        const qint64 scan = server.data("scan_start", {{"photos", QJsonArray{shelf.photo}}}).value("id").toInteger();
        QVERIFY2(scan > 0, qPrintable(server.noise().join('\n')));

        // Only the scan's book is asked about, and only it is proposed.
        const QJsonObject sorted = server.data("collections_sort", {{"scan", scan}});
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
        QCOMPARE(proposalsOf(sorted), QStringList{"The Lathe of Heaven -> Fiction/Utopias"});
        QVERIFY2(shelf.told().contains("The Lathe of Heaven"), qPrintable(shelf.told()));
        QVERIFY2(!shelf.told().contains("The Dispossessed"), qPrintable(shelf.told()));
        // Nothing is applied until it is accepted.
        QCOMPARE(server.data("collections_list").value("result").toArray().size(), 0);

        // Accepted, as any sort's proposals are: from the list, without asking the model again.
        const qsizetype asked = shelf.told().size();
        QCOMPARE(server.data("collections_sort_apply", {{"pick", QJsonArray{"1"}}}).value("applied").toInt(), 1);
        QCOMPARE(shelf.told().size(), asked);
        const QJsonObject utopias = server.data("collection_get", {{"name", "Fiction/Utopias"}});
        QCOMPARE(utopias.value("count").toInt(), 1);
        QCOMPARE(utopias.value("books").toArray().first().toObject().value("title").toString(), "The Lathe of Heaven");
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    void aScanThatIsNotThereOrBroughtInNoBooksIsRefusedAndNothingIsAsked() {
        const Shelf shelf;
        QVERIFY(shelf.set);
        Server server(shelf.machine);
        // A scan whose one finding no catalog knows: it waits, and no book came of it.
        const qint64 scan = server.data("scan_start", {{"photos", QJsonArray{shelf.nothing}}}).value("id").toInteger();
        QVERIFY2(scan > 0, qPrintable(server.noise().join('\n')));

        const QString none = server.failure("collections_sort", {{"scan", scan}});
        QVERIFY2(none.contains(u"Scan %1 brought in no books to sort"_s.arg(scan)), qPrintable(none));
        const QString missing = server.failure("collections_sort", {{"scan", 99}});
        QVERIFY2(missing.contains("There is no scan 99 in the library."), qPrintable(missing));
        // The command says the same.
        const auto ran = shelf.machine.omabook({"collections", "sort", "--scan", "99", "--library", shelf.machine.library});
        QCOMPARE(ran.code, 1);
        QVERIFY2(ran.errors.contains("There is no scan 99 in the library."), qPrintable(ran.errors));
        QCOMPARE(shelf.told(), QString());
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }
};

QTEST_GUILESS_MAIN(ScanSortTests)
#include "scansort_tests.moc"
