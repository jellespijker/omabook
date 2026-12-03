// How a book is held (#392): as a file, on paper, both, or neither when it
// is only known of, and the filter over it that the shelf's "held" and a
// search's "is:" both ask.

#include <QtTest>
#include <optional>

#include "bookheld.h"
#include "library.h"

namespace {

[[nodiscard]] Book book(const QStringList &formats, bool paper) {
    Book made;
    made.formats = formats;
    made.paper = paper;
    return made;
}

} // namespace

class BookHeldTests : public QObject {
    Q_OBJECT

private slots:
    void aBookIsHeldAsAFileOnPaperBothOrNeither() {
        QCOMPARE(book({"epub"}, false).held(), "digital");
        QCOMPARE(book({}, true).held(), "paper");
        QCOMPARE(book({"epub", "pdf"}, true).held(), "both");
        QCOMPARE(book({}, false).held(), "none");
    }

    void theFilterPassesEachWayABookIsHeld_data() {
        QTest::addColumn<QStringList>("formats");
        QTest::addColumn<bool>("paper");
        QTest::addColumn<bool>("digital");
        QTest::addColumn<bool>("onPaper");
        QTest::addColumn<bool>("wished");
        QTest::newRow("a file") << QStringList{"epub"} << false << true << false << false;
        QTest::newRow("paper") << QStringList{} << true << false << true << false;
        // A book held both ways is found under either, and is no wish.
        QTest::newRow("both") << QStringList{"epub"} << true << true << true << false;
        QTest::newRow("neither") << QStringList{} << false << false << false << true;
    }

    void theFilterPassesEachWayABookIsHeld() {
        QFETCH(QStringList, formats);
        QFETCH(bool, paper);
        const Book one = book(formats, paper);
        QTEST(BookHeld::passes(one, BookHeld::Way::Digital), "digital");
        QTEST(BookHeld::passes(one, BookHeld::Way::Paper), "onPaper");
        QTEST(BookHeld::passes(one, BookHeld::Way::Wishlist), "wished");
    }

    void aWayGoesByItsName() {
        QCOMPARE(BookHeld::named(u"digital"), std::optional(BookHeld::Way::Digital));
        QCOMPARE(BookHeld::named(u"paper"), std::optional(BookHeld::Way::Paper));
        QCOMPARE(BookHeld::named(u"wishlist"), std::optional(BookHeld::Way::Wishlist));
        QCOMPARE(BookHeld::named(u"lent"), std::optional(BookHeld::Way::Lent));
        // What a book's held() says of one held both ways, or neither, is no way to filter by.
        QCOMPARE(BookHeld::named(u"both"), std::nullopt);
        QCOMPARE(BookHeld::named(u"none"), std::nullopt);
        QCOMPARE(BookHeld::named(u"Paper"), std::nullopt);
        QCOMPARE(BookHeld::names.size(), 4);
    }

    // Lent out is what the loans say, handed in; without them no book is (#376).
    void aBookIsLentOutWhenTheLoansSaySo() {
        Book out = book({}, true);
        out.id = 7;
        const Book home = book({}, true);
        const BookHeld::LentOut lent = [](const Book &book) { return book.id == 7; };
        QVERIFY(BookHeld::passes(out, BookHeld::Way::Lent, lent));
        QVERIFY(!BookHeld::passes(home, BookHeld::Way::Lent, lent));
        QVERIFY(!BookHeld::passes(out, BookHeld::Way::Lent));
        QVERIFY(!out.matches("is:lent"));
    }

    void aSearchAsksTheSameFilter() {
        const Book file = book({"epub"}, false), both = book({"epub"}, true), wish = book({}, false);
        QVERIFY(file.matches("is:digital") && !file.matches("is:paper") && !file.matches("is:wishlist"));
        QVERIFY(both.matches("is:digital") && both.matches("is:paper") && !both.matches("is:wishlist"));
        QVERIFY(wish.matches("is:wishlist") && !wish.matches("is:digital") && !wish.matches("is:paper"));
        // A search's word is taken in either case; one that names no way finds nothing.
        QVERIFY(both.matches("is:PAPER"));
        QVERIFY(!both.matches("is:both") && !wish.matches("is:none"));
    }
};

QTEST_MAIN(BookHeldTests)
#include "bookheld_tests.moc"
