// Looking for a book without typing its accents (#236): in the shelf's search
// and in `omabook search` and `list`, as inside books and notes.

#include <QtTest>

#include "booklistmodel.h"
#include "library.h"
#include "mcpharness.h"
#include "searchfold.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] Book bridge() {
    Book book;
    book.id = 1;
    book.meta.title = u"Über die Brücke – naïve café"_s;
    book.meta.authors = QStringList{u"Zoë Ångström"_s};
    book.meta.series = u"Éditions"_s;
    book.meta.tags = QStringList{u"Poésie"_s};
    book.meta.publisher = u"Señor Press"_s;
    book.meta.description = u"A crème brûlée."_s;
    return book;
}

} // namespace

class SearchFoldTests : public QObject {
    Q_OBJECT

private slots:
    void aBookIsFoundWithoutItsAccents_data() {
        QTest::addColumn<QString>("query");
        for (const char *query : {"uber", "brucke", "cafe", "UBER", "Über", "title:naive", "author:angstrom", "zoe", "series:editions",
                                  "tag:poesie", "genre:poesie", "publisher:senor", "about:creme", "\"die brucke\""})
            QTest::newRow(query) << QString::fromUtf8(query);
    }
    void aBookIsFoundWithoutItsAccents() {
        QFETCH(QString, query);
        QVERIFY(bridge().matches(query));
        QVERIFY(!bridge().matches(u'-' + query));
        // The shelf's search.
        BookListModel model;
        model.setBooks({bridge()}, "/lib");
        model.setQuery(query);
        QCOMPARE(model.count(), 1);
    }

    void accentsOfOtherLettersStay() {
        // Greek is typed without its accents too; a kana's voicing says which letter it is.
        QVERIFY(SearchFold::contains(u"Οδύσσεια"_s, u"οδυσσεια"_s));
        QVERIFY(!SearchFold::contains(u"がくせい"_s, u"かく"_s));
        QVERIFY(SearchFold::contains(u"がくせい"_s, u"がく"_s));
        QVERIFY(!bridge().matches("brucken"));
    }

    void theCommandLineFindsItToo() {
        const McpHarness::Machine machine;
        const QString file = machine.dir.filePath("bridge.epub");
        QVERIFY(Fixtures::epub(file, bridge().meta.title));
        QCOMPARE(machine.omabook({"add", "--library", machine.library, "--create", file}).code, 0);
        for (const char *command : {"search", "list"})
            for (const char *query : {"uber", "brucke", "cafe"}) {
                const auto ran = machine.omabook({command, "--library", machine.library, query, "--json"});
                QCOMPARE(ran.code, 0);
                QCOMPARE(QJsonDocument::fromJson(ran.output.toUtf8()).array().size(), 1);
            }
    }
};

QTEST_MAIN(SearchFoldTests)
#include "searchfold_tests.moc"
