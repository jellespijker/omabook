// The rules of a loan as a person at the command line and an agent meet
// them (#374): a copy lent and listed as of a day, what is refused and why,
// how much of a book is out, a lent copy removed only when told to, and the
// loans of two books kept when they are merged. The days are all given: no
// test here asks what day it is.

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>
#include <algorithm>

#include "library.h"
#include "mcpharness.h"
#include "papercopies.h"

using McpHarness::Machine;
using namespace Qt::StringLiterals;

namespace {

// A library with two paper books: one with two copies, one with one.
struct Shelf {
    Machine machine;
    qint64 mechanics = 0, statics = 0;
    qint64 first = 0, second = 0, only = 0;

    Shelf() {
        Library library(machine.library);
        if (!library.open())
            qFatal("no library");
        BookMeta meta;
        meta.title = "Mechanics of Materials";
        meta.authors = {"R. C. Hibbeler"};
        mechanics = library.addEntry(meta, true).id;
        meta.title = "Statics";
        statics = library.addEntry(meta, true).id;
        const auto another = PaperCopies::add(library, mechanics);
        if (!another)
            qFatal("no second copy");
        first = PaperCopies::of(library, mechanics).first().id;
        second = another->id;
        only = PaperCopies::of(library, statics).first().id;
    }

    [[nodiscard]] Machine::Ran run(QStringList arguments) const { return machine.omabook(arguments << "--library" << machine.library); }
    [[nodiscard]] Machine::Ran lend(qint64 copy, const QString &borrower, const QString &on, const QStringList &more = {}) const {
        return run(QStringList{"loans", "lend", QString::number(copy), borrower, "--on", on} + more);
    }
    // The loan a lending made, as JSON.
    [[nodiscard]] QJsonObject lendJson(qint64 copy, const QString &borrower, const QString &on, const QStringList &more = {}) const {
        return QJsonDocument::fromJson(lend(copy, borrower, on, QStringList(more) << "--json").output.toUtf8()).object();
    }
    // What `omabook loans` answers as of a day.
    [[nodiscard]] QJsonObject loans(const QString &asOf, const QStringList &more = {}) const {
        return QJsonDocument::fromJson(run(QStringList{"loans", "--json", "--as-of", asOf} + more).output.toUtf8()).object();
    }
    // How much of a book is out as of a day, as `omabook loans` says it; nothing for a book that is all at home.
    [[nodiscard]] QJsonObject summary(qint64 book, const QString &asOf) const {
        for (const QJsonValue one : loans(asOf).value("books").toArray())
            if (one.toObject().value("book").toInteger() == book)
                return one.toObject();
        return {};
    }
};

} // namespace

class LoanCliTests : public QObject {
    Q_OBJECT

private slots:
    // A copy lent on an earlier day, with where and until when, is listed
    // with all of it; whether it is overdue goes by the day asked about.
    void aCopyIsLentAndListedAsOfADay() {
        const Shelf shelf;
        const Machine::Ran lent = shelf.lend(shelf.first, "Peter", "2026-03-02", {"--note", "at the office", "--due", "2026-04-01"});
        QVERIFY2(lent.code == 0, qPrintable(lent.output + lent.errors));
        QVERIFY2(lent.output.contains("to Peter on 2026-03-02"), qPrintable(lent.output));

        const QJsonArray listed = shelf.loans("2026-03-10").value("loans").toArray();
        QCOMPARE(listed.size(), 1);
        const QJsonObject loan = listed.first().toObject();
        QCOMPARE(loan.value("borrower").toString(), QString("Peter"));
        QCOMPARE(loan.value("title").toString(), QString("Mechanics of Materials"));
        QCOMPARE(loan.value("book").toInteger(), shelf.mechanics);
        QCOMPARE(loan.value("copy").toInteger(), shelf.first);
        QCOMPARE(loan.value("lent").toString(), QString("2026-03-02"));
        QCOMPARE(loan.value("note").toString(), QString("at the office"));
        QCOMPARE(loan.value("due").toString(), QString("2026-04-01"));
        QCOMPARE(loan.value("end").toString(), QString("open"));
        QCOMPARE(loan.value("overdue").toBool(), false);
        // Due on the first of April: overdue from the second.
        QCOMPARE(shelf.loans("2026-04-01").value("loans").toArray().first().toObject().value("overdue").toBool(), false);
        QCOMPARE(shelf.loans("2026-04-02").value("loans").toArray().first().toObject().value("overdue").toBool(), true);

        // As a person reads it.
        const QString told = shelf.run({"loans", "--as-of", "2026-04-02"}).output;
        for (const char *word : {"Mechanics of Materials", "Peter", "lent 2026-03-02", "overdue, due 2026-04-01", "at the office"})
            QVERIFY2(told.contains(word), qPrintable(told));
        QVERIFY(!shelf.run({"loans", "--as-of", "2026-03-10"}).output.contains("overdue"));
    }

    // One of two copies out, both out, and one of them overdue: what the
    // shelf will say of the book, each by the day asked about.
    void aBookSaysHowMuchOfItIsOut() {
        const Shelf shelf;
        QVERIFY(shelf.summary(shelf.mechanics, "2026-03-10").isEmpty());
        QCOMPARE(shelf.lend(shelf.second, "Ada", "2026-03-05", {"--due", "2026-03-20"}).code, 0);
        QJsonObject summary = shelf.summary(shelf.mechanics, "2026-03-10");
        QCOMPARE(summary.value("state").toString(), QString("some_out"));
        QCOMPARE(summary.value("out").toInteger(), 1);
        QCOMPARE(summary.value("copies").toInteger(), 2);

        QCOMPARE(shelf.lend(shelf.first, "Peter", "2026-03-02").code, 0);
        summary = shelf.summary(shelf.mechanics, "2026-03-10");
        QCOMPARE(summary.value("state").toString(), QString("all_out"));
        QCOMPARE(summary.value("since").toString(), QString("2026-03-02"));
        QCOMPARE(summary.value("overdue").toString(), QString());

        // Overdue comes before how many are out.
        summary = shelf.summary(shelf.mechanics, "2026-03-21");
        QCOMPARE(summary.value("state").toString(), QString("overdue"));
        QCOMPARE(summary.value("overdue").toString(), QString("2026-03-20"));
        QCOMPARE(summary.value("out").toInteger(), 2);
        // The other book has nothing out.
        QVERIFY(shelf.summary(shelf.statics, "2026-03-21").isEmpty());
    }

    // What can't be lent says why, and leaves nothing behind: a copy that
    // is out already, a copy there isn't, nobody, and a day that is none.
    void aLoanThatIsRefusedSaysWhy() {
        const Shelf shelf;
        QCOMPARE(shelf.lend(shelf.first, "Peter", "2026-03-02").code, 0);
        const Machine::Ran again = shelf.lend(shelf.first, "Ada", "2026-03-09");
        QCOMPARE(again.code, 1);
        QVERIFY2(again.errors.contains("lent out already: to Peter, since 2026-03-02"), qPrintable(again.errors));
        const Machine::Ran none = shelf.lend(987, "Ada", "2026-03-09");
        QCOMPARE(none.code, 1);
        QVERIFY2(none.errors.contains("no paper copy 987"), qPrintable(none.errors));
        const Machine::Ran nobody = shelf.lend(shelf.second, "  ", "2026-03-09");
        QCOMPARE(nobody.code, 1);
        QVERIFY2(nobody.errors.contains("needs the name"), qPrintable(nobody.errors));
        const Machine::Ran noDay = shelf.lend(shelf.second, "Ada", "next week");
        QCOMPARE(noDay.code, 1);
        QVERIFY2(noDay.errors.contains("--on takes a day"), qPrintable(noDay.errors));
        QCOMPARE(shelf.loans("2026-03-10", {"--all"}).value("loans").toArray().size(), 1);
    }

    // The same person is written the same way each time, however typed.
    void aBorrowerIsWrittenAsBefore() {
        const Shelf shelf;
        QCOMPARE(shelf.lend(shelf.first, "Peter Jansen", "2026-03-02").code, 0);
        QCOMPARE(shelf.lend(shelf.only, " peter  jansen ", "2026-03-03").code, 0);
        const QJsonArray listed = shelf.loans("2026-03-10").value("loans").toArray();
        QCOMPARE(listed.size(), 2);
        for (const QJsonValue loan : listed)
            QCOMPARE(loan.toObject().value("borrower").toString(), QString("Peter Jansen"));
    }

    // A copy comes back on a day: the loan is ended and the copy is home,
    // listed among the ended ones; it can't come back twice.
    void aCopyIsTakenBackOnADay() {
        const Shelf shelf;
        const QString id = shelf.lendJson(shelf.first, "Peter", "2026-03-02").value("id").toString();
        QVERIFY(!id.isEmpty());
        const Machine::Ran back = shelf.run({"loans", "return", id, "--on", "2026-03-20"});
        QVERIFY2(back.code == 0, qPrintable(back.output + back.errors));
        QVERIFY2(back.output.contains("2026-03-20"), qPrintable(back.output));

        QVERIFY(shelf.loans("2026-03-21").value("loans").toArray().isEmpty());
        QVERIFY(shelf.summary(shelf.mechanics, "2026-03-21").isEmpty());
        const QJsonObject loan = shelf.loans("2026-03-21", {"--all"}).value("loans").toArray().first().toObject();
        QCOMPARE(loan.value("end").toString(), QString("returned"));
        QCOMPARE(loan.value("ended").toString(), QString("2026-03-20"));

        // Again: refused, with its code in JSON.
        const Machine::Ran again = shelf.run({"loans", "return", id, "--on", "2026-03-21", "--json"});
        QCOMPARE(again.code, 1);
        QVERIFY2(again.errors.contains("ended on 2026-03-20"), qPrintable(again.errors));
        const QJsonObject refused = QJsonDocument::fromJson(again.output.toUtf8()).object();
        QCOMPARE(refused.value("code").toString(), QString("LoanEnded"));
        QVERIFY(refused.value("error").toString().contains("ended on 2026-03-20"));
    }

    // A refusal says its code in JSON, beside its sentence, so a script can tell why without reading English.
    void aRefusalSaysItsCodeInJson() {
        const Shelf shelf;
        QCOMPARE(shelf.lend(shelf.first, "Peter", "2026-03-02").code, 0);
        const Machine::Ran again = shelf.lend(shelf.first, "Ada", "2026-03-09", {"--json"});
        QCOMPARE(again.code, 1);
        QCOMPARE(QJsonDocument::fromJson(again.output.toUtf8()).object().value("code").toString(), QString("CopyAlreadyLent"));
        const Machine::Ran none = shelf.run({"loans", "return", "nosuchloan", "--json"});
        QCOMPARE(none.code, 1);
        QCOMPARE(QJsonDocument::fromJson(none.output.toUtf8()).object().value("code").toString(), QString("NoSuchLoan"));
    }

    // Lending a book rather than a copy: its one copy at home is taken, and
    // one that has none at home, none at all, or more than one says so.
    void aBookLendsItsOneCopyAtHome() {
        const Shelf shelf;
        const auto byBook = [&shelf](qint64 book, const QString &borrower) {
            return shelf.run({"loans", "lend", borrower, "--book", QString::number(book), "--on", "2026-03-02", "--json"});
        };
        const auto codeOf = [](const Machine::Ran &ran) {
            return QJsonDocument::fromJson(ran.output.toUtf8()).object().value("code").toString();
        };
        Machine::Ran ran = byBook(shelf.mechanics, "Peter");
        QCOMPARE(ran.code, 1);
        QCOMPARE(codeOf(ran), QString("WhichCopyToLend"));
        QVERIFY2(ran.errors.contains(u"%1, %2"_s.arg(shelf.first).arg(shelf.second)), qPrintable(ran.errors));

        QCOMPARE(shelf.lend(shelf.first, "Ada", "2026-03-01").code, 0);
        ran = byBook(shelf.mechanics, "Peter");
        QVERIFY2(ran.code == 0, qPrintable(ran.errors));
        QCOMPARE(QJsonDocument::fromJson(ran.output.toUtf8()).object().value("copy").toInteger(), shelf.second);
        QCOMPARE(codeOf(byBook(shelf.mechanics, "Peter")), QString("AllCopiesLent"));

        BookMeta wish;
        wish.title = "A book I only want";
        qint64 wanted = 0;
        {
            Library library(shelf.machine.library);
            QVERIFY(library.open());
            wanted = library.addEntry(wish, false).id;
        }
        QCOMPARE(codeOf(byBook(wanted, "Peter")), QString("BookNotOnPaper"));
        QCOMPARE(codeOf(byBook(9876, "Peter")), QString("NoSuchBook"));
    }

    // A book refused for lending is named by its title, as one lent out is
    // when it is removed, not by a number the person never typed (#411).
    void aBookRefusedForLendingIsNamedByItsTitle() {
        const Shelf shelf;
        const auto byBook = [&shelf](qint64 book) {
            return shelf.run({"loans", "lend", "Peter", "--book", QString::number(book), "--on", "2026-03-02"});
        };
        const Machine::Ran which = byBook(shelf.mechanics);
        QVERIFY2(which.errors.contains("“Mechanics of Materials” has more than one paper copy at home"), qPrintable(which.errors));
        QCOMPARE(shelf.lend(shelf.only, "Ada", "2026-03-01").code, 0);
        const Machine::Ran allOut = byBook(shelf.statics);
        QVERIFY2(allOut.errors.contains("Every paper copy of “Statics” is lent out."), qPrintable(allOut.errors));
        BookMeta wish;
        wish.title = "A book I only want";
        qint64 wanted = 0;
        {
            Library library(shelf.machine.library);
            QVERIFY(library.open());
            wanted = library.addEntry(wish, false).id;
        }
        const Machine::Ran noPaper = byBook(wanted);
        QVERIFY2(noPaper.errors.contains("“A book I only want” has no paper copy to lend."), qPrintable(noPaper.errors));
        // A loan that is none says where the loans are listed, here where that is a command.
        const Machine::Ran none = shelf.run({"loans", "return", "nosuchloan"});
        QVERIFY2(none.errors.contains("See omabook loans --all."), qPrintable(none.errors));
    }

    // The books a listing in JSON says how much of is out are those of the
    // loans it lists: one book's, or one borrower's, when asked (#411).
    void theBooksOfAListingAreThoseOfItsLoans() {
        const Shelf shelf;
        QCOMPARE(shelf.lend(shelf.first, "Peter", "2026-03-02").code, 0);
        QCOMPARE(shelf.lend(shelf.only, "Ada", "2026-03-03").code, 0);
        const auto books = [&shelf](const QStringList &more) {
            QList<qint64> numbers;
            for (const QJsonValue one : shelf.loans("2026-03-10", more).value("books").toArray())
                numbers << one.toObject().value("book").toInteger();
            std::ranges::sort(numbers);
            return numbers;
        };
        QCOMPARE(books({}), (QList<qint64>{shelf.mechanics, shelf.statics}));
        QCOMPARE(books({"--borrower", "Peter"}), QList<qint64>{shelf.mechanics});
        QCOMPARE(books({"--book", QString::number(shelf.statics)}), QList<qint64>{shelf.statics});
        QCOMPARE(books({"--borrower", "Nobody"}), QList<qint64>{});
    }

    // A loan is put right afterwards: who, when, where, until when, and when
    // it ended; what isn't said stays, and "none" takes a day away.
    void aLoanIsCorrected() {
        const Shelf shelf;
        const QString id =
            shelf.lendJson(shelf.first, "Petr", "2026-03-02", {"--due", "2026-04-01", "--note", "at work"}).value("id").toString();
        const Machine::Ran corrected = shelf.run(
            {"loans", "correct", id, "--borrower", "Peter", "--lent", "2026-03-01", "--due", "none", "--json", "--as-of", "2026-03-10"});
        QVERIFY2(corrected.code == 0, qPrintable(corrected.errors));
        QJsonObject loan = QJsonDocument::fromJson(corrected.output.toUtf8()).object();
        QCOMPARE(loan.value("borrower").toString(), QString("Peter"));
        QCOMPARE(loan.value("lent").toString(), QString("2026-03-01"));
        QCOMPARE(loan.value("due").toString(), QString());
        QCOMPARE(loan.value("note").toString(), QString("at work"));

        // A loan that came back on the wrong day; then one that hadn't come back at all.
        QCOMPARE(shelf.run({"loans", "return", id, "--on", "2026-03-20"}).code, 0);
        QCOMPARE(shelf.run({"loans", "correct", id, "--ended", "2026-03-18"}).code, 0);
        loan = shelf.loans("2026-03-21", {"--all"}).value("loans").toArray().first().toObject();
        QCOMPARE(loan.value("end").toString(), QString("returned"));
        QCOMPARE(loan.value("ended").toString(), QString("2026-03-18"));
        QCOMPARE(shelf.run({"loans", "correct", id, "--ended", "none"}).code, 0);
        QCOMPARE(shelf.loans("2026-03-21").value("loans").toArray().size(), 1);

        const Machine::Ran nobody = shelf.run({"loans", "correct", id, "--borrower", " ", "--json"});
        QCOMPARE(nobody.code, 1);
        QCOMPARE(QJsonDocument::fromJson(nobody.output.toUtf8()).object().value("code").toString(), QString("LoanNeedsBorrower"));
        QCOMPARE(shelf.run({"loans", "correct", id, "--lent", "none"}).code, 1);
    }

    // A copy that is not coming back (#408): its loan ends as written off on
    // the day given and the copy leaves the library, at once; the loan stays
    // in the history, against a copy no longer here. It can't be written off
    // twice, and a loan that ended otherwise isn't written off at all.
    void aLoanIsWrittenOffAndItsCopyLeaves() {
        const Shelf shelf;
        const QString id = shelf.lendJson(shelf.first, "Peter", "2026-03-02").value("id").toString();
        QVERIFY(!id.isEmpty());
        const Machine::Ran gone = shelf.run({"loans", "writeoff", id.mid(2, 8), "--on", "2026-05-01"});
        QVERIFY2(gone.code == 0, qPrintable(gone.output + gone.errors));
        QVERIFY2(gone.output.contains("Peter") && gone.output.contains("2026-05-01"), qPrintable(gone.output));

        QVERIFY(shelf.loans("2026-05-02").value("loans").toArray().isEmpty());
        const QJsonObject loan = shelf.loans("2026-05-02", {"--all"}).value("loans").toArray().first().toObject();
        QCOMPARE(loan.value("end").toString(), QString("written_off"));
        QCOMPARE(loan.value("ended").toString(), QString("2026-05-01"));
        QCOMPARE(loan.value("copy_here").toBool(), false);
        QCOMPARE(loan.value("book").toInteger(), shelf.mechanics);
        {
            Library library(shelf.machine.library);
            QVERIFY(library.open());
            const QList<PaperCopy> left = PaperCopies::of(library, shelf.mechanics);
            QCOMPARE(left.size(), 1);
            QCOMPARE(left.first().id, shelf.second);
        }
        QVERIFY(shelf.run({"loans", "--all", "--as-of", "2026-05-02"}).output.contains("not returned, written off 2026-05-01"));

        // Again: refused, and nothing more is removed.
        const Machine::Ran again = shelf.run({"loans", "writeoff", id, "--on", "2026-05-03", "--json"});
        QCOMPARE(again.code, 1);
        QCOMPARE(QJsonDocument::fromJson(again.output.toUtf8()).object().value("code").toString(), QString("LoanEnded"));
        // One that came back stays returned, and its copy stays.
        const QString back = shelf.lendJson(shelf.second, "Ada", "2026-03-03").value("id").toString();
        QCOMPARE(shelf.run({"loans", "return", back, "--on", "2026-03-20"}).code, 0);
        const Machine::Ran returned = shelf.run({"loans", "writeoff", back, "--json"});
        QCOMPARE(returned.code, 1);
        QCOMPARE(QJsonDocument::fromJson(returned.output.toUtf8()).object().value("code").toString(), QString("LoanEnded"));
        Library library(shelf.machine.library);
        QVERIFY(library.open());
        QCOMPARE(PaperCopies::of(library, shelf.mechanics).size(), 1);
        QCOMPARE(shelf.run({"loans", "writeoff", "nosuchloan"}).code, 1);
    }

    // The book's only copy written off: the book stays, on the wishlist, so
    // that it can be bought again; and a loan whose copy was removed already
    // is written off all the same.
    void aWrittenOffLastCopyLeavesTheBookOnTheWishlist() {
        const Shelf shelf;
        const QString id = shelf.lendJson(shelf.only, "Ada", "2026-03-04").value("id").toString();
        const Machine::Ran gone = shelf.run({"loans", "writeoff", id, "--on", "2026-06-01", "--json"});
        QVERIFY2(gone.code == 0, qPrintable(gone.errors));
        QCOMPARE(QJsonDocument::fromJson(gone.output.toUtf8()).object().value("end").toString(), QString("written_off"));
        const auto listed = [&shelf](const QString &search) {
            QList<qint64> ids;
            for (const QJsonValue book : QJsonDocument::fromJson(shelf.run({"list", search, "--json"}).output.toUtf8()).array())
                ids << book.toObject().value("id").toInteger();
            return ids;
        };
        QCOMPARE(listed("is:wishlist"), QList<qint64>{shelf.statics});
        QVERIFY(shelf.summary(shelf.statics, "2026-06-02").isEmpty());

        const QString lent = shelf.lendJson(shelf.first, "Peter", "2026-03-02").value("id").toString();
        QCOMPARE(shelf.run({"copies", "remove", QString::number(shelf.first), "--lent"}).code, 0);
        const Machine::Ran late = shelf.run({"loans", "writeoff", lent, "--on", "2026-06-01", "--json"});
        QVERIFY2(late.code == 0, qPrintable(late.output + late.errors));
        QCOMPARE(QJsonDocument::fromJson(late.output.toUtf8()).object().value("end").toString(), QString("written_off"));
        Library library(shelf.machine.library);
        QVERIFY(library.open());
        QCOMPARE(PaperCopies::of(library, shelf.mechanics).size(), 1);
    }

    // What a write-off did to the book is said as it was (#419): of the last
    // copy of a book with a file, the book stays as the file and is on no
    // wishlist (ADR 0021); of a copy removed before, only the loan ended.
    void aWriteOffSaysWhatItDidToTheBook() {
        const Shelf shelf;
        {
            Library library(shelf.machine.library);
            QVERIFY(library.open());
            const QString file = shelf.machine.dir.filePath("statics.txt");
            QVERIFY(Fixtures::write(file, "The first words.\n"));
            QVERIFY(library.addFormat(shelf.statics, file));
        }
        const QString id = shelf.lendJson(shelf.only, "Ada", "2026-03-04").value("id").toString();
        const Machine::Ran gone = shelf.run({"loans", "writeoff", id, "--on", "2026-06-01"});
        QVERIFY2(gone.code == 0, qPrintable(gone.output + gone.errors));
        QVERIFY2(gone.output.contains("and removed") && gone.output.contains("stays, as its file") && !gone.output.contains("wishlist"),
                 qPrintable(gone.output));
        const auto listed = [&shelf](const QString &search) {
            QList<qint64> ids;
            for (const QJsonValue book : QJsonDocument::fromJson(shelf.run({"list", search, "--json"}).output.toUtf8()).array())
                ids << book.toObject().value("id").toInteger();
            return ids;
        };
        QVERIFY(listed("is:wishlist").isEmpty());
        QCOMPARE(listed("is:digital"), QList<qint64>{shelf.statics});

        // The JSON says it too, for an agent.
        const QString first = shelf.lendJson(shelf.first, "Peter", "2026-03-02").value("id").toString();
        const QJsonObject left =
            QJsonDocument::fromJson(shelf.run({"loans", "writeoff", first, "--on", "2026-06-01", "--json"}).output.toUtf8()).object();
        QCOMPARE(left.value("end").toString(), QString("written_off"));
        QCOMPARE(left.value("book_after").toString(), QString("keeps_copies"));

        // A copy removed before: only its loan ends, and nothing says it was removed now.
        const QString lent = shelf.lendJson(shelf.second, "Peter", "2026-03-02").value("id").toString();
        QCOMPARE(shelf.run({"copies", "remove", QString::number(shelf.second), "--lent"}).code, 0);
        const Machine::Ran late = shelf.run({"loans", "writeoff", lent, "--on", "2026-06-01"});
        QVERIFY2(late.code == 0, qPrintable(late.output + late.errors));
        QVERIFY2(!late.output.contains("and removed") && late.output.contains("removed before"), qPrintable(late.output));
    }

    // A loan entered by mistake is taken out of the history, and the copy is home.
    void aLoanEnteredByMistakeIsRemoved() {
        const Shelf shelf;
        const QString id = shelf.lendJson(shelf.first, "Peter", "2026-03-02").value("id").toString();
        const Machine::Ran removed = shelf.run({"loans", "remove", id.mid(2, 8), "--json"});
        QVERIFY2(removed.code == 0, qPrintable(removed.errors));
        QCOMPARE(QJsonDocument::fromJson(removed.output.toUtf8()).object().value("removed").toString(), id);
        QVERIFY(shelf.loans("2026-03-10", {"--all"}).value("loans").toArray().isEmpty());
        QCOMPARE(shelf.lend(shelf.first, "Ada", "2026-03-03").code, 0);
        QCOMPARE(shelf.run({"loans", "remove", id}).code, 1);
    }

    // A borrower renamed: all their loans follow; a name in use merges the
    // two; and the names in use are what is left.
    void aBorrowerIsRenamedAndMerged() {
        const Shelf shelf;
        QCOMPARE(shelf.lend(shelf.first, "Peter", "2026-03-02").code, 0);
        QCOMPARE(shelf.lend(shelf.second, "Ada", "2026-03-03").code, 0);
        QCOMPARE(shelf.lend(shelf.only, "Peter J.", "2026-03-04").code, 0);
        const auto names = [&shelf] {
            return QJsonDocument::fromJson(shelf.run({"loans", "borrowers", "--json"}).output.toUtf8())
                .object()
                .value("borrowers")
                .toArray();
        };
        QCOMPARE(names(), (QJsonArray{"Ada", "Peter", "Peter J."}));

        const Machine::Ran renamed = shelf.run({"loans", "rename", "peter", "Peter J.", "--json"});
        QVERIFY2(renamed.code == 0, qPrintable(renamed.errors));
        QCOMPARE(QJsonDocument::fromJson(renamed.output.toUtf8()).object().value("rewritten").toInteger(), 1);
        QCOMPARE(names(), (QJsonArray{"Ada", "Peter J."}));
        QCOMPARE(shelf.loans("2026-03-10", {"--borrower", "peter j."}).value("loans").toArray().size(), 2);

        const Machine::Ran nobody = shelf.run({"loans", "rename", "Nobody", "Somebody", "--json"});
        QCOMPARE(nobody.code, 1);
        QCOMPARE(QJsonDocument::fromJson(nobody.output.toUtf8()).object().value("code").toString(), QString("NoSuchBorrower"));
    }

    // The loans of one book, and of one person, still out or all of them.
    void loansAreListedByBookAndByBorrower() {
        const Shelf shelf;
        const QString first = shelf.lendJson(shelf.first, "Peter", "2026-03-02").value("id").toString();
        QCOMPARE(shelf.lend(shelf.only, "Peter", "2026-03-03").code, 0);
        QCOMPARE(shelf.lend(shelf.second, "Ada", "2026-03-04").code, 0);
        QCOMPARE(shelf.run({"loans", "return", first, "--on", "2026-03-05"}).code, 0);
        const auto count = [&shelf](const QStringList &more) { return shelf.loans("2026-03-10", more).value("loans").toArray().size(); };
        QCOMPARE(count({"--book", QString::number(shelf.mechanics)}), 1);
        QCOMPARE(count({"--book", QString::number(shelf.mechanics), "--all"}), 2);
        QCOMPARE(count({"--borrower", "Peter"}), 1);
        QCOMPARE(count({"--borrower", "Peter", "--all"}), 2);
        QCOMPARE(count({"--borrower", "Peter", "--book", QString::number(shelf.statics)}), 1);
        QCOMPARE(count({"--borrower", "Nobody", "--all"}), 0);
        const QString told = shelf.run({"loans", "--borrower", "Ada", "--as-of", "2026-03-10"}).output;
        QVERIFY2(told.contains("Ada") && !told.contains("Peter"), qPrintable(told));
    }

    // "I lent Hibbeler to Peter today": an agent lends, lists, puts right,
    // takes back, renames and removes through the tools, which say a
    // refusal as the command words it.
    void anAgentKeepsTheLoans() {
        const Shelf shelf;
        McpHarness::Server agent(shelf.machine);
        QVERIFY(agent.failure("loan_lend", {{"book", shelf.mechanics}, {"borrower", "Peter"}}).contains("say which to lend"));
        const QJsonObject lent =
            agent.data("loan_lend", {{"copy", shelf.first}, {"borrower", "Peter"}, {"on", "2026-03-02"}, {"due", "2026-03-20"}});
        const QString id = lent.value("id").toString();
        QVERIFY2(!id.isEmpty(), qPrintable(agent.noise().join('\n')));
        QVERIFY(agent.failure("loan_lend", {{"copy", shelf.first}, {"borrower", "Ada"}}).contains("lent out already"));
        QCOMPARE(
            agent.data("loan_lend", {{"book", shelf.statics}, {"borrower", "peter"}, {"on", "2026-03-03"}}).value("borrower").toString(),
            QString("Peter"));

        QJsonArray listed = agent.data("loans_list", {{"borrower", "Peter"}, {"as_of", "2026-03-21"}}).value("loans").toArray();
        QCOMPARE(listed.size(), 2);
        QCOMPARE(listed.first().toObject().value("overdue").toBool(), true);
        QCOMPARE(agent.data("loans_list", {{"book", shelf.statics}, {"as_of", "2026-03-21"}}).value("loans").toArray().size(), 1);

        QCOMPARE(agent.data("loan_correct", {{"loan", id}, {"due", "none"}, {"note", "at the office"}}).value("note").toString(),
                 QString("at the office"));
        QCOMPARE(agent.data("loan_return", {{"loan", id}, {"on", "2026-03-10"}}).value("end").toString(), QString("returned"));
        QVERIFY(agent.failure("loan_return", {{"loan", id}}).contains("ended on 2026-03-10"));
        QCOMPARE(agent.data("loan_borrower_rename", {{"from", "Peter"}, {"to", "Peter J."}}).value("rewritten").toInteger(), 2);
        QCOMPARE(agent.data("loan_borrowers", {}).value("borrowers").toArray(), (QJsonArray{"Peter J."}));
        QCOMPARE(agent.data("loan_remove", {{"loan", id}}).value("removed").toString(), id);
        QCOMPARE(agent.data("loans_list", {{"all", true}, {"as_of", "2026-03-21"}}).value("loans").toArray().size(), 1);
        // "Peter isn't giving Statics back": written off, and the copy gone with it (#408).
        const QString statics =
            agent.data("loans_list", {{"book", shelf.statics}}).value("loans").toArray().first().toObject().value("id").toString();
        const QJsonObject written = agent.data("loan_write_off", {{"loan", statics}, {"on", "2026-04-01"}});
        QCOMPARE(written.value("end").toString(), QString("written_off"));
        QCOMPARE(written.value("copy_here").toBool(), false);
        QVERIFY(agent.data("copies_list", {{"book", shelf.statics}}).value("copies").toArray().isEmpty());
        QVERIFY(agent.failure("loan_write_off", {{"loan", statics}}).contains("ended on 2026-04-01"));
        QVERIFY2(agent.noise().isEmpty(), qPrintable(agent.noise().join('\n')));
    }

    // A copy that is out is not removed by accident: refused with who has
    // it, at the command line and for an agent, and removed when told to go
    // ahead. Its loan stays with the book, open.
    void aLentCopyIsRemovedOnlyWhenToldTo() {
        const Shelf shelf;
        QCOMPARE(shelf.lend(shelf.first, "Peter", "2026-03-02").code, 0);
        const Machine::Ran refused = shelf.run({"copies", "remove", QString::number(shelf.first)});
        QCOMPARE(refused.code, 1);
        QVERIFY2(refused.errors.contains("lent out to Peter, since 2026-03-02") && refused.errors.contains("--lent"),
                 qPrintable(refused.errors));
        {
            McpHarness::Server agent(shelf.machine);
            QVERIFY(agent.failure("copy_remove", {{"copy", shelf.first}}).contains("lent out to Peter"));
            QCOMPARE(agent.data("copies_list", {{"book", shelf.mechanics}}).value("copies").toArray().size(), 2);
            QVERIFY2(agent.noise().isEmpty(), qPrintable(agent.noise().join('\n')));
        }
        // One that is not out goes as it did.
        QCOMPARE(shelf.run({"copies", "remove", QString::number(shelf.second)}).code, 0);

        const Machine::Ran removed = shelf.run({"copies", "remove", QString::number(shelf.first), "--lent"});
        QVERIFY2(removed.code == 0, qPrintable(removed.errors));
        const QJsonObject after = shelf.loans("2026-03-10");
        QCOMPARE(after.value("loans").toArray().size(), 1);
        const QJsonObject loan = after.value("loans").toArray().first().toObject();
        QCOMPARE(loan.value("end").toString(), QString("open"));
        QCOMPARE(loan.value("copy_here").toBool(), false);
        QCOMPARE(loan.value("book").toInteger(), shelf.mechanics);
        QCOMPARE(loan.value("title").toString(), QString("Mechanics of Materials"));
        // The book has no copy left, so none of it is out.
        QVERIFY(after.value("books").toArray().isEmpty());
        QVERIFY(shelf.run({"loans", "--as-of", "2026-03-10"}).output.contains("a copy since removed"));
    }

    // "is:lent" finds the books with a copy out wherever books are searched
    // for (#406): `omabook list` and an agent's books_search. A collection's
    // rule holds the same books for everyone who opens the library, so it
    // refuses it, as it refuses knows: and notes:.
    void theBooksLentOutAreFoundByIsLent() {
        const Shelf shelf;
        QCOMPARE(shelf.lend(shelf.second, "Peter", "2026-03-02").code, 0);
        const auto listed = [&shelf](const QString &search) {
            QList<qint64> ids;
            for (const QJsonValue book : QJsonDocument::fromJson(shelf.run({"list", search, "--json"}).output.toUtf8()).array())
                ids << book.toObject().value("id").toInteger();
            return ids;
        };
        QCOMPARE(listed("is:lent"), QList<qint64>{shelf.mechanics});
        {
            McpHarness::Server agent(shelf.machine);
            const auto found = [&agent](const QString &search) {
                QList<qint64> ids;
                for (const QJsonValue book : agent.data("books_search", {{"query", search}}).value("books").toArray())
                    ids << book.toObject().value("id").toInteger();
                return ids;
            };
            QCOMPARE(found("is:lent"), QList<qint64>{shelf.mechanics});
            // (An argument starting with a minus is an option to `omabook list`; the tool takes it as a word.)
            QCOMPARE(found("-is:lent"), QList<qint64>{shelf.statics});
            QVERIFY2(agent.noise().isEmpty(), qPrintable(agent.noise().join('\n')));
        }
        // Taken back, it is lent out no longer.
        const QString loan = shelf.loans("2026-03-10").value("loans").toArray().first().toObject().value("id").toString();
        QCOMPARE(shelf.run({"loans", "return", loan, "--on", "2026-03-05"}).code, 0);
        QVERIFY(listed("is:lent").isEmpty());

        const Machine::Ran refused = shelf.run({"collections", "add", "Out", "--rule", "is:lent"});
        QCOMPARE(refused.code, 1);
        QVERIFY2(refused.errors.contains("is:lent"), qPrintable(refused.errors));
        QVERIFY2(shelf.run({"collections", "add", "Paper", "--rule", "is:paper"}).code == 0, "is:paper stays a rule");
    }

    // "No paper copy" said of a book never takes a copy that is out with it
    // (#395): refused with who has it, at the command line and for an
    // agent, before anything else said of the book is changed. A book with
    // nothing out loses its copies as before.
    void noPaperCopyIsRefusedOfABookWithACopyLentOut() {
        const Shelf shelf;
        QCOMPARE(shelf.lend(shelf.second, "Peter", "2026-03-02").code, 0);
        const Machine::Ran refused = shelf.run({"set", QString::number(shelf.mechanics), "--paper", "no", "--title", "Lost"});
        QCOMPARE(refused.code, 1);
        QVERIFY2(refused.errors.contains("lent out to Peter, since 2026-03-02"), qPrintable(refused.errors));
        {
            McpHarness::Server agent(shelf.machine);
            QVERIFY(agent.failure("book_set_reading", {{"id", shelf.mechanics}, {"paper", false}}).contains("lent out to Peter"));
            QVERIFY2(agent.noise().isEmpty(), qPrintable(agent.noise().join('\n')));
        }
        Library library(shelf.machine.library);
        QVERIFY(library.open());
        QCOMPARE(PaperCopies::of(library, shelf.mechanics).size(), 2);
        QCOMPARE(library.book(shelf.mechanics)->meta.title, QString("Mechanics of Materials"));
        QCOMPARE(shelf.loans("2026-03-10").value("loans").toArray().first().toObject().value("copy_here").toBool(), true);

        QCOMPARE(shelf.run({"set", QString::number(shelf.statics), "--paper", "no"}).code, 0);
        QVERIFY(PaperCopies::of(library, shelf.statics).isEmpty());
    }

    // Two books folded into one: the loans of both are loans of the book kept.
    void aMergedBookKeepsTheLoansOfBoth() {
        const Shelf shelf;
        QCOMPARE(shelf.lend(shelf.first, "Peter", "2026-03-02").code, 0);
        QCOMPARE(shelf.lend(shelf.only, "Ada", "2026-03-04").code, 0);
        {
            Library library(shelf.machine.library);
            QVERIFY(library.open());
            QString error;
            QVERIFY2(library.merge(shelf.mechanics, shelf.statics, &error), qPrintable(error));
        }
        const QJsonObject after = shelf.loans("2026-03-10");
        const QJsonArray listed = after.value("loans").toArray();
        QCOMPARE(listed.size(), 2);
        for (const QJsonValue loan : listed) {
            QCOMPARE(loan.toObject().value("book").toInteger(), shelf.mechanics);
            QCOMPARE(loan.toObject().value("copy_here").toBool(), true);
        }
        const QJsonObject summary = shelf.summary(shelf.mechanics, "2026-03-10");
        QCOMPARE(summary.value("copies").toInteger(), 3);
        QCOMPARE(summary.value("out").toInteger(), 2);
        QCOMPARE(summary.value("since").toString(), QString("2026-03-02"));
    }
};

QTEST_GUILESS_MAIN(LoanCliTests)
#include "loancli_tests.moc"
