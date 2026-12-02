// A book's paper copies in the window (#395): listed in the book's details,
// where single copies are added, changed and removed; counted on the Paper
// pill when there are several; reached by a key and named for a screen
// reader; and no longer a tick in the edit dialog once the book has copies.
// Laid out at every size, in German and right to left (the layout survey).

#include <QQmlContext>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickStyle>
#include <QtTest>

#include "desk.h"
#include "loans.h"
#include "papercopies.h"

using namespace Qt::StringLiterals;

namespace {

// A book with no file, on paper or not, selected on the shelf once the window is up.
[[nodiscard]] qint64 entry(Desk &desk, const QString &title, bool paper) {
    BookMeta meta;
    meta.title = title;
    meta.authors = {u"Ann Writer"_s};
    return desk.backend->library()->addEntry(meta, paper).id;
}

[[nodiscard]] bool select(Desk &desk, qint64 book) {
    return QTest::qWaitFor(
        [&] {
            desk.call("selectOnShelf", book);
            return desk.find("library")->property("selectedId").toLongLong() == book;
        },
        5000);
}

// The texts of the items called `name` under `root` that are on screen, in the order they stand.
[[nodiscard]] QStringList texts(QQuickItem *root, const QString &name) {
    QStringList found;
    QList<QQuickItem *> items{root};
    while (!items.isEmpty()) {
        QQuickItem *item = items.takeFirst();
        if (item->objectName() == name && item->isVisible())
            found << item->property("text").toString();
        items = item->childItems() + items;
    }
    return found;
}

// What the book's details call its copies, and what else they say of each.
[[nodiscard]] QStringList names(const Desk &desk) { return texts(desk.item("detailsCopies"), u"copyName"_s); }
[[nodiscard]] QStringList abouts(const Desk &desk) { return texts(desk.item("detailsCopies"), u"copyAbout"_s); }
// What the Paper pills on screen say, each once.
[[nodiscard]] QStringList pills(const Desk &desk) {
    QStringList said = texts(desk.window->contentItem(), u"heldBadgeText"_s);
    said.removeDuplicates();
    return said;
}

// The button that changes the copy in a row of the details.
[[nodiscard]] QObject *changeOf(const Desk &desk, int row) {
    QQuickItem *slot = desk.item(u"copyRow-%1"_s.arg(row));
    QList<QQuickItem *> items{slot};
    while (slot != nullptr && !items.isEmpty()) {
        QQuickItem *item = items.takeFirst();
        if (item->objectName() == "copyChange"_L1)
            return item;
        items << item->childItems();
    }
    return nullptr;
}

void type(const Desk &desk, const QString &field, const QString &text) { desk.find(field)->setProperty("text", text); }
void press(const Desk &desk, const QString &button) { QMetaObject::invokeMethod(desk.find(button), "clicked"); }

// The details of a book's copies as the library has them, each as its ISBN, year and note.
[[nodiscard]] QStringList kept(Desk &desk, qint64 book) {
    QStringList lines;
    for (const PaperCopy &copy : PaperCopies::of(*desk.backend->library(), book)) {
        const QJsonObject said = copy.toJson();
        lines
            << u"%1|%2|%3"_s.arg(said.value("isbn"_L1).toString()).arg(said.value("year"_L1).toInt()).arg(said.value("note"_L1).toString());
    }
    return lines;
}

} // namespace

class CopiesViewTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    // A book with two copies says so on its pill and lists them in its
    // details. A third is added there with what sets it apart, one is
    // changed, and they are removed one by one; the pill follows.
    void theDetailsListTheCopiesAndASingleOneIsAddedChangedAndRemoved() {
        Desk desk("en", QByteArray(), false);
        const qint64 book = entry(desk, u"Physics"_s, true);
        QVERIFY(PaperCopies::add(*desk.backend->library(), book));
        desk.backend->reload();
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.quicken();
        QVERIFY(select(desk, book));
        QTRY_VERIFY(desk.shows("detailsCopies"));
        QTRY_COMPARE(names(desk), (QStringList{u"Copy 1"_s, u"Copy 2"_s}));
        QCOMPARE(desk.find("copiesTitle")->property("text").toString(), u"2 paper copies"_s);
        QTRY_COMPARE(pills(desk), QStringList{u"Paper × 2"_s});

        // Added: what is no year is said and nothing is written; put right, the copy is there.
        press(desk, u"copyAdd"_s);
        QVERIFY(desk.waitForPopup());
        QCOMPARE(desk.find("copyHeading")->property("text").toString(), u"A paper copy"_s);
        type(desk, u"copyEdition"_s, u"6th"_s);
        type(desk, u"copyNote"_s, u"signed"_s);
        type(desk, u"copyIsbn"_s, u"0-306-40615-2"_s);
        type(desk, u"copyYear"_s, u"long ago"_s);
        press(desk, u"copySave"_s);
        QTRY_VERIFY(desk.shows("copyProblem"));
        QVERIFY2(desk.find("copyProblem")->property("text").toString().contains(u"is not a year"_s),
                 qPrintable(desk.find("copyProblem")->property("text").toString()));
        QCOMPARE(kept(desk, book).size(), 2);
        type(desk, u"copyYear"_s, u"1974"_s);
        press(desk, u"copySave"_s);
        QTRY_VERIFY(desk.popups().isEmpty());
        QTRY_COMPARE(names(desk), (QStringList{u"Copy 1"_s, u"Copy 2"_s, u"6th"_s}));
        QCOMPARE(abouts(desk), QStringList{u"ISBN 9780306406157 · 1974 · signed"_s});
        QCOMPARE(kept(desk, book), (QStringList{u"|0|"_s, u"|0|"_s, u"9780306406157|1974|signed"_s}));
        QTRY_COMPARE(pills(desk), QStringList{u"Paper × 3"_s});

        // Changed: the second copy gets a note, and is called by it. Its button says which copy it changes.
        QObject *change = changeOf(desk, 1);
        QVERIFY(change);
        QCOMPARE(QQmlProperty(change, "Accessible.name", qmlContext(change)).read().toString(), u"Change the paper copy Copy 2"_s);
        QMetaObject::invokeMethod(change, "clicked");
        QVERIFY(desk.waitForPopup());
        QCOMPARE(desk.find("copyHeading")->property("text").toString(), u"Paper copy: Copy 2"_s);
        type(desk, u"copyNote"_s, u"grandfather's"_s);
        press(desk, u"copySave"_s);
        QTRY_VERIFY(desk.popups().isEmpty());
        QTRY_COMPARE(names(desk), (QStringList{u"Copy 1"_s, u"grandfather's"_s, u"6th"_s}));

        // Removed, one at a time: the others stay as they were, and the pill counts down to plain "Paper".
        QMetaObject::invokeMethod(changeOf(desk, 0), "clicked");
        QVERIFY(desk.waitForPopup());
        press(desk, u"copyRemove"_s);
        QTRY_VERIFY(desk.popups().isEmpty());
        QTRY_COMPARE(names(desk), (QStringList{u"grandfather's"_s, u"6th"_s}));
        QTRY_COMPARE(pills(desk), QStringList{u"Paper × 2"_s});
        QMetaObject::invokeMethod(changeOf(desk, 0), "clicked");
        QVERIFY(desk.waitForPopup());
        press(desk, u"copyRemove"_s);
        QTRY_VERIFY(desk.popups().isEmpty());
        QTRY_COMPARE(names(desk), QStringList{u"6th"_s});
        QCOMPARE(desk.find("copiesTitle")->property("text").toString(), u"1 paper copy"_s);
        QTRY_COMPARE(pills(desk), QStringList{u"Paper"_s});
        QCOMPARE(kept(desk, book), QStringList{u"9780306406157|1974|signed"_s});
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // A copy that is lent out is not removed from the details: the dialog
    // says who has it, in the words the command line uses, and stays open.
    void aLentCopyIsNotRemovedInTheDetails() {
        Desk desk("en", QByteArray(), false);
        const qint64 book = entry(desk, u"Physics"_s, true);
        const qint64 copy = PaperCopies::of(*desk.backend->library(), book).first().id;
        QVERIFY(Loans::lend(*desk.backend->library(),
                            {.copy = copy, .borrower = u"Peter"_s, .lent = QDate(2026, 3, 2), .note = {}, .due = {}}));
        desk.backend->reload();
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.quicken();
        QVERIFY(select(desk, book));
        QTRY_COMPARE(names(desk), QStringList{u"Copy 1"_s});
        QMetaObject::invokeMethod(changeOf(desk, 0), "clicked");
        QVERIFY(desk.waitForPopup());
        press(desk, u"copyRemove"_s);
        QTRY_VERIFY(desk.shows("copyProblem"));
        QCOMPARE(desk.find("copyProblem")->property("text").toString(),
                 u"Paper copy %1 is lent out to Peter, since 2026-03-02. Removing it keeps the loan, open until it is ended."_s.arg(copy));
        QVERIFY(!desk.popups().isEmpty());
        QCOMPARE(PaperCopies::of(*desk.backend->library(), book).size(), 1);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // The key adds a copy of the selected book, to one that has none too:
    // the book is then on paper. The dialog's fields are reached with Tab.
    void theKeyAddsACopyOfTheSelectedBook() {
        Desk desk("en", QByteArray(), false);
        const qint64 book = entry(desk, u"Some Day"_s, false);
        desk.backend->reload();
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.quicken();
        QVERIFY(select(desk, book));
        QTRY_VERIFY(desk.shows("copyAdd"));
        QVERIFY(names(desk).isEmpty());
        QVERIFY(!desk.shows("copiesTitle"));
        QVERIFY(desk.run("library.copy_add"));
        QVERIFY(desk.waitForPopup());
        QTRY_VERIFY(desk.find("copyEdition")->property("activeFocus").toBool());
        QTest::keyClick(desk.window, Qt::Key_Tab);
        QTRY_VERIFY(desk.find("copyNote")->property("activeFocus").toBool());
        type(desk, u"copyNote"_s, u"from the fair"_s);
        QTest::keyClick(desk.window, Qt::Key_Return);
        QTRY_VERIFY(desk.popups().isEmpty());
        QTRY_COMPARE(names(desk), QStringList{u"from the fair"_s});
        QCOMPARE(desk.backend->library()->book(book)->held(), u"paper"_s);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // The edit dialog's tick is for a book with no copy, which it gives its
    // first. A book that has copies has no tick: saving its details leaves
    // its copies, and what they carry, as they were.
    void theTickAddsAFirstCopyAndIsGoneOnceThereAreCopies() {
        Desk desk("en", QByteArray(), false);
        const qint64 wish = entry(desk, u"Some Day"_s, false);
        const qint64 owned = entry(desk, u"Physics"_s, true);
        desk.backend->reload();
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.quicken();
        QVERIFY(select(desk, owned));
        press(desk, u"copyAdd"_s);
        QVERIFY(desk.waitForPopup());
        type(desk, u"copyNote"_s, u"signed"_s);
        press(desk, u"copySave"_s);
        QTRY_VERIFY(desk.popups().isEmpty());
        QTRY_COMPARE(kept(desk, owned), (QStringList{u"|0|"_s, u"|0|signed"_s}));

        desk.call("editBook", owned);
        QVERIFY(desk.waitForPopup());
        QVERIFY(!desk.shows("editPaper"));
        QVERIFY(desk.shows("editCopiesHint"));
        type(desk, u"editTitle"_s, u"Physics, Again"_s);
        press(desk, u"editSave"_s);
        QTRY_COMPARE(desk.backend->library()->book(owned)->meta.title, u"Physics, Again"_s);
        QCOMPARE(kept(desk, owned), (QStringList{u"|0|"_s, u"|0|signed"_s}));
        QVERIFY(desk.closePopups());

        desk.call("editBook", wish);
        QVERIFY(desk.waitForPopup());
        QVERIFY(desk.shows("editPaper"));
        QVERIFY(!desk.shows("editCopiesHint"));
        QVERIFY(!desk.find("editPaper")->property("checked").toBool());
        desk.find("editPaper")->setProperty("checked", true);
        press(desk, u"editSave"_s);
        QTRY_COMPARE(kept(desk, wish), QStringList{u"|0|"_s});
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // The list in the details and the dialog, at every size, in German and
    // right to left: nothing cut off, nothing over anything else.
    void atEverySizeInGermanAndRightToLeft() {
        QStringList found;
        for (const QByteArray &language : {QByteArray("en"), QByteArray("de"), QByteArray("ar")}) {
            Desk desk(language, language == "ar" ? lightTheme : QByteArray(), false);
            const qint64 book = entry(desk, u"Physics for Scientists and Engineers with Modern Physics"_s, true);
            QVERIFY(PaperCopies::add(*desk.backend->library(), book));
            desk.backend->reload();
            QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
            desk.quicken();
            if (desk.window->minimumWidth() > 420 || desk.window->minimumHeight() > 360)
                desk.window->setMinimumSize(QSize(420, 360));
            QVERIFY(select(desk, book));
            press(desk, u"copyAdd"_s);
            QVERIFY(desk.waitForPopup());
            type(desk, u"copyEdition"_s, u"Sixth extended international student edition"_s);
            type(desk, u"copyNote"_s, u"signed by both authors at the fair, with grandfather's bookplate"_s);
            type(desk, u"copyIsbn"_s, u"9780306406157"_s);
            type(desk, u"copyPublisher"_s, u"Featherstonehaugh, Abernathy and Sons"_s);
            type(desk, u"copyYear"_s, u"1974"_s);
            const auto look = [&](const QString &state) {
                desk.settle(1);
                Survey survey{desk.window, desk.touch, {}};
                survey.walk();
                for (const QString &problem : std::as_const(survey.problems))
                    found << u"%1 %2x%3 %4: %5"_s.arg(QString::fromLatin1(language))
                                 .arg(desk.window->width())
                                 .arg(desk.window->height())
                                 .arg(state, problem);
                desk.shot(
                    u"copies-%1-%2-%3x%4"_s.arg(QString::fromLatin1(language), state).arg(desk.window->width()).arg(desk.window->height()));
            };
            for (const QSize &size : dialogSizes()) {
                QVERIFY(desk.resize(size));
                look(u"dialog"_s);
            }
            press(desk, u"copySave"_s);
            QTRY_VERIFY(desk.popups().isEmpty());
            QTRY_COMPARE(names(desk).size(), 3);
            for (const QSize &size : sizes()) {
                QVERIFY(desk.resize(size));
                look(u"details"_s);
            }
            QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
        }
        QVERIFY2(found.isEmpty(), qPrintable(found.mid(0, 30).join(u'\n')));
    }
};

QTEST_MAIN(CopiesViewTests)
#include "copiesview_tests.moc"
