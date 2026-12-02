// What becomes of what a scan read (#382), and when a catalog's answer to a
// title someone typed of a finding is sure (#398): the rules, asked directly,
// case by case.

#include <QtTest>

#include "scandecision.h"

using namespace ScanDecision;
using Scans::Finding;

namespace {

// A barcode read somewhere in a photo, and what the lookup said of it.
[[nodiscard]] Seen sure(const QString &isbn, qint64 book, const QString &work = {}) {
    return {.reading = {.area = QRectF(0.1, 0.1, 0.2, 0.05), .read = Scans::BarcodeRead{.isbn = isbn}},
            .looked = Known{.book = book, .work = work.isEmpty() ? isbn : work}};
}
[[nodiscard]] Seen unsure(const QString &isbn, Finding::Why why) {
    return {.reading = {.area = QRectF(0.1, 0.1, 0.2, 0.05), .read = Scans::BarcodeRead{.isbn = isbn}}, .looked = std::unexpected(why)};
}

// What a catalog says of a book: its title and who wrote it.
using Sure = std::expected<qsizetype, Finding::Why>;
[[nodiscard]] BookMeta answer(const QString &title, const QStringList &authors) {
    BookMeta meta;
    meta.title = title;
    meta.authors = authors;
    return meta;
}

const QString dispossessed = "9780306406157";
const QString lathe = "9781416556961";

} // namespace

class ScanDecisionTests : public QObject {
    Q_OBJECT

private slots:
    void nothingSeenDecidesNothing() { QCOMPARE(decide({}).outcomes, QList<Outcome>{}); }

    void aBookTheLibraryHasGainsACopy() { QCOMPARE(decide({sure(dispossessed, 7)}).outcomes, QList<Outcome>{CopyOfBook{.book = 7}}); }

    void aBookTheLibraryHasNotIsANewBook() { QCOMPARE(decide({sure(dispossessed, 0)}).outcomes, QList<Outcome>{NewBook{}}); }

    void whatNoCatalogKnowsWaits() {
        QCOMPARE(decide({unsure(dispossessed, Finding::Why::Unknown)}).outcomes, QList<Outcome>{Wait{.why = Finding::Why::Unknown}});
    }

    void whatCouldNotBeLookedUpWaitsAndSaysSo() {
        QCOMPARE(decide({unsure(dispossessed, Finding::Why::NotLookedUp)}).outcomes,
                 QList<Outcome>{Wait{.why = Finding::Why::NotLookedUp}});
    }

    void theSameBookSeenTwiceIsTwoCopiesOfIt() {
        // Two of the library's book on the table: two copies.
        QCOMPARE(decide({sure(dispossessed, 7), sure(dispossessed, 7)}).outcomes,
                 (QList<Outcome>{CopyOfBook{.book = 7}, CopyOfBook{.book = 7}}));
    }

    void aNewBookSeenTwiceIsOneBookWithTwoCopies() {
        // The second is no second new book, also with something else seen between them.
        QCOMPARE(
            decide({sure(lathe, 0), sure(dispossessed, 0), unsure("9791090636071", Finding::Why::Unknown), sure(dispossessed, 0)}).outcomes,
            (QList<Outcome>{NewBook{}, NewBook{}, Wait{.why = Finding::Why::Unknown}, CopyOfNewBook{.first = 1}}));
    }

    void twoEditionsOfOneNewBookAreOneBook() {
        // Two ISBNs the lookup says are of one work the library has not.
        QCOMPARE(decide({sure(dispossessed, 0, "the dispossessed|ursula k le guin"),
                         sure("9781861972712", 0, "the dispossessed|ursula k le guin")})
                     .outcomes,
                 (QList<Outcome>{NewBook{}, CopyOfNewBook{.first = 0}}));
    }

    void eachReadingIsDecidedInItsPlace() {
        const Decided decided =
            decide({sure(dispossessed, 3), unsure(lathe, Finding::Why::Unknown), sure("9791090636071", 0), sure("9781861972712", 5)});
        QCOMPARE(decided.outcomes,
                 (QList<Outcome>{CopyOfBook{.book = 3}, Wait{.why = Finding::Why::Unknown}, NewBook{}, CopyOfBook{.book = 5}}));
    }

    void aTitleTypedIsTheOneAnswerThatAgreesWithIt() {
        // However the title is written, and with other books answered beside it.
        const QList<BookMeta> answers{answer("The Word for World Is Forest", {"Ursula K. Le Guin"}),
                                      answer("The Lathe of Heaven", {"Ursula K. Le Guin"})};
        QCOMPARE(agreeing({.title = "lathe of heaven", .authors = {}}, answers, true), Sure(1));
        QCOMPARE(agreeing({.title = "The Lathe of Heaven", .authors = {"Le Guin, Ursula K."}}, answers, true), Sure(1));
    }

    void severalAnswersOfOneWorkAreSure() {
        // Two catalogs know the same book, each in its own words: the first is taken.
        const QList<BookMeta> answers{answer("Solaris", {"Stanislaw Lem"}), answer("SOLARIS", {"Lem, Stanislaw"})};
        QCOMPARE(agreeing({.title = "Solaris", .authors = {}}, answers, true), Sure(0));
    }

    void aTitleSeveralBooksHaveIsNotSureUntilTheAuthorIsTyped() {
        const QList<BookMeta> answers{answer("Solaris", {"Someone Else"}), answer("Solaris", {"Stanislaw Lem"})};
        QCOMPARE(agreeing({.title = "Solaris", .authors = {}}, answers, true), Sure(std::unexpected(Finding::Why::Several)));
        QCOMPARE(agreeing({.title = "Solaris", .authors = {"Stanislaw Lem"}}, answers, true), Sure(1));
        // An author none of them has is no book they know.
        QCOMPARE(agreeing({.title = "Solaris", .authors = {"Ursula K. Le Guin"}}, answers, true),
                 Sure(std::unexpected(Finding::Why::Unknown)));
    }

    void anAnswerThatDoesNotAgreeIsNoAnswer() {
        const QList<BookMeta> answers{answer("The Dispossessed: An Ambiguous Utopia", {"Ursula K. Le Guin"}),
                                      answer("The Lathe of Heaven", {"Ursula K. Le Guin"})};
        QCOMPARE(agreeing({.title = "Rocannon", .authors = {}}, answers, true), Sure(std::unexpected(Finding::Why::Unknown)));
        // A title that only agrees once a subtitle is left off is not sure.
        QCOMPARE(agreeing({.title = "The Dispossessed", .authors = {}}, answers, true), Sure(std::unexpected(Finding::Why::Unknown)));
        QCOMPARE(agreeing({.title = "Rocannon", .authors = {}}, {}, true), Sure(std::unexpected(Finding::Why::Unknown)));
        // A catalog that could not answer may be the one that knows it.
        QCOMPARE(agreeing({.title = "Rocannon", .authors = {}}, answers, false), Sure(std::unexpected(Finding::Why::NotLookedUp)));
        QCOMPARE(agreeing({.title = "Rocannon", .authors = {}}, {}, false), Sure(std::unexpected(Finding::Why::NotLookedUp)));
        // One that does agree is sure all the same.
        QCOMPARE(agreeing({.title = "The Lathe of Heaven", .authors = {}}, answers, false), Sure(1));
    }
};

QTEST_GUILESS_MAIN(ScanDecisionTests)
#include "scandecision_tests.moc"
