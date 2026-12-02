// A book's paper copies on this computer (#393): added, listed and removed
// through the tools an agent has and the command they name, and a book being
// paper for as long as it has one.

#include <QtTest>

#include "changelog.h"
#include "library.h"
#include "librarymigrations.h"
#include "mcpharness.h"
#include "papercopies.h"
#include "remote.h"
#include "spaces.h"
#include "sync.h"

using McpHarness::Machine;
using McpHarness::Server;

namespace {

// The numbers of a book's copies, as the tool lists them.
[[nodiscard]] QList<qint64> copiesOf(Server &server, qint64 book) {
    QList<qint64> numbers;
    for (const QJsonValue &copy : server.data("copies_list", {{"book", book}}).value("copies").toArray())
        numbers << copy.toObject().value("id").toInteger();
    return numbers;
}

// What a copy is called on every computer, as the library in the machine has it.
[[nodiscard]] QString globalIdOf(const Machine &machine, qint64 copy) {
    Library library(machine.library);
    return library.open() ? PaperCopies::globalId(library, copy) : QString();
}

// How many books a search finds.
[[nodiscard]] int found(Server &server, const QString &search) {
    return server.data("books_search", {{"query", search}}).value("total").toInt();
}

// A book with no file, as a person adds one.
[[nodiscard]] qint64 entry(Library &library, const QString &title, bool paper) {
    BookMeta meta;
    meta.title = title;
    meta.authors = {"Ann Writer"};
    return library.addEntry(meta, paper).id;
}

// A library as the release before this one left it (format 48): its books
// marked paper or not in a column of their own, and no copies. Made with this
// build and then put back, as no older Omabook can be run here. Answers the
// numbers of its books: one on paper, one wished for, one on paper and in a file.
struct Before {
    qint64 paper = 0, wish = 0, both = 0;
};
[[nodiscard]] std::optional<Before> libraryOfTheReleaseBefore(const Machine &machine) {
    Library library(machine.library);
    if (!Fixtures::epub(machine.dir.filePath("both.epub"), "In A File Too") || !library.open())
        return std::nullopt;
    const Before books{.paper = entry(library, "On The Shelf", false),
                       .wish = entry(library, "Some Day", false),
                       .both = library.add(machine.dir.filePath("both.epub")).id};
    const bool put = ChangeLog::exec(library, "ALTER TABLE books ADD COLUMN paper INTEGER NOT NULL DEFAULT 0")
                     && ChangeLog::exec(library, "UPDATE books SET paper = 1 WHERE id IN (?, ?)", {books.paper, books.both})
                     && ChangeLog::exec(library, "DROP TABLE paper_copies")
                     && ChangeLog::exec(library, QString("PRAGMA user_version = %1").arg(LibraryMigrations::currentFormat() - 1));
    return put && books.paper > 0 && books.wish > 0 && books.both > 0 ? std::optional(books) : std::nullopt;
}

// A stand-in for ssh in front of Fixtures::standInSsh: the other computer's own omabook.
[[nodiscard]] QString ssh(const QTemporaryDir &dir) {
    return Fixtures::script(dir.filePath("ssh-log"), "exec '" + Fixtures::standInSsh(dir.path(), OMABOOK_BINARY).toUtf8() + "' \"$@\"\n");
}

} // namespace

class PaperCopiesTests : public QObject {
    Q_OBJECT

private slots:
    // A book with a file gains a paper copy, and another: it is held both
    // ways, and each copy is one of its own.
    void aBookHasPaperCopiesBesideItsFile() {
        const Machine machine;
        QVERIFY(Fixtures::epub(machine.dir.filePath("book.epub"), "Twice On The Shelf"));
        QCOMPARE(machine.omabook({"add", machine.dir.filePath("book.epub"), "--library", machine.library, "--create"}).code, 0);
        Server server(machine);
        QCOMPARE(server.data("book_get", {{"id", 1}}).value("held").toString(), QString("digital"));
        QVERIFY(copiesOf(server, 1).isEmpty());

        const QJsonObject first = server.data("copy_add", {{"book", 1}});
        QCOMPARE(first.value("book").toInteger(), 1);
        QVERIFY(first.value("id").toInteger() > 0);
        QCOMPARE(server.data("book_get", {{"id", 1}}).value("held").toString(), QString("both"));

        const QJsonObject second = server.data("copy_add", {{"book", 1}});
        QVERIFY(second.value("id").toInteger() != first.value("id").toInteger());
        QCOMPARE(copiesOf(server, 1), (QList<qint64>{first.value("id").toInteger(), second.value("id").toInteger()}));
        QCOMPARE(server.data("book_get", {{"id", 1}}).value("held").toString(), QString("both"));
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // A copy that was removed is gone for good: neither its number nor what it
    // is called on every computer is given to the copy added after it.
    void aCopysIdIsNeverGivenToAnother() {
        const Machine machine;
        Server server(machine);
        const qint64 book = server.data("book_add_entry", {{"title", "Lent And Lost"}, {"paper", false}}).value("id").toInteger();
        const qint64 first = server.data("copy_add", {{"book", book}}).value("id").toInteger();
        const QString firstEverywhere = globalIdOf(machine, first);
        QVERIFY(!firstEverywhere.isEmpty());

        QCOMPARE(server.data("copy_remove", {{"copy", first}}).value("id").toInteger(), first);
        QVERIFY(copiesOf(server, book).isEmpty());
        const qint64 second = server.data("copy_add", {{"book", book}}).value("id").toInteger();
        QVERIFY(second > 0 && second != first);
        const QString secondEverywhere = globalIdOf(machine, second);
        QVERIFY(!secondEverywhere.isEmpty() && secondEverywhere != firstEverywhere);

        // What is not there is said to be not there, and nothing changes.
        QVERIFY2(server.failure("copy_remove", {{"copy", first}}).contains("no paper copy"), "a copy removed before");
        QVERIFY2(server.failure("copy_add", {{"book", 99}}).contains("no book"), "a book there is none of");
        QVERIFY2(server.failure("copies_list", {{"book", 99}}).contains("no book"), "a book there is none of, listed");
        QCOMPARE(copiesOf(server, book), QList<qint64>{second});
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // A book is paper for as long as it has a copy. With its last copy removed
    // it stays, and with no file either it is on the wishlist.
    void removingTheLastCopyLeavesTheBookOnTheWishlist() {
        const Machine machine;
        Server server(machine);
        const qint64 book = server.data("book_add_entry", {{"title", "Given Away"}, {"paper", true}}).value("id").toInteger();
        QCOMPARE(server.data("book_get", {{"id", book}}).value("held").toString(), QString("paper"));
        const QList<qint64> copies = copiesOf(server, book);
        QCOMPARE(copies.size(), 1);
        QCOMPARE(found(server, "is:paper"), 1);
        QCOMPARE(found(server, "is:wishlist"), 0);

        QCOMPARE(server.data("copy_remove", {{"copy", copies.first()}}).value("book").toInteger(), book);
        const QJsonObject left = server.data("book_get", {{"id", book}});
        QCOMPARE(left.value("title").toString(), QString("Given Away"));
        QCOMPARE(left.value("held").toString(), QString("none"));
        QCOMPARE(left.value("paper").toBool(true), false);
        QCOMPARE(found(server, "is:paper"), 0);
        QCOMPARE(found(server, "is:wishlist"), 1);
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // A library of the release before opens with one copy for each book that
    // was marked paper and none for the others, and every book is held as it
    // was. The copy is called after its book, so the same library brought up
    // to date on another computer has the same copy, not a second one.
    void aLibraryOfTheReleaseBeforeOpensWithOneCopyForEachPaperBook() {
        const Machine machine, elsewhere;
        const auto books = libraryOfTheReleaseBefore(machine);
        const auto theirs = libraryOfTheReleaseBefore(elsewhere);
        QVERIFY(books && theirs);
        {
            Server server(machine);
            QCOMPARE(copiesOf(server, books->paper).size(), 1);
            QCOMPARE(copiesOf(server, books->both).size(), 1);
            QVERIFY(copiesOf(server, books->wish).isEmpty());
            QCOMPARE(server.data("book_get", {{"id", books->paper}}).value("held").toString(), QString("paper"));
            QCOMPARE(server.data("book_get", {{"id", books->both}}).value("held").toString(), QString("both"));
            QCOMPARE(server.data("book_get", {{"id", books->wish}}).value("held").toString(), QString("none"));
            QCOMPARE(found(server, "is:paper"), 2);
            QCOMPARE(found(server, "is:wishlist"), 1);
            QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
        }
        Library here(machine.library), there(elsewhere.library);
        QVERIFY(here.open() && there.open());
        QCOMPARE(here.formatVersion(), LibraryMigrations::currentFormat());
        for (const auto &[mine, other] : {std::pair{books->paper, theirs->paper}, std::pair{books->both, theirs->both}}) {
            const QList<PaperCopy> copies = PaperCopies::of(here, mine), others = PaperCopies::of(there, other);
            QCOMPARE(copies.size(), 1);
            QCOMPARE(others.size(), 1);
            QCOMPARE(PaperCopies::globalId(here, copies.first().id), "p:" + Spaces::bookId(here, mine));
            QCOMPARE(PaperCopies::globalId(there, others.first().id), PaperCopies::globalId(here, copies.first().id));
        }
        // Brought up to date a second time, it has no more of them.
        QVERIFY(ChangeLog::exec(here, QString("PRAGMA user_version = %1").arg(LibraryMigrations::currentFormat() - 1)));
        Library again(machine.library);
        QVERIFY(again.open());
        QCOMPARE(PaperCopies::of(again, books->paper).size(), 1);
        QCOMPARE(PaperCopies::of(again, books->both).size(), 1);
        QVERIFY(PaperCopies::of(again, books->wish).isEmpty());
    }

    // The yes or no of a book still works, as `omabook set --paper` and the
    // tools say it: yes of a book with no copy makes one and of a book with
    // copies changes nothing, no removes the copies it has.
    void theYesOrNoOfABookMakesOrRemovesItsCopies() {
        const Machine machine;
        Server server(machine);
        const qint64 book = server.data("book_add_entry", {{"title", "Yes Or No"}, {"paper", false}}).value("id").toInteger();
        QCOMPARE(server.data("book_set_reading", {{"id", book}, {"paper", true}}).value("held").toString(), QString("paper"));
        const QList<qint64> one = copiesOf(server, book);
        QCOMPARE(one.size(), 1);
        QCOMPARE(server.data("book_set_reading", {{"id", book}, {"paper", true}}).value("held").toString(), QString("paper"));
        QCOMPARE(copiesOf(server, book), one);

        server.data("copy_add", {{"book", book}});
        QCOMPARE(machine.omabook({"set", QString::number(book), "--paper", "no", "--library", machine.library}).code, 0);
        QVERIFY(copiesOf(server, book).isEmpty());
        QCOMPARE(server.data("book_get", {{"id", book}}).value("held").toString(), QString("none"));
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // Two books folded into one keep the paper copies of both, each with the
    // number and the name it had.
    void mergingTwoBooksKeepsTheCopiesOfBoth() {
        const Machine machine;
        Server server(machine);
        const qint64 kept = server.data("book_add_entry", {{"title", "Twice Entered"}, {"paper", true}}).value("id").toInteger();
        const qint64 folded = server.data("book_add_entry", {{"title", "Twice Entered"}, {"paper", false}}).value("id").toInteger();
        QVERIFY(kept > 0 && folded > 0 && kept != folded);
        const qint64 extra = server.data("copy_add", {{"book", folded}}).value("id").toInteger();
        const QList<qint64> all = copiesOf(server, kept) + QList<qint64>{extra};
        QCOMPARE(all.size(), 2);
        const QStringList everywhere{globalIdOf(machine, all.first()), globalIdOf(machine, all.last())};

        const QJsonObject done =
            server.data("tidy_apply", {{"proposals", QJsonArray{QJsonObject{{"kind", "duplicate"}, {"id", kept}, {"folds_in", folded}}}}});
        QCOMPARE(done.value("applied").toInt(), 1);
        QVERIFY(server.failure("book_get", {{"id", folded}}).contains("no book"));
        QCOMPARE(copiesOf(server, kept), all);
        QCOMPARE((QStringList{globalIdOf(machine, all.first()), globalIdOf(machine, all.last())}), everywhere);
        QCOMPARE(server.data("book_get", {{"id", kept}}).value("held").toString(), QString("paper"));
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // Copies stay on the computer they were added on for now, and what one's
    // other computer hears is what it always heard: that the book is paper.
    // It then has a copy of its own, called as this one's first is, so the two
    // are one copy once copies travel; a second sync changes nothing.
    void anotherComputerStillHearsThatTheBookIsPaper() {
        QTemporaryDir dir;
        Library here(dir.filePath("Here")), there(dir.filePath("There"));
        QVERIFY(here.open() && there.open());
        const qint64 mine = entry(here, "On Two Computers", false);
        const qint64 theirs = entry(there, "On Two Computers", false);
        const Remote remote("laptop:" + dir.filePath("There"), {ssh(dir)});
        QVERIFY2(syncLibrary(here, remote).problems.isEmpty(), "the first sync");
        QVERIFY(!there.book(theirs)->paper);

        const auto first = PaperCopies::add(here, mine);
        const auto second = PaperCopies::add(here, mine);
        QVERIFY(first && second);
        SyncSummary summary = syncLibrary(here, remote);
        QVERIFY2(summary.problems.isEmpty(), qPrintable(summary.problems.join('\n')));
        QVERIFY(there.book(theirs)->paper);
        const QList<PaperCopy> heard = PaperCopies::of(there, theirs);
        QCOMPARE(heard.size(), 1);
        QCOMPARE(PaperCopies::globalId(there, heard.first().id), PaperCopies::globalId(here, first->id));

        summary = syncLibrary(here, remote);
        QVERIFY2(summary.problems.isEmpty(), qPrintable(summary.problems.join('\n')));
        QCOMPARE(summary.readingTaken + summary.readingSent, 0);
        QCOMPARE(PaperCopies::of(here, mine).size(), 2);
        QCOMPARE(PaperCopies::of(there, theirs).size(), 1);
    }
};

QTEST_GUILESS_MAIN(PaperCopiesTests)
#include "papercopies_tests.moc"
