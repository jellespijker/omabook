// Lending on the shelf, in the window (#376): the pill a lent book carries
// in every view, the spine's label and the carousel's line saying the same,
// the borrower's name on no tile, `is:lent`, and lending and taking a copy
// back from the details and the book's menu. The day is set, never read
// from the clock.

#include <QDate>
#include <QJSValue>
#include <QLocale>
#include <QQuickStyle>
#include <QtTest>

#include "desk.h"
#include "lendingdesk.h"
#include "loans.h"
#include "papercopies.h"

class LoanShelfTests : public QObject {
    Q_OBJECT

    // The day the window is asked about in every test.
    inline static const QDate today{2026, 3, 10};

    struct Books {
        qint64 lighthouse = 0; // its one copy lent out to Peter Jansen on 1 March
        qint64 harbour = 0;    // one of its two copies lent out
        qint64 storm = 0;      // lent out, due back on 5 March: overdue
        qint64 quay = 0;       // its one copy at home
        qint64 pier = 0;       // two copies, both at home
        qint64 wish = 0;       // on the wishlist
    };

    [[nodiscard]] static qint64 entry(Library &library, const QString &title, bool paper) {
        BookMeta meta;
        meta.title = title;
        meta.authors = {"Ann Author"};
        return library.addEntry(meta, paper).id;
    }
    [[nodiscard]] static qint64 firstCopy(Library &library, qint64 book) { return PaperCopies::of(library, book).value(0).id; }

    static Books lendSome(Desk &desk) {
        Library &library = *desk.backend->library();
        Books books;
        books.lighthouse = entry(library, "The Lighthouse", true);
        books.harbour = entry(library, "The Harbour", true);
        books.storm = entry(library, "The Storm", true);
        books.quay = entry(library, "The Quay", true);
        books.pier = entry(library, "The Pier", true);
        books.wish = entry(library, "The Wish", false);
        std::ignore = PaperCopies::add(library, books.harbour); // the result is read back through the window
        std::ignore = PaperCopies::add(library, books.pier);
        const auto lent = [&library](qint64 book, const QString &borrower, QDate on, QDate due = {}) {
            return Loans::lend(library, {.copy = firstCopy(library, book), .borrower = borrower, .lent = on, .note = {}, .due = due})
                .has_value();
        };
        if (!lent(books.lighthouse, "Peter Jansen", QDate(2026, 3, 1)) || !lent(books.harbour, "Peter Jansen", QDate(2026, 2, 20))
            || !lent(books.storm, "Marieke de Vries", QDate(2026, 2, 1), QDate(2026, 3, 5)))
            return {};
        desk.backend->lending()->setToday(today);
        desk.backend->reload();
        return books;
    }

    // The book given a file beside its paper copies, and the window told.
    [[nodiscard]] static bool withAFile(Desk &desk, qint64 book) {
        const QString file = desk.dir.filePath(QString("book%1.txt").arg(book));
        if (!Fixtures::write(file, "The first words.\n") || !desk.backend->library()->addFormat(book, file))
            return false;
        desk.backend->reload();
        return true;
    }

    [[nodiscard]] static QString day(QDate date) { return QLocale().toString(date, QLocale::ShortFormat); }

    // Every item of a name that is on the shelf, in the view shown (not in the details beside it).
    [[nodiscard]] static QList<QQuickItem *> shown(const Desk &desk, const QString &name) {
        QList<QQuickItem *> found;
        QList<QQuickItem *> items{desk.item("shelfLoader")};
        while (!items.isEmpty()) {
            QQuickItem *item = items.takeFirst();
            if (!item->isVisible() || item->opacity() <= 0.01)
                continue;
            if (item->objectName() == name && item->width() > 0 && item->height() > 0)
                found << item;
            items << item->childItems();
        }
        return found;
    }
    // What the items of a name on screen say, sorted.
    [[nodiscard]] static QStringList said(const Desk &desk, const QString &name, const char *property = "text") {
        QStringList texts;
        for (QQuickItem *item : shown(desk, name))
            texts << item->property(property).toString();
        texts.sort();
        return texts;
    }
    // Every text on screen, for what must be on none.
    [[nodiscard]] static QStringList everyText(const Desk &desk) {
        QStringList texts;
        QList<QQuickItem *> items{desk.window->contentItem()};
        while (!items.isEmpty()) {
            QQuickItem *item = items.takeFirst();
            if (!item->isVisible())
                continue;
            if (const QVariant text = item->property("text"); text.isValid())
                texts << text.toString();
            if (const QVariant name = item->property("said"); name.isValid())
                texts << name.toString();
            items << item->childItems();
        }
        return texts;
    }

    [[nodiscard]] static bool view(Desk &desk, const QString &name) {
        desk.backend->setView(name);
        const bool loaded = QTest::qWaitFor(
            [&] {
                QObject *loader = desk.find("shelfLoader");
                return loader && loader->property("status").toInt() == 1
                       && loader->property("source").toString().contains(name, Qt::CaseInsensitive);
            },
            3000);
        QTest::qWait(300); // the carousel turns to the book
        desk.settle();
        return loaded;
    }

    static void select(Desk &desk, qint64 book) {
        QMetaObject::invokeMethod(desk.window, "selectOnShelf", Q_ARG(QVariant, book));
        desk.settle();
    }

    [[nodiscard]] static QStringList titlesShown(Desk &desk) {
        QStringList titles;
        BookListModel *books = desk.backend->books();
        for (int row = 0; row < books->count(); ++row)
            titles << books->get(row).value("title").toString();
        titles.sort();
        return titles;
    }

    // The rule a new collection is given by "Use the shelf's search and
    // filters", and what the dialog then says of it under the rule; nothing
    // when the dialog doesn't open or offer it.
    struct FromShelf {
        QString rule;
        QString said;
    };
    [[nodiscard]] static FromShelf ruleFromShelf(Desk &desk) {
        const auto property = [&desk](const QString &name, const char *what) {
            QObject *item = desk.find(name);
            return item ? item->property(what) : QVariant();
        };
        QMetaObject::invokeMethod(desk.window, "newCollection", Q_ARG(QVariant, QString()), Q_ARG(QVariant, 0));
        if (!QTest::qWaitFor([&] { return property("collectionFromShelf", "visible").toBool(); }, 3000))
            return {};
        QMetaObject::invokeMethod(desk.find("collectionFromShelf"), "clicked");
        const FromShelf made{property("collectionRule", "text").toString(), property("collectionMatches", "text").toString()};
        QMetaObject::invokeMethod(desk.find("collectionDialog"), "close");
        std::ignore = QTest::qWaitFor([&] { return !property("collectionDialog", "visible").toBool(); }, 3000);
        return made;
    }

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void aLentBookSaysSoOnItsPillAndNamesNobody() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.storm > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1280, 900)));

        QVERIFY(view(desk, "covers"));
        QStringList pills{"Lent out · " + day(QDate(2026, 3, 1)),
                          "1 of 2 lent out",
                          "Overdue · due " + day(QDate(2026, 3, 5)),
                          "Paper",
                          "Paper × 2", // the pier's two copies, both at home (#395)
                          "Wishlist"};
        pills.sort();
        QTRY_COMPARE(said(desk, "heldBadgeText"), pills);
        // Overdue is in the warning colour, and said in words besides.
        QStringList warning;
        for (QQuickItem *pill : shown(desk, "heldBadge"))
            if (pill->property("warns").toBool())
                warning << pill->findChild<QQuickItem *>("heldBadgeText")->property("text").toString();
        QCOMPARE(warning, QStringList{"Overdue · due " + day(QDate(2026, 3, 5))});

        for (const QString name : {"covers", "carousel", "list", "spines", "stacks"}) {
            QVERIFY(view(desk, name));
            const QStringList texts = everyText(desk);
            QVERIFY2(!texts.join('\n').contains("Peter") && !texts.join('\n').contains("Marieke"), qPrintable(name));
        }
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void theSpineAndTheCarouselSayTheSame() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.storm > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1280, 900)));

        QVERIFY(view(desk, "spines"));
        QStringList labels{"Lent out · " + day(QDate(2026, 3, 1)), "1 of 2 lent out", "Overdue · due " + day(QDate(2026, 3, 5)), "Paper",
                           "Paper"};
        labels.sort();
        QTRY_COMPARE(said(desk, "paperLabel", "said"), labels);
        // A lent one says so in a word on the spine, not by its colour and outline alone (#411).
        QCOMPARE(said(desk, "paperWord"), (QStringList{"1 of 2 out", "Lent out", "Overdue"}));

        QVERIFY(view(desk, "carousel"));
        select(desk, books.storm);
        QTRY_VERIFY2(desk.find("carouselFacts")->property("text").toString().contains("Overdue · due " + day(QDate(2026, 3, 5))),
                     qPrintable(desk.find("carouselFacts")->property("text").toString()));
        select(desk, books.harbour);
        QTRY_VERIFY(desk.find("carouselFacts")->property("text").toString().contains("1 of 2 lent out"));
        select(desk, books.quay);
        QTRY_VERIFY(desk.find("carouselFacts")->property("text").toString().contains("Paper"));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void isLentFindsTheBooksThatAreOut() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.storm > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        BookListModel *shelf = desk.backend->books();

        shelf->setQuery("is:lent");
        QTRY_COMPARE(titlesShown(desk), (QStringList{"The Harbour", "The Lighthouse", "The Storm"}));
        shelf->setQuery("-is:lent is:paper");
        QTRY_COMPARE(titlesShown(desk), (QStringList{"The Pier", "The Quay"}));
        shelf->setQuery({});
        // The shelf's "held as" filter knows it too.
        QVERIFY(shelf->choices("held").contains(QVariantMap{{"value", "lent"}, {"count", 3}}));
        shelf->setFilter("held", "lent");
        QTRY_COMPARE(titlesShown(desk), (QStringList{"The Harbour", "The Lighthouse", "The Storm"}));
    }

    // A shelf filtered to "Lent out", taken into a new collection's rule, asks
    // for is:lent, never for the wishlist, which holds other books; and the
    // dialog says why that is no rule, as it does of knows: (#406, #409).
    void aShelfFilteredToLentOutGivesARuleOfIsLent() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.storm > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        BookListModel *shelf = desk.backend->books();

        shelf->setFilter("held", "lent");
        QTRY_COMPARE(titlesShown(desk), (QStringList{"The Harbour", "The Lighthouse", "The Storm"}));
        const FromShelf lent = ruleFromShelf(desk);
        QCOMPARE(lent.rule, QString("is:lent"));
        QCOMPARE(lent.said,
                 QString("A collection's rule goes by the books' own details; is:lent is for the search, where what you lent counts."));
        // The wishlist is still asked for by its own name.
        shelf->setFilter("held", "wishlist");
        QTRY_COMPARE(titlesShown(desk), QStringList{"The Wish"});
        const FromShelf wished = ruleFromShelf(desk);
        QCOMPARE(wished.rule, QString("is:wishlist"));
        QVERIFY2(wished.said.startsWith("The rule find"), qPrintable(wished.said)); // counted, not refused
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void lendingAsksWhichCopyOnlyWhenTwoAreHome() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.storm > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1280, 900)));
        desk.quicken();
        QVERIFY(view(desk, "covers"));
        Library &library = *desk.backend->library();

        // One copy at home: no choice. The borrower completes from the names in use.
        select(desk, books.quay);
        QVERIFY(desk.run("library.lend"));
        QTRY_VERIFY(desk.find("lendDialog")->property("opened").toBool());
        QVERIFY(!desk.shows("lendCopy"));
        QVariant names = desk.find("lendBorrower")->property("model");
        if (names.canConvert<QJSValue>())
            names = names.value<QJSValue>().toVariant();
        QCOMPARE(names.toStringList(), (QStringList{"Marieke de Vries", "Peter Jansen"}));
        QCOMPARE(desk.find("lendDay")->property("text").toString(), QString("3/10/2026"));
        desk.find("lendBorrower")->setProperty("editText", "Ada Lovelace");
        desk.find("lendWhere")->setProperty("text", "at the office");
        desk.find("lendDue")->setProperty("text", "2026-04-10");
        QMetaObject::invokeMethod(desk.find("lendConfirm"), "clicked");
        QTRY_VERIFY(!desk.find("lendDialog")->property("opened").toBool());
        const QList<Loan> quay = Loans::ofBook(Loans::out(Loans::all(library)), books.quay);
        QCOMPARE(quay.size(), 1);
        QCOMPARE(quay.first().borrower, QString("Ada Lovelace"));
        QCOMPARE(quay.first().lent, today);
        QCOMPARE(quay.first().due, QDate(2026, 4, 10));
        QCOMPARE(quay.first().note, QString("at the office"));
        QTRY_VERIFY(desk.backend->books()->get(desk.backend->books()->rowOf(books.quay)).value("held").toString() == "paper");

        // Two at home: the second is chosen. Each is called as it is
        // everywhere else (PaperCopies::nameOf, #408): by its edition, else its place.
        QVERIFY(PaperCopies::change(library, PaperCopies::of(library, books.pier).at(1).id,
                                    {.isbn = {}, .edition = "6th", .year = 0, .publisher = {}, .note = {}}));
        select(desk, books.pier);
        QVERIFY(desk.run("library.lend"));
        QTRY_VERIFY(desk.find("lendDialog")->property("opened").toBool());
        QTRY_VERIFY(desk.shows("lendCopy"));
        QVariant choices = desk.find("lendCopy")->property("model");
        if (choices.canConvert<QJSValue>())
            choices = choices.value<QJSValue>().toVariant();
        QCOMPARE(choices.toStringList(), (QStringList{"Copy 1", "6th"}));
        desk.find("lendCopy")->setProperty("currentIndex", 1);
        desk.find("lendBorrower")->setProperty("editText", "peter jansen");
        QMetaObject::invokeMethod(desk.find("lendConfirm"), "clicked");
        QTRY_VERIFY(!desk.find("lendDialog")->property("opened").toBool());
        const QList<Loan> pier = Loans::ofBook(Loans::out(Loans::all(library)), books.pier);
        QCOMPARE(pier.size(), 1);
        QCOMPARE(pier.first().copy, PaperCopies::of(library, books.pier).at(1).id);
        QCOMPARE(pier.first().borrower, QString("Peter Jansen"));

        // A book with no copy at home is not offered for lending.
        select(desk, books.lighthouse);
        QTRY_VERIFY(!desk.shows("lendButton"));
        QVERIFY(desk.shows("takeBackButton"));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void aCopyComesBackOnTheDaySaid() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.storm > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1280, 900)));
        desk.quicken();
        QVERIFY(view(desk, "covers"));
        Library &library = *desk.backend->library();

        select(desk, books.lighthouse);
        QVERIFY(desk.run("library.take_back"));
        QTRY_VERIFY(desk.find("takeBackDialog")->property("opened").toBool());
        QVERIFY(!desk.shows("takeBackLoan")); // one copy out: nothing to choose
        QCOMPARE(desk.find("takeBackDay")->property("text").toString(), QString("3/10/2026"));
        desk.find("takeBackDay")->setProperty("text", "2026-03-08");
        QMetaObject::invokeMethod(desk.find("takeBackConfirm"), "clicked");
        QTRY_VERIFY(!desk.find("takeBackDialog")->property("opened").toBool());
        const QList<Loan> lighthouse = Loans::ofBook(Loans::all(library), books.lighthouse);
        QCOMPARE(lighthouse.size(), 1);
        QCOMPARE(lighthouse.first().end, Loan::End::Returned);
        QCOMPARE(lighthouse.first().ended, QDate(2026, 3, 8));
        // Its pill says Paper again.
        QStringList pills{"1 of 2 lent out", "Overdue · due " + day(QDate(2026, 3, 5)), "Paper", "Paper", "Paper × 2", "Wishlist"};
        pills.sort();
        QTRY_COMPARE(said(desk, "heldBadgeText"), pills);

        // A day that is no day is refused, and nothing changes.
        select(desk, books.storm);
        QVERIFY(desk.run("library.take_back"));
        QTRY_VERIFY(desk.find("takeBackDialog")->property("opened").toBool());
        desk.find("takeBackDay")->setProperty("text", "the eighth");
        QVERIFY(!desk.find("takeBackConfirm")->property("enabled").toBool());
        QVERIFY(desk.closePopups());
        QVERIFY(Loans::ofBook(Loans::all(library), books.storm).first().open());
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // The forms start on today as the desktop writes a day, and take one
    // typed so, or as 2026-03-08 (#411, story 33); and why is:lent is no
    // collection's rule is said in the desktop's language too.
    void theFormsTakeDaysAsTheDesktopWritesThem() {
        Desk desk("nl", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.storm > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1280, 900)));
        desk.quicken();
        QVERIFY(view(desk, "covers"));
        Library &library = *desk.backend->library();

        select(desk, books.quay);
        QVERIFY(desk.run("library.lend"));
        QTRY_VERIFY(desk.find("lendDialog")->property("opened").toBool());
        QCOMPARE(desk.find("lendDay")->property("text").toString(), QString("10-03-2026"));
        desk.find("lendBorrower")->setProperty("editText", "Ada Lovelace");
        desk.find("lendDay")->setProperty("text", "08-03-2026");
        desk.find("lendDue")->setProperty("text", "2026-04-10");
        QMetaObject::invokeMethod(desk.find("lendConfirm"), "clicked");
        QTRY_VERIFY(!desk.find("lendDialog")->property("opened").toBool());
        const Loan quay = Loans::ofBook(Loans::all(library), books.quay).first();
        QCOMPARE(quay.lent, QDate(2026, 3, 8));
        QCOMPARE(quay.due, QDate(2026, 4, 10));

        select(desk, books.quay);
        QVERIFY(desk.run("library.take_back"));
        QTRY_VERIFY(desk.find("takeBackDialog")->property("opened").toBool());
        QCOMPARE(desk.find("takeBackDay")->property("text").toString(), QString("10-03-2026"));
        desk.find("takeBackDay")->setProperty("text", "09-03-2026");
        QMetaObject::invokeMethod(desk.find("takeBackConfirm"), "clicked");
        QTRY_VERIFY(!desk.find("takeBackDialog")->property("opened").toBool());
        QCOMPARE(Loans::ofBook(Loans::all(library), books.quay).first().ended, QDate(2026, 3, 9));

        QCOMPARE(desk.backend->ruleProblem("is:lent"),
                 QString("De regel van een collectie gaat uit van de eigen gegevens van de boeken; is:lent is voor de zoekopdracht, "
                         "waar telt wat je hebt uitgeleend."));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // A copy that is not coming back is written off (#407, stories 16 to 18):
    // from the book's menu or its key, and from the details beside Returned,
    // after asking. The loan ends as written off on the day said and the copy
    // leaves the library; of the book's last copy the book stays, on the
    // wishlist. Cancelled, nothing changes.
    void aCopyThatIsNotComingBackIsWrittenOff() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.storm > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1280, 900)));
        desk.quicken();
        QVERIFY(view(desk, "covers"));
        Library &library = *desk.backend->library();

        // Nothing out, nothing to write off.
        select(desk, books.quay);
        QTRY_VERIFY(desk.shows("lendButton"));
        QVERIFY(!desk.shows("writeOffButton"));
        QVERIFY(!desk.run("library.write_off"));

        // One of the harbour's two copies is out: written off on the day said,
        // the other copy stays.
        select(desk, books.harbour);
        QTRY_VERIFY(desk.shows("writeOffButton"));
        QVERIFY(desk.run("library.write_off"));
        QTRY_VERIFY(desk.find("writeOffDialog") && desk.find("writeOffDialog")->property("opened").toBool());
        QVERIFY(!desk.shows("writeOffLoan")); // one copy out: nothing to choose
        QCOMPARE(desk.find("writeOffWho")->property("text").toString(), "Lent to Peter Jansen on " + day(QDate(2026, 2, 20)));
        QCOMPARE(desk.find("writeOffWhat")->property("text").toString(),
                 QString("The copy leaves your library; its library card stays with the book."));
        QCOMPARE(desk.find("writeOffDay")->property("text").toString(), QString("3/10/2026"));
        desk.find("writeOffDay")->setProperty("text", "2026-03-09");
        QMetaObject::invokeMethod(desk.find("writeOffConfirm"), "clicked");
        QTRY_VERIFY(!desk.find("writeOffDialog")->property("opened").toBool());
        const QList<Loan> harbour = Loans::ofBook(Loans::all(library), books.harbour);
        QCOMPARE(harbour.size(), 1);
        QCOMPARE(harbour.first().end, Loan::End::WrittenOff);
        QCOMPARE(harbour.first().ended, QDate(2026, 3, 9));
        QCOMPARE(PaperCopies::of(library, books.harbour).size(), 1);
        QTRY_VERIFY(!desk.shows("writeOffButton"));

        // The lighthouse's only copy: asked, and cancelled, nothing changes.
        select(desk, books.lighthouse);
        QTRY_VERIFY(desk.shows("writeOffButton"));
        QMetaObject::invokeMethod(desk.find("writeOffButton"), "clicked");
        QTRY_VERIFY(desk.find("writeOffDialog")->property("opened").toBool());
        QCOMPARE(desk.find("writeOffWhat")->property("text").toString(),
                 QString("It is the book's only paper copy: the book stays in your library, on the wishlist."));
        QMetaObject::invokeMethod(desk.find("writeOffCancel"), "clicked");
        QTRY_VERIFY(!desk.find("writeOffDialog")->property("opened").toBool());
        QVERIFY(Loans::ofBook(Loans::all(library), books.lighthouse).first().open());
        QCOMPARE(PaperCopies::of(library, books.lighthouse).size(), 1);

        // Confirmed: the book stays, on the wishlist, and its pill says so.
        QMetaObject::invokeMethod(desk.find("writeOffButton"), "clicked");
        QTRY_VERIFY(desk.find("writeOffDialog")->property("opened").toBool());
        QMetaObject::invokeMethod(desk.find("writeOffConfirm"), "clicked");
        QTRY_VERIFY(!desk.find("writeOffDialog")->property("opened").toBool());
        QCOMPARE(Loans::ofBook(Loans::all(library), books.lighthouse).first().end, Loan::End::WrittenOff);
        QVERIFY(PaperCopies::of(library, books.lighthouse).isEmpty());
        QStringList pills{"Overdue · due " + day(QDate(2026, 3, 5)), "Paper", "Paper", "Paper × 2", "Wishlist", "Wishlist"};
        pills.sort();
        QTRY_COMPARE(said(desk, "heldBadgeText"), pills);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // What a write-off will do is the lending desk's to say, by the library's
    // rule (#419): the last paper copy of a book that has a file leaves the
    // book as an ebook, on no wishlist.
    void writingOffTheLastCopyOfAnEbookKeepsTheEbook() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.storm > 0);
        Library &library = *desk.backend->library();
        QVERIFY(withAFile(desk, books.lighthouse));
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1280, 900)));
        QVERIFY(view(desk, "covers"));

        select(desk, books.lighthouse);
        QTRY_VERIFY(desk.shows("writeOffButton"));
        QVERIFY(desk.run("library.write_off"));
        QTRY_VERIFY(desk.find("writeOffDialog") && desk.find("writeOffDialog")->property("opened").toBool());
        QCOMPARE(desk.find("writeOffWhat")->property("text").toString(),
                 QString("It is the book's only paper copy: the book stays in your library as an ebook."));
        QMetaObject::invokeMethod(desk.find("writeOffConfirm"), "clicked");
        QTRY_VERIFY(!desk.find("writeOffDialog")->property("opened").toBool());
        QVERIFY(PaperCopies::of(library, books.lighthouse).isEmpty());
        QCOMPARE(library.book(books.lighthouse)->held(), QString("digital"));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // In German (whose words are longer), under a mouse and under fingers,
    // the question and the details' row of buttons fit at every size (#407),
    // with each thing a write-off can say it will do (#419): of one of two
    // copies, of the last, and of the last of a book with a file.
    void writingOffFitsInGerman() {
        QStringList problems;
        for (const bool touch : {false, true}) {
            Desk desk("de", touch ? QByteArray() : lightTheme, touch);
            const Books books = lendSome(desk);
            QVERIFY(books.storm > 0);
            QVERIFY(withAFile(desk, books.storm));
            QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
            QVERIFY(view(desk, "covers"));
            for (const QSize &size : dialogSizes()) {
                QVERIFY(desk.resize(size));
                desk.settle(2);
                const auto look = [&](const QString &state) {
                    Survey survey{desk.window, desk.touch, {}};
                    survey.walk();
                    for (const QString &problem : std::as_const(survey.problems))
                        problems << QString("%1%2 %3x%4: %5")
                                        .arg(state, touch ? " touch" : "")
                                        .arg(size.width())
                                        .arg(size.height())
                                        .arg(problem);
                };
                for (const qint64 book : {books.harbour, books.lighthouse, books.storm}) {
                    select(desk, book);
                    look("details");
                    QVERIFY(desk.run("library.write_off"));
                    QVERIFY(desk.waitForPopup());
                    look("dialog");
                    QVERIFY(desk.closePopups());
                }
            }
            QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
        }
        problems.removeDuplicates();
        QVERIFY2(problems.isEmpty(), qPrintable(problems.mid(0, 40).join('\n')));
    }

    // The pill in the other languages: the words are the catalogs'.
    void thePillIsInTheDesktopsLanguage() {
        for (const QByteArray language : {"de", "nl", "fr", "es-MX"}) {
            Desk desk(language, {}, false);
            const Books books = lendSome(desk);
            QVERIFY(books.storm > 0);
            QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
            QVERIFY(desk.resize(QSize(1280, 900)));
            QVERIFY(view(desk, "covers"));
            QTRY_VERIFY(!said(desk, "heldBadgeText").isEmpty());
            for (const QString &pill : said(desk, "heldBadgeText"))
                QVERIFY2(!pill.contains("lent out") && !pill.contains("Overdue"), qPrintable(language + ": " + pill));
        }
    }
};

QTEST_MAIN(LoanShelfTests)
#include "loanshelf_tests.moc"
