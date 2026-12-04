// The library card in the book's details (#377): one card per paper copy,
// headed by the copy's name, with a row per loan, its lent stamp and its
// returned stamp; overdue stamped in red, a written-off copy's loan stamped
// NOT RETURNED and its card kept after the copy is gone. The card looks the
// same in every theme, says its words in the desktop's language, and lends
// and takes back with the dialogs the details already have. The day is set,
// never read from the clock.

#include <QColor>
#include <QDate>
#include <QLocale>
#include <QQmlContext>
#include <QQmlProperty>
#include <QQuickStyle>
#include <QtTest>

#include "desk.h"
#include "lendingdesk.h"
#include "loans.h"
#include "papercopies.h"

class LibraryCardTests : public QObject {
    Q_OBJECT

    // The day the window is asked about in every test.
    inline static const QDate today{2026, 3, 10};

    struct Books {
        // Three copies: the first lent twice (back once, now overdue), the
        // second never lent, the third lent, written off and gone.
        qint64 lighthouse = 0;
        qint64 pier = 0; // two copies, both at home
    };

    [[nodiscard]] static qint64 entry(Library &library, const QString &title) {
        BookMeta meta;
        meta.title = title;
        meta.authors = {"Ann Author"};
        return library.addEntry(meta, true).id;
    }

    static Books lendSome(Desk &desk) {
        Library &library = *desk.backend->library();
        Books books;
        books.lighthouse = entry(library, "The Lighthouse");
        books.pier = entry(library, "The Pier");
        const auto second = PaperCopies::add(library, books.lighthouse);
        const auto third = PaperCopies::add(library, books.lighthouse);
        std::ignore = PaperCopies::add(library, books.pier); // read back through the window
        const qint64 first = PaperCopies::of(library, books.lighthouse).value(0).id;
        if (!second || !third)
            return {};
        const auto lend = [&library](qint64 copy, const QString &borrower, QDate on, const QString &note = {}, QDate due = {}) {
            return Loans::lend(library, {.copy = copy, .borrower = borrower, .lent = on, .note = note, .due = due});
        };
        const auto back = lend(first, "Peter Jansen", QDate(2026, 1, 5), "at the office");
        if (!back || !Loans::takeBack(library, back->id, QDate(2026, 2, 1)))
            return {};
        const auto gone = lend(third->id, "Joost Bakker", QDate(2026, 1, 20));
        if (!gone || !Loans::writeOff(library, gone->id, QDate(2026, 3, 1)) || !Loans::removeCopy(library, third->id))
            return {};
        if (!lend(first, "Marieke de Vries", QDate(2026, 2, 10), {}, QDate(2026, 3, 5)))
            return {};
        desk.backend->lending()->setToday(today);
        desk.backend->reload();
        return books;
    }

    [[nodiscard]] static QString day(QDate date) { return QLocale().toString(date, QLocale::ShortFormat); }

    // Every visible item of a name under `from`, in the order they are laid out.
    [[nodiscard]] static QList<QQuickItem *> within(QQuickItem *from, const QString &name) {
        QList<QQuickItem *> found;
        QList<QQuickItem *> items{from};
        while (!items.isEmpty()) {
            QQuickItem *item = items.takeFirst();
            if (!item->isVisible())
                continue;
            if (item->objectName() == name)
                found << item;
            items = item->childItems() + items;
        }
        return found;
    }
    [[nodiscard]] static QList<QQuickItem *> cards(const Desk &desk) { return within(desk.item("details"), "libraryCard"); }
    [[nodiscard]] static QStringList texts(QQuickItem *from, const QString &name) {
        QStringList said;
        for (QQuickItem *item : within(from, name))
            said << item->property("text").toString();
        return said;
    }
    // What a screen reader says of each item of a name.
    [[nodiscard]] static QStringList spoken(QQuickItem *from, const QString &name) {
        QStringList said;
        for (QQuickItem *item : within(from, name))
            said << QQmlProperty(item, "Accessible.name", qmlContext(item)).read().toString();
        return said;
    }

    static void select(Desk &desk, qint64 book) {
        QMetaObject::invokeMethod(desk.window, "selectOnShelf", Q_ARG(QVariant, book));
        desk.settle();
    }

    [[nodiscard]] static bool opened(Desk &desk, qint64 book) {
        if (!desk.show() || !desk.resize(QSize(1280, 900)))
            return false;
        select(desk, book);
        return QTest::qWaitFor([&] { return !cards(desk).isEmpty(); }, 3000);
    }

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void eachCopyHasACardWithItsWholeHistory() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.pier > 0);
        QVERIFY2(opened(desk, books.lighthouse), qPrintable(desk.warnings.join('\n')));

        const QList<QQuickItem *> shown = cards(desk);
        QCOMPARE(shown.size(), 3);
        QCOMPARE(texts(shown.at(0), "cardName"), QStringList{"Copy 1"});
        QCOMPARE(texts(shown.at(1), "cardName"), QStringList{"Copy 2"});
        QCOMPARE(texts(shown.at(2), "cardName"), QStringList{"A copy no longer here"});

        // A row per loan, in the order lent; the stamps are words.
        QCOMPARE(texts(shown.at(0), "cardBorrower"), (QStringList{"Peter Jansen", "Marieke de Vries"}));
        QCOMPARE(texts(shown.at(0), "cardNote"), QStringList{"at the office"});
        QCOMPARE(texts(shown.at(0), "cardStamp"), (QStringList{day(QDate(2026, 1, 5)), day(QDate(2026, 2, 1)), day(QDate(2026, 2, 10)),
                                                               "OVERDUE\ndue " + day(QDate(2026, 3, 5))}));
        QVERIFY(texts(shown.at(1), "cardBorrower").isEmpty());
        QCOMPARE(texts(shown.at(2), "cardBorrower"), QStringList{"Joost Bakker"});
        QCOMPARE(texts(shown.at(2), "cardStamp"), (QStringList{day(QDate(2026, 1, 20)), "NOT RETURNED"}));

        // Overdue and not returned are stamped in red; the rest in the stamp's own ink.
        QStringList red;
        for (QQuickItem *stamp : within(desk.item("details"), "cardStamp"))
            if (stamp->property("red").toBool())
                red << stamp->property("text").toString();
        QCOMPARE(red, (QStringList{"OVERDUE\ndue " + day(QDate(2026, 3, 5)), "NOT RETURNED"}));

        // A screen reader reads each row whole, and each stamp for what it is.
        QCOMPARE(
            spoken(shown.at(0), "cardRow"),
            (QStringList{"Peter Jansen, at the office: lent on " + day(QDate(2026, 1, 5)) + ", returned on " + day(QDate(2026, 2, 1)),
                         "Marieke de Vries: lent on " + day(QDate(2026, 2, 10)) + ", overdue, due back on " + day(QDate(2026, 3, 5))}));
        QCOMPARE(spoken(shown.at(2), "cardRow"), QStringList{"Joost Bakker: lent on " + day(QDate(2026, 1, 20)) + ", not returned"});
        QCOMPARE(spoken(shown.at(2), "cardStamp"), (QStringList{"Lent on " + day(QDate(2026, 1, 20)), "Not returned"}));
        QCOMPARE(QQmlProperty(shown.at(2), "Accessible.name", qmlContext(shown.at(2))).read().toString(),
                 QString("Library card: A copy no longer here"));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // Cream stock, ruled rows, a monospace hand: the same in a dark theme and a light one.
    void theCardLooksTheSameInEveryTheme() {
        QList<QColor> stock;
        for (const QByteArray &colors : {QByteArray(), lightTheme}) {
            Desk desk("en", colors, false);
            const Books books = lendSome(desk);
            QVERIFY(books.pier > 0);
            QVERIFY2(opened(desk, books.lighthouse), qPrintable(desk.warnings.join('\n')));
            QQuickItem *card = cards(desk).first();
            stock << card->property("color").value<QColor>();
            for (QQuickItem *name : within(card, "cardBorrower"))
                QCOMPARE(name->property("font").value<QFont>().family(), QFont("monospace").family());
            QVERIFY(desk.resize(QSize(1280, 1700))); // every card in the picture
            desk.settle(2);
            desk.shot(colors.isEmpty() ? "librarycard-dark" : "librarycard-light");
        }
        QCOMPARE(stock.at(0), stock.at(1));
        QCOMPARE(stock.at(0), QColor("#f3ead3"));
    }

    void lendAndTakeBackFromTheCard() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.pier > 0);
        QVERIFY2(opened(desk, books.pier), qPrintable(desk.warnings.join('\n')));
        desk.quicken();
        Library &library = *desk.backend->library();

        // Lending from the second card lends the second copy.
        QQuickItem *second = cards(desk).at(1);
        QCOMPARE(within(cards(desk).at(0), "cardReturned").size(), 0);
        QCOMPARE(within(second, "cardLend").size(), 1);
        QMetaObject::invokeMethod(within(second, "cardLend").value(0), "clicked");
        QTRY_VERIFY(desk.find("lendDialog") && desk.find("lendDialog")->property("opened").toBool());
        QCOMPARE(desk.find("lendCopy")->property("currentIndex").toInt(), 1);
        desk.find("lendBorrower")->setProperty("editText", "Ada Lovelace");
        QMetaObject::invokeMethod(desk.find("lendConfirm"), "clicked");
        QTRY_VERIFY(!desk.find("lendDialog")->property("opened").toBool());
        const QList<Loan> out = Loans::ofBook(Loans::out(Loans::all(library)), books.pier);
        QCOMPARE(out.size(), 1);
        QCOMPARE(out.first().copy, PaperCopies::of(library, books.pier).at(1).id);
        QTRY_COMPARE(texts(cards(desk).at(1), "cardBorrower"), QStringList{"Ada Lovelace"});
        QTRY_COMPARE(within(cards(desk).at(1), "cardLend").size(), 0);

        // And it comes back from the same card, on the day said.
        QCOMPARE(within(cards(desk).at(1), "cardReturned").size(), 1);
        QMetaObject::invokeMethod(within(cards(desk).at(1), "cardReturned").value(0), "clicked");
        QTRY_VERIFY(desk.find("takeBackDialog") && desk.find("takeBackDialog")->property("opened").toBool());
        desk.find("takeBackDay")->setProperty("text", "2026-03-10");
        QMetaObject::invokeMethod(desk.find("takeBackConfirm"), "clicked");
        QTRY_VERIFY(!desk.find("takeBackDialog")->property("opened").toBool());
        QCOMPARE(Loans::ofBook(Loans::all(library), books.pier).first().end, Loan::End::Returned);
        QTRY_COMPARE(texts(cards(desk).at(1), "cardStamp"), (QStringList{day(today), day(today)}));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // Two copies out: Returned on the card takes back that card's loan.
    void returnedOnACardChoosesItsLoan() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.pier > 0);
        Library &library = *desk.backend->library();
        for (const PaperCopy &copy : PaperCopies::of(library, books.pier))
            QVERIFY(Loans::lend(library, {.copy = copy.id, .borrower = "Peter Jansen", .lent = QDate(2026, 3, 1), .note = {}, .due = {}}));
        desk.backend->reload();
        QVERIFY2(opened(desk, books.pier), qPrintable(desk.warnings.join('\n')));
        desk.quicken();

        QCOMPARE(within(cards(desk).at(1), "cardReturned").size(), 1);
        QMetaObject::invokeMethod(within(cards(desk).at(1), "cardReturned").value(0), "clicked");
        QTRY_VERIFY(desk.find("takeBackDialog") && desk.find("takeBackDialog")->property("opened").toBool());
        QCOMPARE(desk.find("takeBackLoan")->property("currentIndex").toInt(), 1);
        QVERIFY(desk.closePopups());
    }

    // A copy that is not coming back is written off from its card (#407):
    // the copy leaves, and its card stays with the book, stamped NOT RETURNED.
    void aCopyIsWrittenOffFromItsCard() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.pier > 0);
        QVERIFY2(opened(desk, books.lighthouse), qPrintable(desk.warnings.join('\n')));
        desk.quicken();
        const Library &library = *desk.backend->library();

        QCOMPARE(texts(cards(desk).at(0), "cardWriteOff"), QStringList{"Not coming back"});
        QVERIFY(within(cards(desk).at(1), "cardWriteOff").isEmpty()); // at home
        QVERIFY(within(cards(desk).at(2), "cardWriteOff").isEmpty()); // gone already
        QMetaObject::invokeMethod(within(cards(desk).at(0), "cardWriteOff").value(0), "clicked");
        QTRY_VERIFY(desk.find("writeOffDialog") && desk.find("writeOffDialog")->property("opened").toBool());
        QCOMPARE(desk.find("writeOffWho")->property("text").toString(), "Lent to Marieke de Vries on " + day(QDate(2026, 2, 10)));
        QMetaObject::invokeMethod(desk.find("writeOffConfirm"), "clicked");
        QTRY_VERIFY(!desk.find("writeOffDialog")->property("opened").toBool());
        QCOMPARE(PaperCopies::of(library, books.lighthouse).size(), 1);

        // The copy never lent is left (now the one copy, so "Copy 1"); the
        // written-off one's card stays, as a copy no longer here.
        QTRY_COMPARE(texts(cards(desk).at(1), "cardName"), QStringList{"A copy no longer here"});
        QCOMPARE(cards(desk).size(), 3);
        QCOMPARE(texts(cards(desk).at(0), "cardName"), QStringList{"Copy 1"});
        QVERIFY(texts(cards(desk).at(0), "cardBorrower").isEmpty());
        QCOMPARE(texts(cards(desk).at(1), "cardBorrower"), (QStringList{"Peter Jansen", "Marieke de Vries"}));
        QCOMPARE(texts(cards(desk).at(1), "cardStamp"),
                 (QStringList{day(QDate(2026, 1, 5)), day(QDate(2026, 2, 1)), day(QDate(2026, 2, 10)), "NOT RETURNED"}));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // A row of a card is pressed to put its loan right (#411, story 19).
    void aLoanIsPutRightFromItsRow() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.pier > 0);
        QVERIFY2(opened(desk, books.lighthouse), qPrintable(desk.warnings.join('\n')));
        desk.quicken();
        const Library &library = *desk.backend->library();

        QQuickItem *marieke = within(cards(desk).at(0), "cardRow").value(1);
        QVERIFY(marieke);
        QMetaObject::invokeMethod(marieke, "clicked");
        QTRY_VERIFY(desk.find("loanEditDialog") && desk.find("loanEditDialog")->property("opened").toBool());
        QCOMPARE(desk.find("loanEditBorrower")->property("editText").toString(), QString("Marieke de Vries"));
        QCOMPARE(desk.find("loanEditLent")->property("text").toString(), QString("2/10/2026"));
        desk.find("loanEditBorrower")->setProperty("editText", "Marieke de Vries-Smit");
        desk.find("loanEditLent")->setProperty("text", "2026-02-11");
        QMetaObject::invokeMethod(desk.find("loanEditConfirm"), "clicked");
        QTRY_VERIFY(!desk.find("loanEditDialog")->property("opened").toBool());
        const Loan corrected = Loans::out(Loans::ofBook(Loans::all(library), books.lighthouse)).first();
        QCOMPARE(corrected.borrower, QString("Marieke de Vries-Smit"));
        QCOMPARE(corrected.lent, QDate(2026, 2, 11));
        QTRY_COMPARE(texts(cards(desk).at(0), "cardBorrower"), (QStringList{"Peter Jansen", "Marieke de Vries-Smit"}));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // A copy two computers each lent while apart has both loans on its card,
    // and each is taken back on its own (#411, story 46).
    void twoOpenLoansOfACopyAreEachTakenBack() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.pier > 0);
        Library &library = *desk.backend->library();
        const qint64 first = PaperCopies::of(library, books.pier).value(0).id;
        const auto peter =
            Loans::lend(library, {.copy = first, .borrower = "Peter Jansen", .lent = QDate(2026, 3, 1), .note = {}, .due = {}});
        QVERIFY(peter && Loans::takeBack(library, peter->id, QDate(2026, 3, 2)));
        QVERIFY(Loans::lend(library, {.copy = first, .borrower = "Ada Lovelace", .lent = QDate(2026, 3, 3), .note = {}, .due = {}}));
        // As the other computer's loan arrives: Peter's open again beside Ada's.
        QVERIFY(Loans::correct(library, peter->id, {.borrower = {}, .lent = {}, .note = {}, .due = {}, .ended = QDate()}));
        desk.backend->lending()->forget();
        QVERIFY2(opened(desk, books.pier), qPrintable(desk.warnings.join('\n')));
        desk.quicken();

        QTRY_COMPARE(within(cards(desk).at(0), "cardReturned").size(), 2);
        QCOMPARE(texts(cards(desk).at(0), "cardReturned"), (QStringList{"Back from Peter Jansen", "Back from Ada Lovelace"}));
        QMetaObject::invokeMethod(within(cards(desk).at(0), "cardReturned").value(1), "clicked");
        QTRY_VERIFY(desk.find("takeBackDialog") && desk.find("takeBackDialog")->property("opened").toBool());
        QTRY_VERIFY(desk.shows("takeBackLoan"));
        QCOMPARE(desk.find("takeBackLoan")->property("currentText").toString(), QString("Copy 1, lent to Ada Lovelace"));
        QMetaObject::invokeMethod(desk.find("takeBackConfirm"), "clicked");
        QTRY_VERIFY(!desk.find("takeBackDialog")->property("opened").toBool());
        const QList<Loan> open = Loans::out(Loans::ofBook(Loans::all(library), books.pier));
        QCOMPARE(open.size(), 1);
        QCOMPARE(open.first().borrower, QString("Peter Jansen"));
        QTRY_COMPARE(texts(cards(desk).at(0), "cardReturned"), QStringList{"Returned"});
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // The words are the catalogs', the days the language's.
    void theCardIsInTheDesktopsLanguage() {
        for (const QByteArray language : {"de", "nl", "fr", "es-MX"}) {
            Desk desk(language, {}, false);
            const Books books = lendSome(desk);
            QVERIFY(books.pier > 0);
            QVERIFY2(opened(desk, books.lighthouse), qPrintable(desk.warnings.join('\n')));
            const QList<QQuickItem *> shown = cards(desk);
            QVERIFY2(!texts(shown.at(0), "cardName").contains("Copy 1"), qPrintable(language));
            QVERIFY2(!texts(shown.at(2), "cardName").contains("A copy no longer here"), qPrintable(language));
            const QStringList stamps = texts(shown.at(0), "cardStamp");
            QCOMPARE(stamps.value(0), day(QDate(2026, 1, 5)));
            QVERIFY2(!stamps.value(3).contains("OVERDUE"), qPrintable(language + ": " + stamps.value(3)));
            QVERIFY2(!texts(shown.at(2), "cardStamp").contains("NOT RETURNED"), qPrintable(language));
        }
    }

    // Nothing on the card is cut or overlaps, wide and narrow.
    void theCardFitsThePane() {
        Desk desk("de", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.pier > 0);
        QVERIFY2(opened(desk, books.lighthouse), qPrintable(desk.warnings.join('\n')));
        for (const QSize &size : {QSize(1280, 900), QSize(1180, 780), QSize(800, 640)}) {
            QVERIFY(desk.resize(size));
            desk.settle(2);
            Survey survey{desk.window, desk.touch, {}};
            survey.walk();
            QStringList onCards;
            for (const QString &problem : std::as_const(survey.problems))
                if (problem.contains("card", Qt::CaseInsensitive))
                    onCards << problem;
            QVERIFY2(onCards.isEmpty(), qPrintable(onCards.join('\n')));
        }
    }
};

QTEST_MAIN(LibraryCardTests)
#include "librarycard_tests.moc"
