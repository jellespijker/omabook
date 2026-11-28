// One code per language (#237): Calibre's three letters come in as two, and
// books that have three already are found and filtered with those that have two.

#include <QtTest>

#include "booklistmodel.h"
#include "calibre.h"
#include "formats.h"
#include "importer.h"
#include "languagecode.h"
#include "library.h"
#include "mcpharness.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] Book written(qint64 id, const QString &language) {
    Book book;
    book.id = id;
    book.meta.title = u"Book %1"_s.arg(id);
    book.meta.language = language;
    return book;
}

} // namespace

class LanguageCodeTests : public QObject {
    Q_OBJECT

private slots:
    void threeLettersAreTwo_data() {
        QTest::addColumn<QString>("code");
        QTest::addColumn<QString>("expected");
        const std::initializer_list<std::pair<const char *, const char *>> codes{
            {"eng", "en"},
            {"deu", "de"},
            {"ger", "de"},
            {"nld", "nl"},
            {"dut", "nl"},
            {"fra", "fr"},
            {"fre", "fr"},
            {"spa", "es"},
            {"zho", "zh"},
            {"chi", "zh"},
            {"ENG", "en"},
            {"eng-GB", "en-GB"},
            // As written: two letters already, no two-letter code, no code at all.
            {"en", "en"},
            {"pt-BR", "pt-BR"},
            {"und", "und"},
            {"mul", "mul"},
            {"grc", "grc"},
            {"English", "English"},
            {"", ""}};
        for (const auto &[code, expected] : codes)
            QTest::newRow(code) << QString(code) << QString(expected);
    }
    void threeLettersAreTwo() {
        QFETCH(const QString, code);
        QFETCH(const QString, expected);
        QCOMPARE(LanguageCode::twoLetter(code), expected);
    }

    // The books a library has already keep what they say, and count as the same language.
    void booksOfEitherCodeAreFoundTogether() {
        for (const QString &query : {u"lang:en"_s, u"lang:eng"_s}) {
            QVERIFY(written(1, u"en"_s).matches(query));
            QVERIFY(written(2, u"eng"_s).matches(query));
            QVERIFY(!written(3, u"de"_s).matches(query));
        }
        QVERIFY(written(3, u"ger"_s).matches(u"lang:de"_s));
        QVERIFY(written(4, u"dut"_s).matches(u"lang:nl"_s));

        BookListModel model;
        model.setBooks({written(1, u"en"_s), written(2, u"eng"_s), written(3, u"de"_s)}, "/lib");
        const QVariantList choices = model.choices(u"language"_s);
        QCOMPARE(choices.size(), 2);
        QCOMPARE(choices.first().toMap().value("value").toString(), u"en"_s);
        QCOMPARE(choices.first().toMap().value("count").toInt(), 2);
        // A filter kept from before, by either code.
        for (const QString &code : {u"en"_s, u"eng"_s}) {
            model.setFilters({{u"language"_s, code}});
            QCOMPARE(model.count(), 2);
        }
    }

    void whatComesInHasTwoLetters() {
        const McpHarness::Machine machine;
        const QString shelf = machine.dir.filePath("Shelf");
        QVERIFY(Fixtures::calibreShelf(shelf));
        QVERIFY(Fixtures::calibreChange(shelf, {"UPDATE languages SET lang_code = 'ger'"}));
        const Calibre::Books read = Calibre::read(shelf);
        QVERIFY(!read.books.isEmpty());
        for (const Calibre::Book &book : read.books)
            QVERIFY2(book.meta.language.isEmpty() || book.meta.language == u"de", qPrintable(book.meta.language));

        // A file's own, and what a person or an agent writes.
        const QString file = machine.dir.filePath("three.fb2");
        QVERIFY(Fixtures::write(file, "<?xml version=\"1.0\"?><FictionBook xmlns=\"http://www.gribuser.ru/xml/fictionbook/2.0\">"
                                      "<description><title-info><book-title>Three</book-title><lang>eng</lang></title-info></description>"
                                      "<body><section><p>Words.</p></section></body></FictionBook>"));
        QCOMPARE(Formats::readMeta(file).language, u"en"_s);
        QCOMPARE(machine.omabook({"add", "--library", machine.library, "--create", file}).code, 0);
        QCOMPARE(machine.omabook({"set", "--library", machine.library, "1", "--language", "dut"}).code, 0);
        Library library(machine.library);
        QVERIFY(library.open());
        QCOMPARE(library.book(1)->meta.language, u"nl"_s);
    }
};

QTEST_MAIN(LanguageCodeTests)
#include "languagecode_tests.moc"
