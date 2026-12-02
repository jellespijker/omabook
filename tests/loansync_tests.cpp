// The loans of one's paper copies between one's own computers (#374): a
// loan, its correction and its end travel; what two computers each say of one
// loan both hold; the same copy lent on both while apart is two loans; and no
// loan, nor a borrower's name, is in a space that is shared or published.

#include <QDate>
#include <QDir>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>
#include <algorithm>

#include "changelog.h"
#include "fixtures.h"
#include "library.h"
#include "loans.h"
#include "papercopies.h"
#include "publishedspace.h"
#include "remote.h"
#include "replication.h"
#include "sharedspace.h"
#include "sharedspaces.h"
#include "spaceparts.h"
#include "spaces.h"
#include "sync.h"

namespace {

[[nodiscard]] QDate day(int month, int ofMonth) { return {2026, month, ofMonth}; }

// How many operations a library's log holds of loans.
[[nodiscard]] qint64 loanOps(const Library &library) {
    QSqlQuery query = ChangeLog::query(library, "SELECT COUNT(*) FROM live_ops WHERE entity = 'loan'");
    return query.next() ? query.value(0).toLongLong() : -1;
}

// A library's loans as a person reads them, one a line: who, since when,
// where, due when and how it ended.
[[nodiscard]] QStringList told(const Library &library) {
    QStringList lines;
    for (const Loan &loan : Loans::all(library)) {
        QStringList words{loan.borrower, loan.lent.toString(Qt::ISODate)};
        if (!loan.note.isEmpty())
            words << loan.note;
        if (loan.due.isValid())
            words << "due " + loan.due.toString(Qt::ISODate);
        if (loan.end == Loan::End::Returned)
            words << "back " + loan.ended.toString(Qt::ISODate);
        if (loan.end == Loan::End::WrittenOff)
            words << "gone " + loan.ended.toString(Qt::ISODate);
        lines << words.join(", ");
    }
    lines.sort();
    return lines;
}

// Whether any of the operations is of a loan, or says one of `words`.
[[nodiscard]] bool speaksOfLoans(const QList<SpaceOperation> &ops, const QStringList &words) {
    return std::ranges::any_of(ops, [&words](const SpaceOperation &op) {
        return op.entity == "loan" || std::ranges::any_of(words, [&op](const QString &word) {
                   return op.id.contains(word) || op.field.contains(word) || op.value.contains(word);
               });
    });
}

// Two libraries of one person with the same book, which each has one paper
// copy of, synced once so they are paired. "There" is this build's omabook
// behind a stand-in ssh.
struct TwoComputers {
    TwoComputers() : here(dir.filePath("Here")), there(dir.filePath("There")) {
        QVERIFY(Fixtures::epub(dir.filePath("shared.epub"), "On Two Shelves"));
        QVERIFY(Fixtures::epub(dir.filePath("other.epub"), "Only There"));
        QVERIFY(here.open() && there.open());
        // There holds another book first, so the one book has another number on each side.
        QVERIFY(there.add(dir.filePath("other.epub")).id > 0);
        mine = here.add(dir.filePath("shared.epub")).id;
        theirs = there.add(dir.filePath("shared.epub")).id;
        const auto copy = PaperCopies::add(here, mine);
        QVERIFY(copy);
        copyHere = copy->id;
        ssh = Fixtures::standInSsh(dir.path(), OMABOOK_BINARY);
        QVERIFY2(sync().isEmpty(), "the first sync");
        const QList<PaperCopy> copies = PaperCopies::of(there, theirs);
        QCOMPARE(copies.size(), 1);
        copyThere = copies.first().id;
    }

    // Each command there within two minutes: one that hangs is a sync's problem, said, never a test that waits.
    [[nodiscard]] Remote remote() const { return Remote("laptop:" + dir.filePath("There"), {"timeout", "120", ssh}); }
    // A sync from here, and what went wrong with it.
    [[nodiscard]] QString sync() { return syncLibrary(here, remote()).problems.join('\n'); }

    QTemporaryDir dir;
    Library here, there;
    QString ssh;
    qint64 mine = 0, theirs = 0, copyHere = 0, copyThere = 0;
};

} // namespace

class LoanSyncTests : public QObject {
    Q_OBJECT

private slots:
    // A loan made here is a loan there, of the same copy of the same book;
    // put right there and taken back here, it reads the same on both; and a
    // sync with nothing new writes nothing.
    void aLoanItsCorrectionAndItsEndTravel() {
        TwoComputers two;
        const auto lent =
            Loans::lend(two.here, {.copy = two.copyHere, .borrower = "Peter", .lent = day(3, 2), .note = "at the office", .due = {}});
        QVERIFY2(lent, qPrintable(Fixtures::whyNot(lent)));
        QCOMPARE(two.sync(), QString());
        QCOMPARE(told(two.there), QStringList{"Peter, 2026-03-02, at the office"});
        const Loan there = Loans::all(two.there).first();
        QCOMPARE(there.id, lent->id);
        QCOMPARE(there.copy, two.copyThere);
        QCOMPARE(there.book, two.theirs);
        QVERIFY(there.copyHere);
        QCOMPARE(Loans::summary(two.there, two.theirs, day(3, 10)).state(), LoanSummary::State::AllOut);

        // Again: nothing to do, nothing written into either log.
        const qint64 opsHere = loanOps(two.here), opsThere = loanOps(two.there);
        QVERIFY(opsHere > 0);
        QCOMPARE(two.sync(), QString());
        QCOMPARE(loanOps(two.here), opsHere);
        QCOMPARE(loanOps(two.there), opsThere);

        // Put right on the other computer: the day it was lent, and a day it is due.
        QVERIFY(Loans::correct(two.there, there.id, {.borrower = {}, .lent = day(3, 1), .note = {}, .due = day(4, 1), .ended = {}}));
        QCOMPARE(two.sync(), QString());
        QCOMPARE(told(two.here), QStringList{"Peter, 2026-03-01, at the office, due 2026-04-01"});
        QCOMPARE(Loans::summary(two.here, two.mine, day(4, 2)).state(), LoanSummary::State::Overdue);

        // Back on the shelf, said here.
        QVERIFY(Loans::takeBack(two.here, lent->id, day(4, 3)));
        QCOMPARE(two.sync(), QString());
        QCOMPARE(told(two.there), QStringList{"Peter, 2026-03-01, at the office, due 2026-04-01, back 2026-04-03"});
        QCOMPARE(told(two.here), told(two.there));
        QCOMPARE(Loans::summary(two.there, two.theirs, day(4, 4)).state(), LoanSummary::State::Home);
        QVERIFY(Loans::out(Loans::all(two.there)).isEmpty());

        // Entered by mistake after all: deleted there, gone here.
        QVERIFY(Loans::remove(two.there, lent->id));
        QCOMPARE(two.sync(), QString());
        QVERIFY(told(two.here).isEmpty() && told(two.there).isEmpty());
    }

    // While the two are apart the copy comes back, said on one computer, and
    // its note is put right on the other: both hold on both.
    void aReturnOnOneComputerAndACorrectionOnTheOtherBothHold() {
        TwoComputers two;
        const auto lent = Loans::lend(two.here, {.copy = two.copyHere, .borrower = "Ada", .lent = day(5, 1), .note = "at home", .due = {}});
        QVERIFY(lent);
        QCOMPARE(two.sync(), QString());
        QVERIFY(Loans::takeBack(two.here, lent->id, day(5, 20)));
        QVERIFY(
            Loans::correct(two.there, lent->id, {.borrower = {}, .lent = {}, .note = QString("at the station"), .due = {}, .ended = {}}));
        QCOMPARE(two.sync(), QString());
        QCOMPARE(told(two.here), QStringList{"Ada, 2026-05-01, at the station, back 2026-05-20"});
        QCOMPARE(told(two.there), told(two.here));
    }

    // The same copy lent on both computers before they met again: nothing
    // refuses the second loan when they do. Both are kept and shown, and
    // each is ended on its own. Lending it a third time is refused.
    void theSameCopyLentOnBothWhileApartLeavesTwoOpenLoans() {
        TwoComputers two;
        const auto here = Loans::lend(two.here, {.copy = two.copyHere, .borrower = "Peter", .lent = day(6, 1), .note = {}, .due = {}});
        const auto there = Loans::lend(two.there, {.copy = two.copyThere, .borrower = "Ada", .lent = day(6, 2), .note = {}, .due = {}});
        QVERIFY(here && there);
        for (int sync = 0; sync < 2; ++sync) {
            QCOMPARE(two.sync(), QString());
            const QStringList both{"Ada, 2026-06-02", "Peter, 2026-06-01"};
            QCOMPARE(told(two.here), both);
            QCOMPARE(told(two.there), both);
            QCOMPARE(Loans::out(Loans::ofCopy(Loans::all(two.here), two.copyHere)).size(), 2);
            QCOMPARE(Loans::out(Loans::ofCopy(Loans::all(two.there), two.copyThere)).size(), 2);
        }
        const auto third = Loans::lend(two.here, {.copy = two.copyHere, .borrower = "Grace", .lent = day(6, 3), .note = {}, .due = {}});
        QVERIFY(!third);
        QCOMPARE(third.error().code(), Failure::Code::CopyAlreadyLent);

        QVERIFY(Loans::takeBack(two.there, here->id, day(6, 10)));
        QCOMPARE(two.sync(), QString());
        QCOMPARE(told(two.here), (QStringList{"Ada, 2026-06-02", "Peter, 2026-06-01, back 2026-06-10"}));
        QCOMPARE(Loans::summary(two.here, two.mine, day(6, 11)).state(), LoanSummary::State::AllOut);
        QVERIFY(Loans::takeBack(two.here, there->id, day(6, 12)));
        QCOMPARE(two.sync(), QString());
        QCOMPARE(Loans::summary(two.there, two.theirs, day(6, 13)).state(), LoanSummary::State::Home);
    }

    // A borrower renamed here is renamed there, on every loan; renamed to a
    // name in use, the two are one borrower, and the old name is gone from
    // the names in use.
    void aBorrowerRenamedOrMergedHereIsSoThere() {
        TwoComputers two;
        const auto second = PaperCopies::add(two.here, two.mine);
        const auto third = PaperCopies::add(two.here, two.mine);
        QVERIFY(second && third);
        QVERIFY(Loans::lend(two.here, {.copy = two.copyHere, .borrower = "Peter", .lent = day(1, 5), .note = {}, .due = {}}));
        // Written as before, however it is typed.
        const auto again = Loans::lend(two.here, {.copy = second->id, .borrower = " peter ", .lent = day(1, 6), .note = {}, .due = {}});
        QVERIFY(again);
        QCOMPARE(again->borrower, QString("Peter"));
        QVERIFY(Loans::lend(two.here, {.copy = third->id, .borrower = "P. Jansen", .lent = day(1, 7), .note = {}, .due = {}}));
        QCOMPARE(two.sync(), QString());
        QCOMPARE(Loans::borrowers(Loans::all(two.there)), (QStringList{"P. Jansen", "Peter"}));

        QCOMPARE(Loans::renameBorrower(two.here, "Peter", "Peter J.").value_or(-1), 2);
        QCOMPARE(two.sync(), QString());
        QCOMPARE(Loans::borrowers(Loans::all(two.there)), (QStringList{"P. Jansen", "Peter J."}));
        QCOMPARE(Loans::ofBorrower(Loans::all(two.there), "peter j.").size(), 2);

        // To a name in use: one borrower, with the loans of both.
        QVERIFY(Loans::renameBorrower(two.there, "P. Jansen", "Peter J."));
        QCOMPARE(two.sync(), QString());
        QCOMPARE(Loans::borrowers(Loans::all(two.here)), QStringList{"Peter J."});
        QCOMPARE(Loans::ofBorrower(Loans::all(two.here), "Peter J.").size(), 3);
        const auto nobody = Loans::renameBorrower(two.here, "P. Jansen", "Someone");
        QVERIFY(!nobody);
        QCOMPARE(nobody.error().code(), Failure::Code::NoSuchBorrower);
    }

    // A copy removed on one computer while it is out is gone on the other,
    // and its loan stays on both, found under the book, open until it is ended.
    void aLoanOutlivesItsCopyOnBothComputers() {
        TwoComputers two;
        const auto lent = Loans::lend(two.here, {.copy = two.copyHere, .borrower = "Peter", .lent = day(2, 1), .note = {}, .due = {}});
        QVERIFY(lent);
        QCOMPARE(two.sync(), QString());
        const auto refused = Loans::removeCopy(two.there, two.copyThere);
        QVERIFY(!refused);
        QCOMPARE(refused.error().code(), Failure::Code::CopyLentOut);
        QVERIFY(Loans::removeCopy(two.there, two.copyThere, Loans::Lent::RemoveAnyway));
        QCOMPARE(two.sync(), QString());
        QVERIFY(PaperCopies::of(two.here, two.mine).isEmpty());
        for (const auto &[library, book] : {std::pair{&two.here, two.mine}, std::pair{&two.there, two.theirs}}) {
            const QList<Loan> loans = Loans::ofBook(Loans::all(*library), book);
            QCOMPARE(loans.size(), 1);
            QVERIFY(loans.first().open() && !loans.first().copyHere);
            // No copy of the book is out: there is none.
            QCOMPARE(Loans::summary(*library, book, day(2, 2)).state(), LoanSummary::State::Home);
        }
        QVERIFY(Loans::writeOff(two.here, lent->id, day(2, 20)));
        QCOMPARE(two.sync(), QString());
        QCOMPARE(told(two.there), QStringList{"Peter, 2026-02-01, gone 2026-02-20"});
    }

    // Two books merged on the other computer while a copy of the one merged
    // away is out: after a sync the loan is of the book kept, on both, and
    // still out.
    void aLoanOutlivesAMergeOfItsBookOnTheOtherComputer() {
        TwoComputers two;
        BookMeta meta;
        meta.title = "Folded In";
        meta.authors = {"Ann Writer"};
        const qint64 folded = two.here.addEntry(meta, true).id;
        const auto lent = Loans::lend(
            two.here,
            {.copy = PaperCopies::of(two.here, folded).value(0).id, .borrower = "Grace", .lent = day(9, 1), .note = {}, .due = {}});
        QVERIFY2(lent, qPrintable(Fixtures::whyNot(lent)));
        QCOMPARE(two.sync(), QString());
        const Loan arrived = Loans::all(two.there).value(0);
        QVERIFY(arrived.copyHere && arrived.book > 0 && arrived.book != two.theirs);
        QString error;
        QVERIFY2(two.there.merge(two.theirs, arrived.book, &error), qPrintable(error));
        QCOMPARE(two.sync(), QString());
        for (const auto &[library, book] : {std::pair{&two.here, two.mine}, std::pair{&two.there, two.theirs}}) {
            const QList<Loan> loans = Loans::ofBook(Loans::all(*library), book);
            QCOMPARE(loans.size(), 1);
            QCOMPARE(loans.first().borrower, QString("Grace"));
            QVERIFY(loans.first().open() && loans.first().copyHere);
            QCOMPARE(Loans::summary(*library, book, day(9, 2)).state(), LoanSummary::State::SomeOut);
        }
    }

    // A book with no file that each computer knows by another id, and each
    // has on paper, has one copy that each calls after its own id (ADR 0021).
    // A loan of it made there, by their name of the copy, is here a loan of
    // this computer's copy of the book.
    void aLoanOfACopyCalledByAnotherIdOfItsBookIsFoundHere() {
        QTemporaryDir dir;
        Library here(dir.filePath("Here")), there(dir.filePath("There"));
        QVERIFY(here.open() && there.open());
        BookMeta meta;
        meta.title = "Known Two Ways";
        meta.authors = {"Ann Writer"};
        const qint64 theirs = there.addEntry(meta, true).id;
        meta.isbn = "9781565048836";
        const qint64 mine = here.addEntry(meta, true).id;
        QVERIFY(there.setMeta(theirs, meta));
        const Remote remote("laptop:" + dir.filePath("There"), {"timeout", "120", Fixtures::standInSsh(dir.path(), OMABOOK_BINARY)});
        QVERIFY(syncLibrary(here, remote).problems.isEmpty());
        const qint64 copyHere = PaperCopies::of(here, mine).value(0).id, copyThere = PaperCopies::of(there, theirs).value(0).id;
        QVERIFY(copyHere > 0 && copyThere > 0);
        QVERIFY(PaperCopies::globalId(here, copyHere) != PaperCopies::globalId(there, copyThere));

        QVERIFY(Loans::lend(there, {.copy = copyThere, .borrower = "Ada", .lent = day(7, 1), .note = {}, .due = {}}));
        QVERIFY(syncLibrary(here, remote).problems.isEmpty());
        const QList<Loan> loans = Loans::all(here);
        QCOMPARE(loans.size(), 1);
        QCOMPARE(loans.first().copy, copyHere);
        QCOMPARE(loans.first().book, mine);
        QVERIFY(loans.first().copyHere);
        QCOMPARE(Loans::summary(here, mine, day(7, 2)).state(), LoanSummary::State::AllOut);
        // It is out: lending it here is refused, and so is removing it.
        QVERIFY(!Loans::lend(here, {.copy = copyHere, .borrower = "Peter", .lent = day(7, 3), .note = {}, .due = {}}));
        QVERIFY(!Loans::removeCopy(here, copyHere));
    }

    // Loans are one's own: with every part of a published space on, and in a
    // space shared with others, there is no loan and no borrower's name.
    void loansGoIntoNoPublishedOrSharedSpace() {
        QTemporaryDir dir;
        Library library(dir.filePath("ada/Library"));
        library.usePersonFile(dir.filePath("ada/home/omabook/person.key"));
        QVERIFY(library.open());
        BookMeta meta;
        meta.title = "On My Own Shelf";
        meta.authors = {"Ann Writer"};
        const qint64 book = library.addEntry(meta, true).id;
        const auto lent = Loans::lend(library, {.copy = PaperCopies::of(library, book).value(0).id,
                                                .borrower = "Peter Zonderling",
                                                .lent = day(8, 1),
                                                .note = "bij de zeilclub",
                                                .due = day(9, 1)});
        QVERIFY2(lent, qPrintable(Fixtures::whyNot(lent)));
        const QStringList words{"Zonderling", "zeilclub", lent->id};
        QVERIFY(speaksOfLoans(Replication::operations(library), words));
        const auto shelf = library.addCollection("Our books");
        QVERIFY(shelf && library.putInCollection(*shelf, book, true));

        const PublishedSpace::Parts everything = SpaceParts::Parts::fromNames(SpaceParts::names());
        const auto published = PublishedSpace::operations(library, *shelf, everything, "published:test");
        QVERIFY2(published, qPrintable(Fixtures::whyNot(published)));
        QVERIFY(std::ranges::any_of(*published, [](const SpaceOperation &op) { return op.value == "On My Own Shelf"; }));
        QVERIFY(!speaksOfLoans(*published, words));

        const QString folder = dir.filePath("Share");
        QVERIFY(QDir().mkpath(folder));
        const auto created = SharedSpaces::create(library, "Home", SpaceParts::names(), "Our books");
        QVERIFY2(created, qPrintable(Fixtures::whyNot(created)));
        const auto synced = SharedSpaces::sync(library, created->space.space, folder);
        QVERIFY2(synced, qPrintable(Fixtures::whyNot(synced)));
        const QList<SpaceOperation> held = SharedSpace::state(library, created->space.space).accepted;
        QVERIFY(std::ranges::any_of(held, [](const SpaceOperation &op) { return op.value == "On My Own Shelf"; }));
        QVERIFY(!speaksOfLoans(held, words));
    }
};

QTEST_GUILESS_MAIN(LoanSyncTests)
#include "loansync_tests.moc"
