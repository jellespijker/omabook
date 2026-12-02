// Removing a whole book that has a paper copy lent out (#404): refused with
// the loan named, at the command line, for an agent and in what the window
// asks, unless told to go ahead; the loans stay in the history either way.
// The days are all given: no test here asks what day it is.

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

#include "bookremoval.h"
#include "library.h"
#include "loans.h"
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
    [[nodiscard]] Machine::Ran lend(qint64 copy, const QString &borrower, const QString &on) const {
        return run({"loans", "lend", QString::number(copy), borrower, "--on", on});
    }
    [[nodiscard]] Machine::Ran remove(qint64 book, const QStringList &more = {}) const {
        return run(QStringList{"remove", QString::number(book)} + more);
    }
    [[nodiscard]] bool has(qint64 book) const {
        Library library(machine.library);
        return library.open() && library.book(book).has_value();
    }
    // Every loan, as `omabook loans --all` says it.
    [[nodiscard]] QJsonArray loans() const {
        return QJsonDocument::fromJson(run({"loans", "--all", "--json", "--as-of", "2026-03-10"}).output.toUtf8())
            .object()
            .value("loans")
            .toArray();
    }
};

} // namespace

class LentBookRemovalTests : public QObject {
    Q_OBJECT

private slots:
    // A book with a copy out is not removed by accident: refused with who
    // has it, at the command line and for an agent, and removed when told to
    // go ahead. Its loan stays in the history, open.
    void aLentBookIsRemovedOnlyWhenToldTo() {
        const Shelf shelf;
        QCOMPARE(shelf.lend(shelf.first, "Peter", "2026-03-02").code, 0);

        const Machine::Ran refused = shelf.remove(shelf.mechanics);
        QCOMPARE(refused.code, 1);
        QVERIFY2(refused.errors.contains("Mechanics of Materials") && refused.errors.contains(QString("copy %1").arg(shelf.first))
                     && refused.errors.contains("to Peter since 2026-03-02") && refused.errors.contains("--lent"),
                 qPrintable(refused.errors));
        QVERIFY(shelf.has(shelf.mechanics));
        {
            McpHarness::Server agent(shelf.machine);
            QVERIFY(agent.failure("book_remove", {{"id", shelf.mechanics}}).contains("to Peter since 2026-03-02"));
            QVERIFY2(agent.noise().isEmpty(), qPrintable(agent.noise().join('\n')));
        }
        QVERIFY(shelf.has(shelf.mechanics));

        const Machine::Ran removed = shelf.remove(shelf.mechanics, {"--lent", "--json"});
        QVERIFY2(removed.code == 0, qPrintable(removed.errors));
        QCOMPARE(QJsonDocument::fromJson(removed.output.toUtf8()).object().value("title").toString(), QString("Mechanics of Materials"));
        QVERIFY(!shelf.has(shelf.mechanics));

        const QJsonArray loans = shelf.loans();
        QCOMPARE(loans.size(), 1);
        QCOMPARE(loans.first().toObject().value("borrower").toString(), QString("Peter"));
        QCOMPARE(loans.first().toObject().value("end").toString(), QString("open"));
        QCOMPARE(loans.first().toObject().value("copy_here").toBool(), false);
    }

    // An agent told to go ahead removes it too, and says which book went.
    void anAgentRemovesALentBookWhenToldTo() {
        const Shelf shelf;
        QCOMPARE(shelf.lend(shelf.only, "Ada", "2026-03-04").code, 0);
        McpHarness::Server agent(shelf.machine);
        const QJsonObject removed = agent.data("book_remove", {{"id", shelf.statics}, {"lent", true}});
        QCOMPARE(removed.value("removed").toInteger(), shelf.statics);
        QCOMPARE(removed.value("title").toString(), QString("Statics"));
        QVERIFY2(agent.noise().isEmpty(), qPrintable(agent.noise().join('\n')));
        QVERIFY(!shelf.has(shelf.statics));
        QCOMPARE(shelf.loans().size(), 1);
    }

    // Both copies out: the refusal says how many, and names the first lent.
    void everyCopyOutIsCounted() {
        const Shelf shelf;
        QCOMPARE(shelf.lend(shelf.second, "Ada", "2026-03-04").code, 0);
        QCOMPARE(shelf.lend(shelf.first, "Peter", "2026-03-02").code, 0);
        const Machine::Ran refused = shelf.remove(shelf.mechanics);
        QCOMPARE(refused.code, 1);
        QVERIFY2(refused.errors.contains("2 paper copies lent out") && refused.errors.contains("to Peter since 2026-03-02"),
                 qPrintable(refused.errors));
    }

    // A book with nothing out goes as it did, and so does one whose loans
    // have ended or whose lent copy was removed already (that was asked then).
    void aBookWithNothingOutGoesAsItDid() {
        const Shelf shelf;
        QCOMPARE(shelf.lend(shelf.only, "Ada", "2026-03-04").code, 0);
        QCOMPARE(shelf.run({"copies", "remove", QString::number(shelf.only), "--lent"}).code, 0);
        const Machine::Ran statics = shelf.remove(shelf.statics);
        QVERIFY2(statics.code == 0, qPrintable(statics.errors));

        const Machine::Ran lent = shelf.lend(shelf.first, "Peter", "2026-03-02");
        QCOMPARE(lent.code, 0);
        Library library(shelf.machine.library);
        QVERIFY(library.open());
        const QString loan = Loans::out(Loans::all(library)).first().id;
        QVERIFY(Loans::takeBack(library, loan, QDate(2026, 3, 8)).has_value());
        QVERIFY(!BookRemoval::refusal(library, shelf.mechanics).has_value());
        QVERIFY(BookRemoval::remove(library, shelf.mechanics).has_value());
        QVERIFY(!library.book(shelf.mechanics));
    }

    // What the window asks before removing is the same refusal, worded.
    void theWindowIsToldOfTheLoan() {
        const Shelf shelf;
        QCOMPARE(shelf.lend(shelf.first, "Peter", "2026-03-02").code, 0);
        Library library(shelf.machine.library);
        QVERIFY(library.open());
        const auto refusal = BookRemoval::refusal(library, shelf.mechanics);
        QVERIFY(refusal.has_value());
        QCOMPARE(refusal->code(), Failure::Code::BookLentOut);
        QVERIFY2(refusal->text().contains("to Peter since 2026-03-02"), qPrintable(refusal->text()));
        QCOMPARE(BookRemoval::remove(library, shelf.mechanics).error().code(), Failure::Code::BookLentOut);
        QVERIFY(library.book(shelf.mechanics));
        QVERIFY(BookRemoval::remove(library, shelf.mechanics, Loans::Lent::RemoveAnyway).has_value());
        QVERIFY(!library.book(shelf.mechanics));
    }
};

QTEST_GUILESS_MAIN(LentBookRemovalTests)
#include "lentbookremoval_tests.moc"
