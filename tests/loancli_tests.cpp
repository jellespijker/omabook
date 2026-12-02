// The rules of a loan as a person at the command line and an agent meet
// them (#374): a copy lent and listed as of a day, what is refused and why,
// how much of a book is out, a lent copy removed only when told to, and the
// loans of two books kept when they are merged. The days are all given: no
// test here asks what day it is.

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

#include "library.h"
#include "mcpharness.h"
#include "papercopies.h"

using McpHarness::Machine;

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
