// What becomes of what a scan read (#382), also in a photo of a spot, which
// may have been scanned before (#399), and when a catalog's answer to a title
// someone typed of a finding is sure (#398): the rules, asked directly, case
// by case, with no model, catalog or library.

#include <QtTest>

#include "scandecision.h"

using namespace ScanDecision;
using Scans::Finding;

namespace {

// A barcode read somewhere in a photo (the first, unless said), and what the lookup said of it.
[[nodiscard]] Seen sure(const QString &isbn, qint64 book, const QString &work = {}, qsizetype photo = 0) {
    return {.reading = {.area = QRectF(0.1, 0.1, 0.2, 0.05), .read = Scans::BarcodeRead{.isbn = isbn}},
            .looked = Known{.book = book, .work = work.isEmpty() ? isbn : work},
            .photo = photo};
}
[[nodiscard]] Seen unsure(const QString &isbn, Finding::Why why, qsizetype photo = 0) {
    return {.reading = {.area = QRectF(0.1, 0.1, 0.2, 0.05), .read = Scans::BarcodeRead{.isbn = isbn}},
            .looked = std::unexpected(why),
            .photo = photo};
}
// The same, seen in the second photo.
[[nodiscard]] Seen inSecond(Seen seen) {
    seen.photo = 1;
    return seen;
}

// What becomes of what photos of no spot saw.
[[nodiscard]] QList<Outcome> outcomesOf(const QList<Seen> &seen) { return decide({.seen = seen, .spots = {}, .copies = {}}).outcomes; }

// A paper copy the library has, of a book, standing in a spot (none: empty), with its own ISBN when it has one.
[[nodiscard]] Standing copy(qint64 copy, qint64 book, const QString &spot, const QString &isbn = {}) {
    return {.copy = copy, .book = book, .isbn = isbn, .spot = spot};
}

// Three spots, by their ids.
const QString study = "sp:study";
const QString hall = "sp:hall";
const QString attic = "sp:attic";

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
    void nothingSeenDecidesNothing() { QCOMPARE(outcomesOf({}), QList<Outcome>{}); }

    void aBookTheLibraryHasGainsACopy() { QCOMPARE(outcomesOf({sure(dispossessed, 7)}), QList<Outcome>{CopyOfBook{.book = 7}}); }

    void aBookTheLibraryHasNotIsANewBook() { QCOMPARE(outcomesOf({sure(dispossessed, 0)}), QList<Outcome>{NewBook{}}); }

    void whatNoCatalogKnowsWaits() {
        QCOMPARE(outcomesOf({unsure(dispossessed, Finding::Why::Unknown)}), QList<Outcome>{Wait{.why = Finding::Why::Unknown}});
    }

    void whatCouldNotBeLookedUpWaitsAndSaysSo() {
        QCOMPARE(outcomesOf({unsure(dispossessed, Finding::Why::NotLookedUp)}), QList<Outcome>{Wait{.why = Finding::Why::NotLookedUp}});
    }

    void theSameBookSeenTwiceIsTwoCopiesOfIt() {
        // Two of the library's book on the table: two copies.
        QCOMPARE(outcomesOf({sure(dispossessed, 7), sure(dispossessed, 7)}),
                 (QList<Outcome>{CopyOfBook{.book = 7}, CopyOfBook{.book = 7}}));
    }

    void aNewBookSeenTwiceIsOneBookWithTwoCopies() {
        // The second is no second new book, also with something else seen between them.
        QCOMPARE(outcomesOf({sure(lathe, 0), sure(dispossessed, 0), unsure("9791090636071", Finding::Why::Unknown), sure(dispossessed, 0)}),
                 (QList<Outcome>{NewBook{}, NewBook{}, Wait{.why = Finding::Why::Unknown}, CopyOfNewBook{.first = 1}}));
    }

    void twoEditionsOfOneNewBookAreOneBook() {
        // Two ISBNs the lookup says are of one work the library has not.
        QCOMPARE(outcomesOf({sure(dispossessed, 0, "the dispossessed|ursula k le guin"),
                             sure("9781861972712", 0, "the dispossessed|ursula k le guin")}),
                 (QList<Outcome>{NewBook{}, CopyOfNewBook{.first = 0}}));
    }

    void eachReadingIsDecidedInItsPlace() {
        const QList<Outcome> decided =
            outcomesOf({sure(dispossessed, 3), unsure(lathe, Finding::Why::Unknown), sure("9791090636071", 0), sure("9781861972712", 5)});
        QCOMPARE(decided, (QList<Outcome>{CopyOfBook{.book = 3}, Wait{.why = Finding::Why::Unknown}, NewBook{}, CopyOfBook{.book = 5}}));
    }

    void photosOfNoSpotAreNotTakenToOverlap() {
        // Two photos of a table, say, of no spot: the same book in each is two copies, as before.
        QCOMPARE(outcomesOf({sure(dispossessed, 7), inSecond(sure(dispossessed, 7))}),
                 (QList<Outcome>{CopyOfBook{.book = 7}, CopyOfBook{.book = 7}}));
    }

    // Into a spot (#399).

    void aBookWithACopyInTheSpotGainsNone() {
        const Decided decided = decide({.seen = {sure(dispossessed, 7)}, .spots = {study}, .copies = {copy(1, 7, study, dispossessed)}});
        QCOMPARE(decided.outcomes, (QList<Outcome>{ThisCopy{.copy = 1, .completes = false, .places = false}}));
        QCOMPARE(decided.notSeen, QList<qint64>{});
    }

    void theSameBookTwiceInOnePhotoIsTwoCopies() {
        // One copy of it stands there: the second seen is a second copy, added.
        const Decided decided =
            decide({.seen = {sure(dispossessed, 7), sure(dispossessed, 7)}, .spots = {study}, .copies = {copy(1, 7, study, dispossessed)}});
        QCOMPARE(decided.outcomes, (QList<Outcome>{ThisCopy{.copy = 1, .completes = false, .places = false}, CopyOfBook{.book = 7}}));
        // Two there and both seen: none added.
        QCOMPARE(decide({.seen = {sure(dispossessed, 7), sure(dispossessed, 7)},
                         .spots = {study},
                         .copies = {copy(1, 7, study, dispossessed), copy(2, 7, study, dispossessed)}})
                     .outcomes,
                 (QList<Outcome>{ThisCopy{.copy = 1, .completes = false, .places = false},
                                 ThisCopy{.copy = 2, .completes = false, .places = false}}));
    }

    void overlappingPhotosOfOneSpotSeeEachCopyOnce() {
        // Two photos of the study: the book the library has and a new one are in both; the second photo has a
        // second copy of the library's book too, which the first did not reach.
        const Decided decided = decide({.seen = {sure(dispossessed, 7), sure(lathe, 0), inSecond(sure(lathe, 0)),
                                                 inSecond(sure(dispossessed, 7)), inSecond(sure(dispossessed, 7))},
                                        .spots = {study, study},
                                        .copies = {}});
        QCOMPARE(decided.outcomes,
                 (QList<Outcome>{CopyOfBook{.book = 7}, NewBook{}, SameAs{.first = 1}, SameAs{.first = 0}, CopyOfBook{.book = 7}}));
    }

    // Frames of a video (#387).

    void framesOfOneTakeOverlapAsPhotosOfOneSpotDo() {
        // Two frames of one video of no spot: what both saw is one copy; two of a book in one frame are two.
        const Decided decided = decide({.seen = {sure(dispossessed, 7), sure(lathe, 0), inSecond(sure(lathe, 0)),
                                                 inSecond(sure(dispossessed, 7)), inSecond(sure(dispossessed, 7))},
                                        .spots = {},
                                        .copies = {},
                                        .takes = {1, 1}});
        QCOMPARE(decided.outcomes,
                 (QList<Outcome>{CopyOfBook{.book = 7}, NewBook{}, SameAs{.first = 1}, SameAs{.first = 0}, CopyOfBook{.book = 7}}));
    }

    void framesOfTwoTakesOrAPhotoBesideOneDoNotOverlap() {
        for (const QList<qsizetype> &takes : {QList<qsizetype>{1, 2}, QList<qsizetype>{1, 0}, QList<qsizetype>{0, 1}})
            QCOMPARE(decide({.seen = {sure(lathe, 0), inSecond(sure(lathe, 0))}, .spots = {}, .copies = {}, .takes = takes}).outcomes,
                     (QList<Outcome>{NewBook{}, CopyOfNewBook{.first = 0}}));
    }

    void framesOfATakeIntoASpotAreFoundThere() {
        // The spot's own rules go first: the copy there is seen, once, in both frames.
        const Decided decided = decide({.seen = {sure(dispossessed, 7), inSecond(sure(dispossessed, 7))},
                                        .spots = {study, study},
                                        .copies = {copy(1, 7, study, dispossessed)},
                                        .takes = {1, 1}});
        QCOMPARE(decided.outcomes, (QList<Outcome>{ThisCopy{.copy = 1, .completes = false, .places = false}, SameAs{.first = 0}}));
    }

    void photosOfTwoSpotsDoNotOverlap() {
        // The same new book in the study and in the hall: two copies of one book, one in each.
        QCOMPARE(decide({.seen = {sure(lathe, 0), inSecond(sure(lathe, 0))}, .spots = {study, hall}, .copies = {}}).outcomes,
                 (QList<Outcome>{NewBook{}, CopyOfNewBook{.first = 0}}));
    }

    void aBookWhoseCopiesStandElsewhereAsksWhetherOneMoved() {
        const Decided decided = decide({.seen = {sure(dispossessed, 7)}, .spots = {study}, .copies = {copy(1, 7, hall, dispossessed)}});
        QCOMPARE(decided.outcomes, QList<Outcome>{MovedOrSecond{.copy = 1}});
        // The hall was not scanned: its copy is not "not seen".
        QCOMPARE(decided.notSeen, QList<qint64>{});
        // Seen twice, with one copy in the hall and one in the attic: each is asked of; a third is a third copy.
        QCOMPARE(decide({.seen = {sure(dispossessed, 7), sure(dispossessed, 7), sure(dispossessed, 7)},
                         .spots = {study},
                         .copies = {copy(1, 7, hall), copy(2, 7, attic, dispossessed)}})
                     .outcomes,
                 (QList<Outcome>{MovedOrSecond{.copy = 2}, MovedOrSecond{.copy = 1}, CopyOfBook{.book = 7}}));
    }

    void aCopyThereGoesBeforeOneElsewhere() {
        QCOMPARE(decide({.seen = {sure(dispossessed, 7)}, .spots = {study}, .copies = {copy(1, 7, hall), copy(2, 7, study)}}).outcomes,
                 (QList<Outcome>{ThisCopy{.copy = 2, .completes = true, .places = false}}));
    }

    void aCopyThatStoodInNoSpotStandsThere() {
        QCOMPARE(decide({.seen = {sure(dispossessed, 7)}, .spots = {study}, .copies = {copy(1, 7, hall), copy(2, 7, {}, dispossessed)}})
                     .outcomes,
                 (QList<Outcome>{ThisCopy{.copy = 2, .completes = false, .places = true}}));
    }

    void copiesThereThatWereNotSeenAreListed() {
        // Of the study's three copies one is seen; a copy in the hall and one in no spot are not the study's.
        const Decided decided =
            decide({.seen = {sure(dispossessed, 7), unsure("9791090636071", Finding::Why::Unknown)},
                    .spots = {study},
                    .copies = {copy(1, 7, study), copy(2, 8, study), copy(3, 9, hall), copy(4, 8, {}), copy(5, 9, study)}});
        QCOMPARE(decided.outcomes,
                 (QList<Outcome>{ThisCopy{.copy = 1, .completes = true, .places = false}, Wait{.why = Finding::Why::Unknown}}));
        QCOMPARE(decided.notSeen, (QList<qint64>{2, 5}));
    }

    void aBarcodeCompletesACopyThereWithoutAnIsbn() {
        QCOMPARE(decide({.seen = {sure(dispossessed, 7)}, .spots = {study}, .copies = {copy(1, 7, study)}}).outcomes,
                 (QList<Outcome>{ThisCopy{.copy = 1, .completes = true, .places = false}}));
    }

    void aCopyOfTheIsbnReadGoesBeforeOneWithout() {
        const Decided decided =
            decide({.seen = {sure(dispossessed, 7)}, .spots = {study}, .copies = {copy(1, 7, study), copy(2, 7, study, dispossessed)}});
        QCOMPARE(decided.outcomes, (QList<Outcome>{ThisCopy{.copy = 2, .completes = false, .places = false}}));
        QCOMPARE(decided.notSeen, QList<qint64>{1});
    }

    void aCopyOfAnotherEditionIsAnotherCopy() {
        // The study's copy of the book has another ISBN: what was read is a copy of its own, there and elsewhere.
        const Decided decided =
            decide({.seen = {sure(dispossessed, 7)}, .spots = {study}, .copies = {copy(1, 7, study, lathe), copy(2, 7, hall, lathe)}});
        QCOMPARE(decided.outcomes, QList<Outcome>{CopyOfBook{.book = 7}});
        QCOMPARE(decided.notSeen, QList<qint64>{1});
    }

    void whatIsNotSureWaitsInASpotToo() {
        const Decided decided = decide(
            {.seen = {unsure(dispossessed, Finding::Why::NotLookedUp)}, .spots = {study}, .copies = {copy(1, 7, study, dispossessed)}});
        QCOMPARE(decided.outcomes, QList<Outcome>{Wait{.why = Finding::Why::NotLookedUp}});
        QCOMPARE(decided.notSeen, QList<qint64>{1});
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
