// The window's lending desk, the seam the lend form, the take-back dialog, the
// library card and the Loans view ask (#376, #411): the days a form takes in
// the desktop's way of writing them, two open loans of one copy each shown
// and each taken back, a loan put right and taken out of the history, and
// what is said when there is no library or no such loan, in the window's
// words. The day is set, never read from the clock.

#include <QDate>
#include <QLocale>
#include <QTemporaryDir>
#include <QtTest>

#include "lendingdesk.h"
#include "library.h"
#include "loans.h"
#include "loansview.h"
#include "papercopies.h"

namespace {

// A library with one paper book, "The Lighthouse", of one copy, and a desk on 10 March 2026.
struct Shelf {
    QTemporaryDir dir;
    Library library{dir.filePath("Library")};
    LendingDesk desk{[this] { return &library; }};
    qint64 book = 0;
    qint64 copy = 0;

    Shelf() {
        if (!library.open())
            qFatal("no library");
        BookMeta meta;
        meta.title = "The Lighthouse";
        book = library.addEntry(meta, true).id;
        copy = PaperCopies::of(library, book).value(0).id;
        desk.setToday(QDate(2026, 3, 10));
    }
    [[nodiscard]] QList<Loan> loans() const { return Loans::ofBook(Loans::all(library), book); }
};

// The desktop's language, for as long as it lives.
struct Speaking {
    QLocale before;
    explicit Speaking(const char *locale) { QLocale::setDefault(QLocale(QString::fromLatin1(locale))); }
    ~Speaking() { QLocale::setDefault(before); }
    Speaking(const Speaking &) = delete;
    Speaking &operator=(const Speaking &) = delete;
    Speaking(Speaking &&) = delete;
    Speaking &operator=(Speaking &&) = delete;
};

} // namespace

class LendingDeskTests : public QObject {
    Q_OBJECT

private slots:
    // A Dutch reader types 08-03-2026, a German 08.03.2026; the forms start
    // with today written so; 2026-03-08 is taken from anyone (#411).
    void aDayIsTypedAsTheDesktopWritesOne() {
        {
            const Speaking dutch("nl_NL");
            Shelf shelf;
            QCOMPARE(shelf.desk.written("2026-03-10"), QString("10-03-2026"));
            QVERIFY(shelf.desk.isDay("08-03-2026"));
            QVERIFY(shelf.desk.isDay("2026-03-08"));
            QVERIFY(!shelf.desk.isDay("8 maart"));
            QCOMPARE(shelf.desk.lend(shelf.copy, "Ada", "08-03-2026", {}, "01-04-2026"), QString());
            const Loan lent = shelf.loans().value(0);
            QCOMPARE(lent.lent, QDate(2026, 3, 8));
            QCOMPARE(lent.due, QDate(2026, 4, 1));
            QCOMPARE(shelf.desk.takeBack(lent.id, "09-03-2026"), QString());
            QCOMPARE(shelf.loans().value(0).ended, QDate(2026, 3, 9));
        }
        const Speaking german("de_DE");
        Shelf shelf;
        QCOMPARE(shelf.desk.written("2026-03-10"), QString("10.03.2026"));
        QCOMPARE(shelf.desk.lend(shelf.copy, "Ada", "2026-03-08", {}, {}), QString());
        QCOMPARE(shelf.loans().value(0).lent, QDate(2026, 3, 8));
    }

    // Lent on two computers while apart: the copy has two loans open, each
    // shown, and each taken back on its own (story 46).
    void twoOpenLoansOfOneCopyAreEachTakenBack() {
        Shelf shelf;
        QCOMPARE(shelf.desk.lend(shelf.copy, "Peter", "2026-03-01", {}, {}), QString());
        const QString peter = shelf.loans().value(0).id;
        QCOMPARE(shelf.desk.takeBack(peter, "2026-03-02"), QString());
        QCOMPARE(shelf.desk.lend(shelf.copy, "Ada", "2026-03-03", {}, {}), QString());
        // As the other computer's loan arrives: Peter's open again beside Ada's.
        QVERIFY(Loans::correct(shelf.library, peter, {.borrower = {}, .lent = {}, .note = {}, .due = {}, .ended = QDate()}));
        shelf.desk.forget();

        const QVariantList copies = shelf.desk.copies(shelf.book);
        QCOMPARE(copies.size(), 1);
        QCOMPARE(copies.first().toMap().value("home").toBool(), false);
        QStringList borrowers;
        for (const QVariant &loan : copies.first().toMap().value("loans").toList())
            borrowers << loan.toMap().value("borrower").toString();
        QCOMPARE(borrowers, (QStringList{"Peter", "Ada"}));
        QCOMPARE(shelf.desk.cards(shelf.book).first().toMap().value("open").toStringList().size(), 2);
        QVERIFY(shelf.desk.atHome(shelf.book).isEmpty());

        QCOMPARE(shelf.desk.takeBack(peter, "2026-03-09"), QString());
        QCOMPARE(shelf.desk.copies(shelf.book).first().toMap().value("loans").toList().size(), 1);
        const QString ada = shelf.desk.cards(shelf.book).first().toMap().value("open").toStringList().value(0);
        QCOMPARE(shelf.desk.loan(ada).value("borrower").toString(), QString("Ada"));
        QCOMPARE(shelf.desk.takeBack(ada, "2026-03-09"), QString());
        QCOMPARE(shelf.desk.atHome(shelf.book).size(), 1);
        QVERIFY(Loans::out(shelf.loans()).isEmpty());
    }

    // A loan is put right afterwards, and one entered by mistake taken out of
    // the history (stories 19, 20).
    void aLoanIsPutRightAndRemoved() {
        Shelf shelf;
        QCOMPARE(shelf.desk.lend(shelf.copy, "Petr", "2026-03-01", "at the ofice", "2026-03-20"), QString());
        const QString loan = shelf.loans().value(0).id;
        QCOMPARE(shelf.desk.correct(loan, "Peter", "2026-03-02", "at the office", {}), QString());
        const Loan corrected = shelf.loans().value(0);
        QCOMPARE(corrected.borrower, QString("Peter"));
        QCOMPARE(corrected.lent, QDate(2026, 3, 2));
        QCOMPARE(corrected.note, QString("at the office"));
        QVERIFY(!corrected.due.isValid());
        QVERIFY(corrected.open());
        // A day that is none is refused, and nothing changes.
        QVERIFY(!shelf.desk.correct(loan, "Peter", "someday", {}, {}).isEmpty());
        QCOMPARE(shelf.loans().value(0).lent, QDate(2026, 3, 2));

        QCOMPARE(shelf.desk.remove(loan), QString());
        QVERIFY(shelf.loans().isEmpty());
        QVERIFY(shelf.desk.loan(loan).isEmpty());
        QCOMPARE(shelf.desk.atHome(shelf.book).size(), 1);
    }

    // What the window says is in its own words: no command to type (#411).
    void aLoanThatIsNoneIsSaidInTheWindowsWords() {
        Shelf shelf;
        QCOMPARE(shelf.desk.takeBack("nosuchloan", "2026-03-10"), QString("There is no loan nosuchloan, or more than one starts so."));
        QCOMPARE(shelf.desk.remove("nosuchloan"), QString("There is no loan nosuchloan, or more than one starts so."));
    }

    // With no library open, that is what is said, not that a copy or a
    // borrower is none (#411).
    void withNoLibraryOpenThatIsWhatIsSaid() {
        LendingDesk desk([] { return static_cast<Library *>(nullptr); });
        const QString none("No library is open.");
        QCOMPARE(desk.lend(1, "Ada", "2026-03-10", {}, {}), none);
        QCOMPARE(desk.takeBack("a1b2", "2026-03-10"), none);
        QCOMPARE(desk.correct("a1b2", "Ada", "2026-03-10", {}, {}), none);
        QCOMPARE(desk.remove("a1b2"), none);
        LoansView view;
        QCOMPARE(view.renameBorrower("Ada", "Ada L."), none);
    }
};

QTEST_GUILESS_MAIN(LendingDeskTests)
#include "lendingdesk_tests.moc"
