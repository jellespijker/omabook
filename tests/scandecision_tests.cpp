// What becomes of what a scan read (#382): the rules, asked directly, case by case.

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
};

QTEST_GUILESS_MAIN(ScanDecisionTests)
#include "scandecision_tests.moc"
