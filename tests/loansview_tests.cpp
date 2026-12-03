// The Loans view, in the window (#378): every loan of the library, a row
// each (book, copy when the book has more than one, borrower, lent, where,
// due, returned), opening on the loans still out with the ended ones a toggle
// away, sorted by any column, narrowed to one borrower, renaming a borrower,
// and going from a loan to its book. The day is set, never read from the clock.

#include <QDate>
#include <QLocale>
#include <QQuickStyle>
#include <QtTest>
#include <algorithm>

#include "desk.h"
#include "lendingdesk.h"
#include "loans.h"
#include "papercopies.h"

class LoansViewTests : public QObject {
    Q_OBJECT

    // The day the window is asked about in every test.
    inline static const QDate today{2026, 3, 10};

    struct Books {
        qint64 lighthouse = 0; // its one copy lent to Peter Jansen on 1 March
        qint64 harbour = 0;    // the second of its two copies lent to Peter Jansen on 20 February, at the office
        qint64 storm = 0;      // lent to Marieke de Vries on 1 February, due back on 5 March: overdue
        qint64 quay = 0;       // lent to Ada Lovelace on 2 January, back on 15 January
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
        books.harbour = entry(library, "The Harbour");
        books.storm = entry(library, "The Storm");
        books.quay = entry(library, "The Quay");
        const auto second = PaperCopies::add(library, books.harbour);
        const auto copyOf = [&library](qint64 book) { return PaperCopies::of(library, book).value(0).id; };
        const auto lent = [&library](qint64 copy, const QString &borrower, QDate on, const QString &note = {}, QDate due = {}) {
            return Loans::lend(library, {.copy = copy, .borrower = borrower, .lent = on, .note = note, .due = due});
        };
        const auto quay = lent(copyOf(books.quay), "Ada Lovelace", QDate(2026, 1, 2));
        if (!second || !lent(copyOf(books.lighthouse), "Peter Jansen", QDate(2026, 3, 1))
            || !lent(second->id, "Peter Jansen", QDate(2026, 2, 20), "at the office")
            || !lent(copyOf(books.storm), "Marieke de Vries", QDate(2026, 2, 1), {}, QDate(2026, 3, 5)) || !quay
            || !Loans::takeBack(library, quay->id, QDate(2026, 1, 15)))
            return {};
        desk.backend->lending()->setToday(today);
        desk.backend->reload();
        return books;
    }

    [[nodiscard]] static QString day(QDate date) { return QLocale().toString(date, QLocale::ShortFormat); }

    // The item of a name under another, by the items they hold.
    [[nodiscard]] static QQuickItem *within(QQuickItem *item, const QString &name) {
        QList<QQuickItem *> items{item->childItems()};
        while (!items.isEmpty()) {
            QQuickItem *child = items.takeFirst();
            if (child->objectName() == name)
                return child;
            items << child->childItems();
        }
        return nullptr;
    }
    // The view's rows as they are on screen, top to bottom: what each of its
    // cells says, in the order of the columns.
    [[nodiscard]] static QList<QStringList> rows(const Desk &desk) {
        static const QStringList columns{"book", "copy", "borrower", "lent", "where", "due", "returned"};
        QList<QQuickItem *> lines;
        QList<QQuickItem *> items{desk.item("loansList")};
        while (!items.isEmpty() && items.first()) {
            QQuickItem *item = items.takeFirst();
            if (!item->isVisible())
                continue;
            if (item->objectName() == "loanRow")
                lines << item;
            else
                items << item->childItems();
        }
        std::ranges::sort(lines, {}, [](const QQuickItem *line) { return line->y(); });
        QList<QStringList> said;
        for (QQuickItem *line : lines) {
            QStringList cells;
            for (const QString &column : columns) {
                const QQuickItem *cell = within(line, "loanCell-" + column);
                cells << (cell && cell->isVisible() ? cell->property("text").toString() : QString());
            }
            said << cells;
        }
        return said;
    }
    // Of each row, one column.
    [[nodiscard]] static QStringList column(const Desk &desk, int at) {
        QStringList cells;
        for (const QStringList &row : rows(desk))
            cells << row.value(at);
        return cells;
    }

    // The line on screen of a book's loan.
    [[nodiscard]] static QQuickItem *line(const Desk &desk, const QString &title) {
        QList<QQuickItem *> items{desk.item("loansList")};
        while (!items.isEmpty()) {
            QQuickItem *item = items.takeFirst();
            if (item->objectName() == "loanRow" && item->isVisible() && item->property("title").toString() == title)
                return item;
            items << item->childItems();
        }
        return nullptr;
    }

    [[nodiscard]] static bool open(Desk &desk) {
        if (!desk.run("library.loans"))
            return false;
        return QTest::qWaitFor([&] { return desk.find("loansView") && desk.find("loansView")->property("opened").toBool(); }, 3000);
    }
    static void toggle(Desk &desk, const QString &name) {
        QObject *button = desk.find(name);
        button->setProperty("checked", !button->property("checked").toBool());
        desk.settle();
    }
    static void click(Desk &desk, const QString &name) {
        QMetaObject::invokeMethod(desk.find(name), "clicked");
        desk.settle();
    }

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void itOpensOnTheLoansStillOut() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.quay > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1280, 900)));
        desk.quicken();
        QVERIFY(open(desk));

        // The oldest first; the copy only of the book that has two; overdue in words.
        const QList<QStringList> wanted{
            {"The Storm", "", "Marieke de Vries", day(QDate(2026, 2, 1)), "", "Overdue · due " + day(QDate(2026, 3, 5)), ""},
            {"The Harbour", "Copy 2", "Peter Jansen", day(QDate(2026, 2, 20)), "at the office", "", ""},
            {"The Lighthouse", "", "Peter Jansen", day(QDate(2026, 3, 1)), "", "", ""},
        };
        QTRY_COMPARE(rows(desk), wanted);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void theEndedLoansAreASwitchAway() {
        Desk desk("en", {}, false);
        QVERIFY(lendSome(desk).quay > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1280, 900)));
        QVERIFY(open(desk));
        QTRY_COMPARE(rows(desk).size(), 3);

        toggle(desk, "loansEnded");
        QTRY_COMPARE(rows(desk).size(), 4);
        QCOMPARE(rows(desk).first(),
                 (QStringList{"The Quay", "", "Ada Lovelace", day(QDate(2026, 1, 2)), "", "", day(QDate(2026, 1, 15))}));
        toggle(desk, "loansEnded");
        QTRY_COMPARE(rows(desk).size(), 3);
        QVERIFY(!column(desk, 2).contains("Ada Lovelace"));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void aHeadingSortsByItsColumnAndAgainTheOtherWay() {
        Desk desk("en", {}, false);
        QVERIFY(lendSome(desk).quay > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1280, 900)));
        QVERIFY(open(desk));
        QTRY_COMPARE(rows(desk).size(), 3);

        click(desk, "loansHeading-borrower");
        QTRY_COMPARE(column(desk, 2), (QStringList{"Marieke de Vries", "Peter Jansen", "Peter Jansen"}));
        click(desk, "loansHeading-borrower");
        QTRY_COMPARE(column(desk, 2), (QStringList{"Peter Jansen", "Peter Jansen", "Marieke de Vries"}));
        click(desk, "loansHeading-book");
        QTRY_COMPARE(column(desk, 0), (QStringList{"The Harbour", "The Lighthouse", "The Storm"}));
        click(desk, "loansHeading-book");
        QTRY_COMPARE(column(desk, 0), (QStringList{"The Storm", "The Lighthouse", "The Harbour"}));
        // A loan with no due day after those that have one.
        click(desk, "loansHeading-due");
        QTRY_COMPARE(column(desk, 0), (QStringList{"The Storm", "The Harbour", "The Lighthouse"}));
        click(desk, "loansHeading-lent");
        QTRY_COMPARE(column(desk, 0), (QStringList{"The Storm", "The Harbour", "The Lighthouse"}));
        click(desk, "loansHeading-lent");
        QTRY_COMPARE(column(desk, 0), (QStringList{"The Lighthouse", "The Harbour", "The Storm"}));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void oneBorrowerIsShownAloneAndRenamed() {
        Desk desk("en", {}, false);
        QVERIFY(lendSome(desk).quay > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1280, 900)));
        QVERIFY(open(desk));
        QTRY_COMPARE(rows(desk).size(), 3);
        const Library &library = *desk.backend->library();

        // Everyone, then the names lent to in the order of the alphabet.
        QObject *who = desk.find("loansBorrower");
        QVERIFY(!desk.shows("loansRename"));
        QMetaObject::invokeMethod(who, "activated", Q_ARG(int, 3));
        QTRY_COMPARE(column(desk, 0), (QStringList{"The Harbour", "The Lighthouse"}));
        // What one borrower has and had.
        QMetaObject::invokeMethod(who, "activated", Q_ARG(int, 1));
        QTRY_VERIFY(desk.find("loansNone")->property("visible").toBool());
        QVERIFY(desk.find("loansNone")->property("text").toString().contains("Ada Lovelace"));
        toggle(desk, "loansEnded");
        QTRY_COMPARE(column(desk, 0), QStringList{"The Quay"});

        // Renamed: every loan of the name follows, and the view shows the new name.
        QMetaObject::invokeMethod(who, "activated", Q_ARG(int, 3));
        QTRY_VERIFY(desk.shows("loansRename"));
        click(desk, "loansRename");
        QTRY_VERIFY(desk.shows("loansRenameTo"));
        QCOMPARE(desk.find("loansRenameTo")->property("text").toString(), QString("Peter Jansen"));
        desk.find("loansRenameTo")->setProperty("text", "Peter J.");
        click(desk, "loansRenameConfirm");
        QTRY_COMPARE(column(desk, 2), (QStringList{"Peter J.", "Peter J."}));
        QCOMPARE(Loans::borrowers(Loans::all(library)), (QStringList{"Ada Lovelace", "Marieke de Vries", "Peter J."}));
        QCOMPARE(who->property("currentText").toString(), QString("Peter J."));

        // To a name in use, written otherwise: the two are one borrower, written as it was typed.
        click(desk, "loansRename");
        desk.find("loansRenameTo")->setProperty("text", "  marieke de vries ");
        click(desk, "loansRenameConfirm");
        QTRY_COMPARE(column(desk, 2), (QStringList{"marieke de vries", "marieke de vries", "marieke de vries"}));
        QCOMPARE(Loans::borrowers(Loans::all(library)), (QStringList{"Ada Lovelace", "marieke de vries"}));
        QVERIFY(!desk.shows("loansProblem"));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void aLoanGoesToItsBook() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.quay > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1280, 900)));
        QVERIFY(open(desk));
        QTRY_COMPARE(rows(desk).size(), 3);
        // A search that hides it is let go of.
        desk.backend->books()->setQuery("Lighthouse");
        // Pressed twice, a line goes to its book at once (#411: pressed once, it is chosen).
        QQuickItem *harbour = line(desk, "The Harbour");
        QVERIFY(harbour);
        QMetaObject::invokeMethod(harbour, "doubleClicked");
        QTRY_VERIFY(!desk.find("loansView")->property("opened").toBool());
        // It stays selected once the shelf has taken in the rows the search hid (#413).
        desk.settle();
        QCOMPARE(desk.find("library")->property("selectedId").toLongLong(), books.harbour);

        // Pressed once, the line is chosen; the button under the list goes to its book.
        QVERIFY(open(desk));
        QTRY_VERIFY(line(desk, "The Storm"));
        QMetaObject::invokeMethod(line(desk, "The Storm"), "clicked");
        desk.settle();
        QVERIFY(desk.find("loansView")->property("opened").toBool());
        click(desk, "loansGoTo");
        QTRY_VERIFY(!desk.find("loansView")->property("opened").toBool());
        QTRY_COMPARE(desk.find("library")->property("selectedId").toLongLong(), books.storm);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // The copy is said, and has a column, only while a loan shown is of a
    // book with more than one (#411).
    void theCopyHasAColumnOnlyForABookWithMore() {
        Desk desk("en", {}, false);
        QVERIFY(lendSome(desk).quay > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1280, 900)));
        QVERIFY(open(desk));
        QTRY_COMPARE(rows(desk).size(), 3);
        QVERIFY(desk.shows("loansHeading-copy"));
        // Marieke de Vries has only the storm, of one copy.
        QMetaObject::invokeMethod(desk.find("loansBorrower"), "activated", Q_ARG(int, 2));
        QTRY_COMPARE(column(desk, 0), QStringList{"The Storm"});
        QTRY_VERIFY(!desk.shows("loansHeading-copy"));
        QCOMPARE(column(desk, 1), QStringList{""});
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // The line chosen is taken back, put right, or taken out of the history
    // from the buttons under the list (#411, stories 19, 20).
    void aLoanIsTakenBackAndPutRightFromTheView() {
        Desk desk("en", {}, false);
        const Books books = lendSome(desk);
        QVERIFY(books.quay > 0);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1280, 900)));
        desk.quicken();
        QVERIFY(open(desk));
        QTRY_COMPARE(rows(desk).size(), 3);
        const Library &library = *desk.backend->library();
        const auto choose = [&desk](const QString &title) {
            QQuickItem *chosen = line(desk, title);
            QMetaObject::invokeMethod(chosen, "clicked");
            desk.settle();
            return chosen != nullptr;
        };

        QVERIFY(choose("The Lighthouse"));
        click(desk, "loansTakeBack");
        QTRY_VERIFY(desk.find("takeBackDialog") && desk.find("takeBackDialog")->property("opened").toBool());
        QMetaObject::invokeMethod(desk.find("takeBackConfirm"), "clicked");
        QTRY_VERIFY(!desk.find("takeBackDialog")->property("opened").toBool());
        QCOMPARE(Loans::ofBook(Loans::all(library), books.lighthouse).first().end, Loan::End::Returned);
        QTRY_COMPARE(column(desk, 0), (QStringList{"The Storm", "The Harbour"}));
        QVERIFY(desk.find("loansView")->property("opened").toBool());

        QVERIFY(choose("The Storm"));
        click(desk, "loansCorrect");
        QTRY_VERIFY(desk.find("loanEditDialog") && desk.find("loanEditDialog")->property("opened").toBool());
        QCOMPARE(desk.find("loanEditBorrower")->property("editText").toString(), QString("Marieke de Vries"));
        QCOMPARE(desk.find("loanEditDue")->property("text").toString(), QString("3/5/2026"));
        desk.find("loanEditDue")->setProperty("text", "");
        desk.find("loanEditWhere")->setProperty("text", "at the market");
        QMetaObject::invokeMethod(desk.find("loanEditConfirm"), "clicked");
        QTRY_VERIFY(!desk.find("loanEditDialog")->property("opened").toBool());
        const Loan storm = Loans::ofBook(Loans::all(library), books.storm).first();
        QVERIFY(!storm.due.isValid());
        QCOMPARE(storm.note, QString("at the market"));
        QTRY_COMPARE(rows(desk).first().value(4), QString("at the market"));

        QVERIFY(choose("The Harbour"));
        click(desk, "loansCorrect");
        QTRY_VERIFY(desk.find("loanEditDialog")->property("opened").toBool());
        click(desk, "loanEditRemove");
        QTRY_VERIFY(desk.shows("loanEditAsk"));
        click(desk, "loanEditRemoveConfirm");
        QTRY_VERIFY(!desk.find("loanEditDialog")->property("opened").toBool());
        QVERIFY(Loans::ofBook(Loans::all(library), books.harbour).isEmpty());
        QTRY_COMPARE(column(desk, 0), QStringList{"The Storm"});
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // The view at every size, in German (whose words are longer), right to
    // left, under fingers, and in a light theme; its words in the catalogs.
    void itFitsEverySizeAndLanguage() {
        struct Way {
            QByteArray language;
            QByteArray colors;
            bool touch;
        };
        QStringList problems;
        for (const Way &way : {Way{"en", {}, false}, Way{"de", lightTheme, false}, Way{"ar", lightTheme, false}, Way{"nl", {}, true}}) {
            Desk desk(way.language, way.colors, way.touch);
            QVERIFY(lendSome(desk).quay > 0);
            QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
            for (const QSize &size : dialogSizes()) {
                QVERIFY(desk.resize(size));
                QVERIFY(open(desk));
                QVERIFY(desk.waitForPopup());
                QTRY_VERIFY(!rows(desk).isEmpty());
                Survey survey{desk.window, desk.touch, {}};
                survey.walk();
                for (const QString &problem : std::as_const(survey.problems))
                    problems
                        << QString("%1 %2x%3: %4").arg(QString::fromLatin1(way.language)).arg(size.width()).arg(size.height()).arg(problem);
                desk.shot(QString("loans-%1%2-%3x%4")
                              .arg(QString::fromLatin1(way.language), way.touch ? "-touch" : "")
                              .arg(size.width())
                              .arg(size.height()));
                QVERIFY(desk.closePopups());
            }
            if (way.language == "de") {
                QVERIFY(open(desk));
                QTRY_VERIFY(desk.find("loansHeading-borrower"));
                QCOMPARE(desk.find("loansHeading-borrower")->property("text").toString(), QString("Verliehen an"));
                QCOMPARE(desk.find("loansEnded")->property("text").toString(), QString("Auch beendete Ausleihen"));
            }
            QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
        }
        problems.removeDuplicates();
        QVERIFY2(problems.isEmpty(), qPrintable(problems.mid(0, 40).join('\n')));
    }
};

QTEST_MAIN(LoansViewTests)
#include "loansview_tests.moc"
