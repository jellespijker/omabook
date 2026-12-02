// A book's paper copies between one's own computers (#394): each copy an
// entity of the personal space's change log, "copy", by its global id; one
// removed stays removed; a merge carries the copies of both books; and an
// Omabook that knows no copies still hears, and says, that a book is paper.

#include <QDir>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>
#include <algorithm>

#include "changelog.h"
#include "fixtures.h"
#include "keptops.h"
#include "library.h"
#include "mcpharness.h"
#include "opkinds.h"
#include "papercopies.h"
#include "publishedspace.h"
#include "remote.h"
#include "replication.h"
#include "sharedspace.h"
#include "sharedspaces.h"
#include "spacereducer.h"
#include "spaces.h"
#include "sync.h"

namespace {

// The first value `sql` answers of a library, or -1.
[[nodiscard]] qint64 answer(const Library &library, const QString &sql) {
    QSqlQuery query = ChangeLog::query(library, sql);
    return query.next() ? query.value(0).toLongLong() : -1;
}

// How many operations a library's log holds of copies.
[[nodiscard]] qint64 copyOps(const Library &library) { return answer(library, "SELECT COUNT(*) FROM live_ops WHERE entity = 'copy'"); }

// What a book's copies are called on every computer, in order.
[[nodiscard]] QStringList copiesOf(const Library &library, qint64 book) {
    QStringList names;
    for (const PaperCopy &copy : PaperCopies::of(library, book))
        names << PaperCopies::globalId(library, copy.id);
    names.sort();
    return names;
}

// The numbers a book's copies have in a library, in order.
[[nodiscard]] QList<qint64> numbersOf(const Library &library, qint64 book) {
    QList<qint64> numbers;
    for (const PaperCopy &copy : PaperCopies::of(library, book))
        numbers << copy.id;
    return numbers;
}

// Whether a computer's own word of a book is that it is paper: the book's
// `paper` in the operations its device wrote, which is all an Omabook that
// knows no copies reads of it.
[[nodiscard]] bool saysPaper(const Library &library, qint64 book) {
    const QList<SpaceOperation> ops = Replication::operations(library);
    const ReducedState own = SpaceReducer::reduce(ops, Spaces::deviceId(library));
    return Replication::bookView(own.books.value(Spaces::bookId(library, book))).value("paper").toBool();
}

// What an Omabook that knows no copies does when its person says a book is
// paper, or is not: it writes the book's `paper`, and nothing else.
void sayAsAnOlderOmabook(const Library &library, qint64 book, bool paper) {
    const Library::Batch batch(library);
    ChangeLog::append(library, {.space = Spaces::personalSpace(library),
                                .entity = "book",
                                .id = Spaces::bookId(library, book),
                                .field = "paper",
                                .value = paper ? "1" : "0",
                                .hlc = std::nullopt});
}

// Whether any of the operations is of a copy, or names one of `copies`.
[[nodiscard]] bool speaksOfCopies(const QList<SpaceOperation> &ops, const QStringList &copies) {
    return std::ranges::any_of(ops, [&copies](const SpaceOperation &op) {
        return op.entity == "copy" || op.field == "paper" || copies.contains(op.id) || copies.contains(op.value);
    });
}

// A book with no file, as a person adds one.
[[nodiscard]] qint64 entry(Library &library, const QString &title, bool paper = false) {
    BookMeta meta;
    meta.title = title;
    meta.authors = {"Ann Writer"};
    return library.addEntry(meta, paper).id;
}

// Two libraries of one person with the same book, a file, synced once so
// they are paired. "There" is this build's omabook behind a stand-in ssh.
struct TwoComputers {
    TwoComputers() : here(dir.filePath("Here")), there(dir.filePath("There")) {
        QVERIFY(Fixtures::epub(dir.filePath("shared.epub"), "On Two Shelves"));
        QVERIFY(here.open() && there.open());
        mine = here.add(dir.filePath("shared.epub")).id;
        theirs = there.add(dir.filePath("shared.epub")).id;
        ssh = Fixtures::standInSsh(dir.path(), OMABOOK_BINARY);
        QVERIFY2(sync().isEmpty(), "the first sync");
    }

    // Each command there within two minutes: one that hangs is a sync's problem, said, never a test that waits.
    [[nodiscard]] Remote remote() const { return Remote("laptop:" + dir.filePath("There"), {"timeout", "120", ssh}); }
    // A sync from here, and what went wrong with it.
    [[nodiscard]] QString sync() { return syncLibrary(here, remote()).problems.join('\n'); }

    QTemporaryDir dir;
    Library here, there;
    QString ssh;
    qint64 mine = 0, theirs = 0;
};

} // namespace

class PaperCopySyncTests : public QObject {
    Q_OBJECT

private slots:
    // Copies added here are copies there, each called the same on both; one
    // removed on either computer is gone on the other, the last one too, and
    // stays gone; and a sync with nothing new writes nothing.
    void copiesTravelAndARemovedOneStaysRemoved() {
        TwoComputers two;
        const auto first = PaperCopies::add(two.here, two.mine);
        const auto second = PaperCopies::add(two.here, two.mine);
        QVERIFY(first && second);
        QCOMPARE(two.sync(), QString());
        QCOMPARE(copiesOf(two.there, two.theirs).size(), 2);
        QCOMPARE(copiesOf(two.there, two.theirs), copiesOf(two.here, two.mine));
        QCOMPARE(PaperCopies::of(two.there, two.theirs).first().added, first->added);
        QVERIFY(saysPaper(two.here, two.mine) && saysPaper(two.there, two.theirs));

        // Again: nothing to do, nothing written into either log.
        const qint64 opsHere = copyOps(two.here), opsThere = copyOps(two.there);
        QVERIFY(opsHere > 0);
        QCOMPARE(two.sync(), QString());
        QCOMPARE(copyOps(two.here), opsHere);
        QCOMPARE(copyOps(two.there), opsThere);
        QCOMPARE(copiesOf(two.there, two.theirs).size(), 2);

        // One removed there is gone here, by its name; the other stays as it was.
        const PaperCopy gone = PaperCopies::of(two.there, two.theirs).last();
        const QString name = PaperCopies::globalId(two.there, gone.id);
        QVERIFY(PaperCopies::remove(two.there, gone.id));
        QCOMPARE(two.sync(), QString());
        QCOMPARE(copiesOf(two.here, two.mine).size(), 1);
        QVERIFY(!copiesOf(two.here, two.mine).contains(name));
        QCOMPARE(copiesOf(two.there, two.theirs), copiesOf(two.here, two.mine));

        // The last removed here: the book is no paper book on either, now and after another sync.
        QVERIFY(PaperCopies::remove(two.here, PaperCopies::of(two.here, two.mine).first().id));
        for (int sync = 0; sync < 2; ++sync) {
            QCOMPARE(two.sync(), QString());
            QVERIFY(copiesOf(two.here, two.mine).isEmpty());
            QVERIFY(copiesOf(two.there, two.theirs).isEmpty());
            QVERIFY(!two.here.book(two.mine)->paper);
            QVERIFY(!two.there.book(two.theirs)->paper);
        }
    }

    // An Omabook that knows no copies reads of a book what it always read:
    // that it is paper, for as long as it has a copy, also from a computer
    // that got the copies by a sync. Once it knows copies, it has them, each
    // as it is called, and no copy more for having heard the yes before.
    void anOmabookThatKnowsNoCopiesReadsTheBookAsPaperAndHasTheCopiesOnceItKnowsThem() {
        TwoComputers two;
        QVERIFY(PaperCopies::add(two.there, two.theirs) && PaperCopies::add(two.there, two.theirs));
        QVERIFY(saysPaper(two.there, two.theirs));
        {
            const OpKinds::Forgetting older(QStringLiteral("copy"));
            QCOMPARE(two.sync(), QString());
            QVERIFY(two.here.book(two.mine)->paper);
            QVERIFY(!KeptOps::kept(two.here).isEmpty());
            QCOMPARE(two.sync(), QString());
            QVERIFY(two.here.book(two.mine)->paper);
        }
        Library upgraded(two.dir.filePath("Here"));
        QVERIFY(upgraded.open());
        QVERIFY(KeptOps::kept(upgraded).isEmpty());
        QCOMPARE(copiesOf(upgraded, two.mine).size(), 2);
        QCOMPARE(copiesOf(upgraded, two.mine), copiesOf(two.there, two.theirs));
        // Its own word is the yes too, for an older Omabook that syncs with it alone.
        QVERIFY(saysPaper(upgraded, two.mine));
        QVERIFY2(syncLibrary(upgraded, two.remote()).problems.isEmpty(), "once brought up to date");
        QCOMPARE(copiesOf(two.there, two.theirs).size(), 2);

        // The last copy gone, each computer's own word is the no.
        for (const PaperCopy &copy : PaperCopies::of(upgraded, two.mine))
            QVERIFY(PaperCopies::remove(upgraded, copy.id));
        QVERIFY2(syncLibrary(upgraded, two.remote()).problems.isEmpty(), "the copies removed");
        QVERIFY(copiesOf(two.there, two.theirs).isEmpty());
        QVERIFY(!saysPaper(upgraded, two.mine));
        QVERIFY(!saysPaper(two.there, two.theirs));
    }

    // What an older Omabook says is the yes or no of a book. Its yes of a
    // book with no copies makes one copy on each computer that hears it, the
    // same one, called by the book; its no is not heard of a book with copies.
    void theYesOfAnOlderOmabookMakesOneCopyEverywhereAndItsNoIsNotHeard() {
        TwoComputers two;
        Library also(two.dir.filePath("Also"));
        QVERIFY(also.open());
        const qint64 third = also.add(two.dir.filePath("shared.epub")).id;
        const auto alsoSyncs = [&] { return syncLibrary(also, two.remote()).problems.join('\n'); };
        QCOMPARE(alsoSyncs(), QString());

        sayAsAnOlderOmabook(two.there, two.theirs, true);
        // Each hears it by itself, before it has heard of the other's copy.
        QCOMPARE(two.sync(), QString());
        QCOMPARE(alsoSyncs(), QString());
        const QStringList one{"p:" + Spaces::bookId(two.here, two.mine)};
        QCOMPARE(copiesOf(two.here, two.mine), one);
        QCOMPARE(copiesOf(also, third), one);
        // And once they have: still the one.
        for (int round = 0; round < 2; ++round) {
            QCOMPARE(two.sync(), QString());
            QCOMPARE(alsoSyncs(), QString());
        }
        QCOMPARE(copiesOf(two.here, two.mine), one);
        QCOMPARE(copiesOf(also, third), one);

        sayAsAnOlderOmabook(two.there, two.theirs, false);
        QCOMPARE(two.sync(), QString());
        QCOMPARE(alsoSyncs(), QString());
        QCOMPARE(copiesOf(two.here, two.mine), one);
        QCOMPARE(copiesOf(also, third), one);

        // A copy removed here stays removed, whatever the older one still says.
        QVERIFY(PaperCopies::remove(two.here, PaperCopies::of(two.here, two.mine).first().id));
        sayAsAnOlderOmabook(two.there, two.theirs, true);
        QCOMPARE(two.sync(), QString());
        QCOMPARE(alsoSyncs(), QString());
        QCOMPARE(two.sync(), QString());
        QVERIFY(copiesOf(two.here, two.mine).isEmpty());
        QVERIFY(copiesOf(also, third).isEmpty());
    }

    // Two books folded into one here are one book there after a sync, with
    // the copies of both, each called as it was and with the number it had.
    void aMergeCarriesTheCopiesOfBothBooksToTheOtherComputer() {
        TwoComputers two;
        const qint64 extra = entry(two.here, "On Two Shelves, Again"), theirExtra = entry(two.there, "On Two Shelves, Again");
        QVERIFY(extra > 0 && theirExtra > 0);
        QVERIFY(PaperCopies::add(two.here, two.mine) && PaperCopies::add(two.here, extra) && PaperCopies::add(two.here, extra));
        QCOMPARE(two.sync(), QString());
        QCOMPARE(copiesOf(two.there, theirExtra).size(), 2);
        QStringList names = copiesOf(two.here, two.mine) + copiesOf(two.here, extra);
        names.sort();
        QList<qint64> theirNumbers = numbersOf(two.there, two.theirs) + numbersOf(two.there, theirExtra);
        std::ranges::sort(theirNumbers);

        QString error;
        QVERIFY2(two.here.merge(two.mine, extra, &error), qPrintable(error));
        QCOMPARE(copiesOf(two.here, two.mine), names);
        for (int sync = 0; sync < 2; ++sync) {
            QCOMPARE(two.sync(), QString());
            QVERIFY(!two.there.book(theirExtra));
            QCOMPARE(copiesOf(two.there, two.theirs), names);
            QCOMPARE(numbersOf(two.there, two.theirs), theirNumbers);
            QCOMPARE(copiesOf(two.here, two.mine), names);
        }
    }

    // A book with no file that each computer knows by another id (one had its
    // ISBN from the start) and each has on paper: each called the book's one copy after its
    // own id. They are one copy once the books are found to be one, and
    // removed on one computer it is gone on the other.
    void theFirstCopyOfABookKnownByTwoIdsIsOneCopy() {
        QTemporaryDir dir;
        Library here(dir.filePath("Here")), there(dir.filePath("There"));
        QVERIFY(here.open() && there.open());
        BookMeta meta;
        meta.title = "Known Two Ways";
        meta.authors = {"Ann Writer"};
        const qint64 theirs = there.addEntry(meta, true).id;
        meta.isbn = "9781565048836";
        const qint64 mine = here.addEntry(meta, true).id;
        // There it got its ISBN later: it keeps the id it had, and the ISBN is what the two are found one book by.
        QVERIFY(there.setMeta(theirs, meta));
        QVERIFY(Spaces::bookId(here, mine) != Spaces::bookId(there, theirs));
        QVERIFY(copiesOf(here, mine) != copiesOf(there, theirs));
        const Remote remote("laptop:" + dir.filePath("There"), {"timeout", "120", Fixtures::standInSsh(dir.path(), OMABOOK_BINARY)});
        for (int sync = 0; sync < 3; ++sync) {
            const SyncSummary summary = syncLibrary(here, remote);
            QVERIFY2(summary.problems.isEmpty(), qPrintable(summary.problems.join('\n')));
            QCOMPARE(summary.received + summary.sent, 0);
            QCOMPARE(here.books().size(), 1);
            QCOMPARE(there.books().size(), 1);
            QCOMPARE(copiesOf(here, mine).size(), 1);
            QCOMPARE(copiesOf(there, theirs).size(), 1);
        }
        // Each keeps the name it gave the copy: a name is never changed.
        QCOMPARE(copiesOf(here, mine), QStringList{"p:" + Spaces::bookId(here, mine)});
        QCOMPARE(copiesOf(there, theirs), QStringList{"p:" + Spaces::bookId(there, theirs)});
        QVERIFY(PaperCopies::remove(there, PaperCopies::of(there, theirs).first().id));
        for (int sync = 0; sync < 2; ++sync) {
            QVERIFY(syncLibrary(here, remote).problems.isEmpty());
            QVERIFY(copiesOf(here, mine).isEmpty());
            QVERIFY(copiesOf(there, theirs).isEmpty());
        }
    }

    // A paper book the other computer doesn't have yet arrives there with
    // its copies as they are called here: both of a book with two, and only
    // the one left of a book whose first copy was removed.
    void aBookSentToTheOtherComputerHasItsCopiesThere() {
        TwoComputers two;
        const qint64 both = entry(two.here, "Sent With Two", true), left = entry(two.here, "Sent With The Second", true);
        QVERIFY(PaperCopies::add(two.here, both) && PaperCopies::add(two.here, left));
        QVERIFY(PaperCopies::remove(two.here, PaperCopies::of(two.here, left).first().id));
        for (int sync = 0; sync < 2; ++sync) {
            QCOMPARE(two.sync(), QString());
            for (const qint64 book : {both, left}) {
                const QString title = two.here.book(book)->meta.title;
                const QList<Book> found = two.there.books(title);
                QCOMPARE(found.size(), 1);
                QCOMPARE(copiesOf(two.there, found.first().id), copiesOf(two.here, book));
            }
            QCOMPARE(copiesOf(two.here, both).size(), 2);
            QCOMPARE(copiesOf(two.here, left).size(), 1);
        }
    }

    // A paper book removed, and added again as a paper book, has the copies
    // it had, each as it was called and numbered: removing a book removed no copy.
    void aBookAddedAgainHasTheCopiesItHad() {
        QTemporaryDir dir;
        Library library(dir.filePath("Library"));
        QVERIFY(library.open());
        const qint64 book = entry(library, "Gone And Back", true);
        QVERIFY(PaperCopies::add(library, book));
        const QStringList names = copiesOf(library, book);
        const QList<qint64> numbers = numbersOf(library, book);
        QCOMPARE(names.size(), 2);
        QVERIFY(library.remove(book));
        const qint64 again = entry(library, "Gone And Back", true);
        QVERIFY(again > 0 && again != book);
        QCOMPARE(copiesOf(library, again), names);
        QCOMPARE(numbersOf(library, again), numbers);
    }

    // A library that had copies before they were in the change log (as this
    // release's first builds left one: a write of a copy was not seen) says
    // them all once it is brought up to date, and the other computer has them.
    void copiesFromBeforeTheyWereInTheLogTravelOnceBroughtUpToDate() {
        TwoComputers two;
        for (const char *name : {"insert_dirty", "update_dirty", "delete_dirty", "insert_counted", "update_counted", "delete_counted"})
            QVERIFY(ChangeLog::exec(two.here, QString("DROP TRIGGER IF EXISTS paper_copies_%1").arg(name)));
        QVERIFY(PaperCopies::add(two.here, two.mine) && PaperCopies::add(two.here, two.mine));
        const QStringList names = copiesOf(two.here, two.mine);
        QCOMPARE(copyOps(two.here), qint64(0));
        QVERIFY(ChangeLog::exec(two.here, "PRAGMA user_version = 49"));

        Library upgraded(two.dir.filePath("Here"));
        QVERIFY(upgraded.open());
        QCOMPARE(copiesOf(upgraded, two.mine), names);
        QVERIFY2(syncLibrary(upgraded, two.remote()).problems.isEmpty(), "once brought up to date");
        QCOMPARE(copiesOf(two.there, two.theirs), names);
        // And a copy added after is heard of as any write is: the other computer has it too.
        QVERIFY(PaperCopies::add(upgraded, two.mine));
        QVERIFY2(syncLibrary(upgraded, two.remote()).problems.isEmpty(), "a third copy");
        QCOMPARE(copiesOf(two.there, two.theirs).size(), 3);
        QCOMPARE(copiesOf(two.there, two.theirs), copiesOf(upgraded, two.mine));
    }

    // Copies are one's own: with every part of a published space on, and in
    // a space shared with others, nothing is said of a book's copies, nor
    // whether it is paper.
    void copiesGoIntoNoPublishedOrSharedSpace() {
        QTemporaryDir dir;
        Library library(dir.filePath("ada/Library"));
        library.usePersonFile(dir.filePath("ada/home/omabook/person.key"));
        QVERIFY(library.open());
        const qint64 book = entry(library, "On My Own Shelf", true);
        QVERIFY(PaperCopies::add(library, book));
        const QStringList copies = copiesOf(library, book);
        QCOMPARE(copies.size(), 2);
        QVERIFY(speaksOfCopies(Replication::operations(library), copies));
        const auto shelf = library.addCollection("Our books");
        QVERIFY(shelf && library.putInCollection(*shelf, book, true));

        constexpr PublishedSpace::Parts everything{
            .graph = true, .questions = true, .ratings = true, .reading = true, .files = true, .annotations = true};
        const auto published = PublishedSpace::operations(library, *shelf, everything, "published:test");
        QVERIFY2(published, qPrintable(Fixtures::whyNot(published)));
        QVERIFY(std::ranges::any_of(*published, [](const SpaceOperation &op) { return op.value == "On My Own Shelf"; }));
        QVERIFY(!speaksOfCopies(*published, copies));

        const QString folder = dir.filePath("Share");
        QVERIFY(QDir().mkpath(folder));
        const auto created = SharedSpaces::create(library, "Home", {"graph", "annotations"}, "Our books");
        QVERIFY2(created, qPrintable(Fixtures::whyNot(created)));
        const auto synced = SharedSpaces::sync(library, created->space.space, folder);
        QVERIFY2(synced, qPrintable(Fixtures::whyNot(synced)));
        const QList<SpaceOperation> held = SharedSpace::state(library, created->space.space).accepted;
        QVERIFY(std::ranges::any_of(held, [](const SpaceOperation &op) { return op.value == "On My Own Shelf"; }));
        QVERIFY(!speaksOfCopies(held, copies));
    }

    // As an agent meets it: a copy added with the tools on one computer is
    // listed by the tools of the other after `omabook sync`, and one removed
    // there is no longer listed here.
    void anAgentSeesOnOneComputerTheCopiesAddedOnTheOther() {
        const McpHarness::Machine desk, laptop;
        // The desk's ssh reaches the laptop: this build's omabook, in a home of its own.
        desk.program("ssh", "exec '" + Fixtures::standInSsh(laptop.dir.path(), OMABOOK_BINARY).toUtf8() + "' \"$@\"\n");
        const QStringList sync{"sync", "laptop:" + laptop.library, "--library", desk.library};
        const auto listed = [](McpHarness::Server &server, qint64 book) {
            return server.data("copies_list", {{"book", book}}).value("copies").toArray().size();
        };
        qint64 mine = 0, theirs = 0, second = 0;
        {
            McpHarness::Server here(desk), there(laptop);
            mine = here.data("book_add_entry", {{"title", "Read By An Agent"}, {"paper", false}}).value("id").toInteger();
            theirs = there.data("book_add_entry", {{"title", "Read By An Agent"}, {"paper", false}}).value("id").toInteger();
            QVERIFY(mine > 0 && theirs > 0);
            QVERIFY(here.data("copy_add", {{"book", mine}}).value("id").toInteger() > 0);
            second = here.data("copy_add", {{"book", mine}}).value("id").toInteger();
            QVERIFY(second > 0);
            QVERIFY2(here.noise().isEmpty() && there.noise().isEmpty(), qPrintable((here.noise() + there.noise()).join('\n')));
        }
        McpHarness::Machine::Ran ran = desk.omabook(sync);
        QVERIFY2(ran.code == 0, qPrintable(ran.output + ran.errors));
        {
            McpHarness::Server there(laptop);
            QCOMPARE(listed(there, theirs), 2);
            QCOMPARE(there.data("book_get", {{"id", theirs}}).value("held").toString(), QString("paper"));
            const QJsonArray copies = there.data("copies_list", {{"book", theirs}}).value("copies").toArray();
            for (const QJsonValue &copy : copies)
                QCOMPARE(there.failure("copy_remove", {{"copy", copy.toObject().value("id").toInteger()}}), QString());
            QVERIFY2(there.noise().isEmpty(), qPrintable(there.noise().join('\n')));
        }
        ran = desk.omabook(sync);
        QVERIFY2(ran.code == 0, qPrintable(ran.output + ran.errors));
        McpHarness::Server here(desk);
        QCOMPARE(listed(here, mine), 0);
        QCOMPARE(here.data("book_get", {{"id", mine}}).value("held").toString(), QString("none"));
        QVERIFY(here.failure("copy_remove", {{"copy", second}}).contains("no paper copy"));
        QVERIFY2(here.noise().isEmpty(), qPrintable(here.noise().join('\n')));
    }
};

QTEST_GUILESS_MAIN(PaperCopySyncTests)
#include "papercopysync_tests.moc"
