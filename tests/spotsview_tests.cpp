// Where a paper copy stands, in the window (#396): a book's details say the
// path of each copy's spot, and a copy's dialog offers the spots there are,
// adds a new one inside the one chosen, and takes a copy out of its spot. From
// there the spots are renamed, moved and removed (#397), and the shelf's
// search finds what stands in a spot by spot:. Laid out at every size, in
// German and right to left (the layout survey).

#include <QQuickItem>
#include <QQuickStyle>
#include <QtTest>

#include "booklistmodel.h"
#include "desk.h"
#include "papercopies.h"
#include "spots.h"

using namespace Qt::StringLiterals;

namespace {

// A paper book with one copy, selected on the shelf once the window is up.
[[nodiscard]] qint64 entry(Desk &desk, const QString &title) {
    BookMeta meta;
    meta.title = title;
    meta.authors = {u"Ann Writer"_s};
    return desk.backend->library()->addEntry(meta, true).id;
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

// What the book's details call its copies, and where they say each stands.
[[nodiscard]] QStringList names(const Desk &desk) { return texts(desk.item("detailsCopies"), u"copyName"_s); }
[[nodiscard]] QStringList spots(const Desk &desk) { return texts(desk.item("detailsCopies"), u"copySpot"_s); }

// Opens the dialog of the first copy in the details.
[[nodiscard]] bool changeFirst(Desk &desk) {
    QList<QQuickItem *> items{desk.item(u"copyRow-0"_s)};
    while (!items.isEmpty() && items.first() != nullptr) {
        QQuickItem *item = items.takeFirst();
        if (item->objectName() == "copyChange"_L1) {
            QMetaObject::invokeMethod(item, "clicked");
            return desk.waitForPopup();
        }
        items << item->childItems();
    }
    return false;
}

// The paths a choice of spots offers (the copy's dialog's, unless named), in its order, and the one chosen.
[[nodiscard]] QStringList offered(const Desk &desk, const QString &choice = u"copySpotChoice"_s) {
    QObject *const box = desk.find(choice);
    QStringList paths;
    for (int at = 0; at < box->property("count").toInt(); ++at) {
        QString path;
        QMetaObject::invokeMethod(box, "textAt", Q_RETURN_ARG(QString, path), Q_ARG(int, at));
        paths << path;
    }
    return paths;
}
[[nodiscard]] QString chosen(const Desk &desk) { return desk.find("copySpotChoice")->property("currentText").toString(); }
void choose(const Desk &desk, const QString &path) {
    desk.find("copySpotChoice")->setProperty("currentIndex", offered(desk).indexOf(path));
}
// As a person chooses in the spots' own dialog: what goes with the choice follows it.
void pick(const Desk &desk, const QString &choice, const QString &path) {
    QObject *const box = desk.find(choice);
    const int at = static_cast<int>(offered(desk, choice).indexOf(path));
    box->setProperty("currentIndex", at);
    QMetaObject::invokeMethod(box, "activated", Q_ARG(int, at));
}
[[nodiscard]] QString text(const Desk &desk, const QString &name) { return desk.find(name)->property("text").toString(); }

void type(const Desk &desk, const QString &field, const QString &text) { desk.find(field)->setProperty("text", text); }
void press(const Desk &desk, const QString &button) { QMetaObject::invokeMethod(desk.find(button), "clicked"); }

// Where the library says a book's first copy stands.
[[nodiscard]] QString kept(Desk &desk, qint64 book) {
    const Library &library = *desk.backend->library();
    return SpotTree(library).pathText(PaperCopies::of(library, book).value(0).details.spot);
}

} // namespace

class SpotsViewTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    // A copy is put in a spot from its dialog: one there is, or one added
    // there inside the one chosen. The details then say where it stands, and
    // call it by its spot; "In no spot" takes it out again.
    void aCopysDialogPutsItInASpot() {
        Desk desk("en", QByteArray(), false);
        const qint64 book = entry(desk, u"Physics"_s);
        QVERIFY(Spots::add(*desk.backend->library(), u"Study > Left cabinet"_s));
        QVERIFY(Spots::add(*desk.backend->library(), u"Attic"_s));
        desk.backend->reload();
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.quicken();
        QVERIFY(select(desk, book));
        QTRY_COMPARE(names(desk), QStringList{u"Copy 1"_s});
        QVERIFY(spots(desk).isEmpty());

        QVERIFY(changeFirst(desk));
        QCOMPARE(offered(desk), (QStringList{u"In no spot"_s, u"Attic"_s, u"Study"_s, u"Study › Left cabinet"_s}));
        QCOMPARE(chosen(desk), u"In no spot"_s);
        // A new spot inside the one chosen is added at once, offered and chosen; the copy is written on Save.
        choose(desk, u"Study › Left cabinet"_s);
        QCOMPARE(desk.find("copyNewSpot")->property("placeholderText").toString(), u"New spot in Study › Left cabinet"_s);
        type(desk, u"copyNewSpot"_s, u"Shelf 2"_s);
        press(desk, u"copyAddSpot"_s);
        QTRY_COMPARE(chosen(desk), u"Study › Left cabinet › Shelf 2"_s);
        QCOMPARE(desk.find("copyNewSpot")->property("text").toString(), QString());
        QCOMPARE(offered(desk).size(), 5);
        QCOMPARE(kept(desk, book), QString());
        // One there is already is refused, said in the dialog.
        type(desk, u"copyNewSpot"_s, u"shelf 2"_s);
        choose(desk, u"Study › Left cabinet"_s);
        press(desk, u"copyAddSpot"_s);
        QTRY_VERIFY(desk.shows("copyProblem"));
        QCOMPARE(desk.find("copyProblem")->property("text").toString(), u"There is a spot Study › Left cabinet › Shelf 2 already."_s);
        choose(desk, u"Study › Left cabinet › Shelf 2"_s);
        press(desk, u"copySave"_s);
        QTRY_VERIFY(desk.popups().isEmpty());
        QTRY_COMPARE(spots(desk), QStringList{u"Study › Left cabinet › Shelf 2"_s});
        QCOMPARE(names(desk), QStringList{u"Shelf 2"_s});
        QCOMPARE(kept(desk, book), u"Study › Left cabinet › Shelf 2"_s);

        // Opened again, it offers the spot the copy stands in; "In no spot" takes it out.
        QVERIFY(changeFirst(desk));
        QCOMPARE(chosen(desk), u"Study › Left cabinet › Shelf 2"_s);
        choose(desk, u"In no spot"_s);
        press(desk, u"copySave"_s);
        QTRY_VERIFY(desk.popups().isEmpty());
        QTRY_COMPARE(names(desk), QStringList{u"Copy 1"_s});
        QVERIFY(spots(desk).isEmpty());
        QCOMPARE(kept(desk, book), QString());
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // From a copy's dialog the spots are renamed, moved with all in them, and
    // removed, what stood in one going to the spot above; the copy's spot
    // follows, the dialog offers the spots as they are now, and the shelf's
    // search finds what stands in a spot or under it.
    void theSpotsArePutRightFromACopysDialog() {
        Desk desk("en", QByteArray(), false);
        const qint64 book = entry(desk, u"Physics"_s);
        const qint64 loose = entry(desk, u"Optics"_s);
        Library &library = *desk.backend->library();
        const auto shelf = Spots::add(library, u"Study > Left cabinet > Shelf 2"_s);
        QVERIFY(shelf && Spots::add(library, u"Attic"_s));
        QVERIFY(PaperCopies::change(library, PaperCopies::of(library, book).value(0).id, {.spot = shelf->id}));
        desk.backend->reload();
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.quicken();
        QVERIFY(select(desk, book));
        QTRY_COMPARE(spots(desk), QStringList{u"Study › Left cabinet › Shelf 2"_s});

        QVERIFY(changeFirst(desk));
        press(desk, u"copyChangeSpots"_s);
        QTRY_VERIFY(desk.find("spotsManager")->property("opened").toBool());
        // It opens on the spot the copy's dialog has chosen.
        QCOMPARE(desk.find("spotsChoice")->property("currentText").toString(), u"Study › Left cabinet › Shelf 2"_s);
        pick(desk, u"spotsChoice"_s, u"Study › Left cabinet"_s);
        QCOMPARE(text(desk, u"spotsName"_s), u"Left cabinet"_s);
        type(desk, u"spotsName"_s, u"Glass cabinet"_s);
        press(desk, u"spotsRename"_s);
        QTRY_COMPARE(text(desk, u"spotsSaid"_s), u"Renamed: Study › Glass cabinet."_s);
        // Not into itself nor into what is inside it: those are not offered.
        QCOMPARE(desk.find("spotsChoice")->property("currentText").toString(), u"Study › Glass cabinet"_s);
        QCOMPARE(offered(desk, u"spotsInside"_s), (QStringList{u"At the top"_s, u"Attic"_s, u"Study"_s}));
        QCOMPARE(desk.find("spotsInside")->property("currentText").toString(), u"Study"_s);
        pick(desk, u"spotsInside"_s, u"Attic"_s);
        press(desk, u"spotsMove"_s);
        QTRY_COMPARE(text(desk, u"spotsSaid"_s), u"Moved: Attic › Glass cabinet."_s);
        // A removal is confirmed first, and says where what stands in it goes.
        pick(desk, u"spotsChoice"_s, u"Study"_s);
        press(desk, u"spotsRemove"_s);
        QTRY_VERIFY(desk.shows("spotsRemoving"));
        QCOMPARE(text(desk, u"spotsRemoving"_s), u"Remove Study? What stands in it goes to no spot, and the spots in it to the top."_s);
        press(desk, u"spotsRemoveConfirm"_s);
        QTRY_COMPARE(text(desk, u"spotsSaid"_s),
                     u"Removed Study. What stood in it is now in no spot, and the spots in it are at the top."_s);
        QCOMPARE(offered(desk, u"spotsChoice"_s),
                 (QStringList{u"Attic"_s, u"Attic › Glass cabinet"_s, u"Attic › Glass cabinet › Shelf 2"_s}));
        press(desk, u"spotsClose"_s);
        QTRY_VERIFY(!desk.find("spotsManager")->property("opened").toBool());

        // The copy's dialog offers the spots as they are now, its own chosen; the details say where it stands.
        QCOMPARE(chosen(desk), u"Attic › Glass cabinet › Shelf 2"_s);
        QCOMPARE(offered(desk),
                 (QStringList{u"In no spot"_s, u"Attic"_s, u"Attic › Glass cabinet"_s, u"Attic › Glass cabinet › Shelf 2"_s}));
        press(desk, u"copySave"_s);
        QTRY_VERIFY(desk.popups().isEmpty());
        QTRY_COMPARE(spots(desk), QStringList{u"Attic › Glass cabinet › Shelf 2"_s});
        QCOMPARE(kept(desk, book), u"Attic › Glass cabinet › Shelf 2"_s);

        BookListModel *books = desk.backend->books();
        const auto shown = [books] {
            QStringList titles;
            for (int row = 0; row < books->count(); ++row)
                titles << books->get(row).value("title").toString();
            titles.sort();
            return titles;
        };
        books->setQuery(u"spot:Attic"_s);
        QTRY_COMPARE(shown(), QStringList{u"Physics"_s});
        books->setQuery(u"spot:\"Glass cabinet\""_s);
        QTRY_COMPARE(shown(), QStringList{u"Physics"_s});
        books->setQuery(u"-spot:Attic"_s);
        QTRY_COMPARE(shown(), QStringList{u"Optics"_s});
        QVERIFY(loose > 0);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // The dialog with a long path chosen and typed, and the details saying
    // it, at every size, in German and right to left: nothing cut off,
    // nothing over anything else.
    void atEverySizeInGermanAndRightToLeft() {
        QStringList found;
        for (const QByteArray &language : {QByteArray("de"), QByteArray("ar")}) {
            Desk desk(language, language == "ar" ? lightTheme : QByteArray(), false);
            const qint64 book = entry(desk, u"Physics for Scientists and Engineers with Modern Physics"_s);
            QVERIFY(Spots::add(*desk.backend->library(), u"The big study upstairs > The left glass cabinet by the window > Second row"_s));
            desk.backend->reload();
            QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
            desk.quicken();
            if (desk.window->minimumWidth() > 420 || desk.window->minimumHeight() > 360)
                desk.window->setMinimumSize(QSize(420, 360));
            QVERIFY(select(desk, book));
            QTRY_VERIFY(desk.shows("detailsCopies"));
            QVERIFY(changeFirst(desk));
            choose(desk, u"The big study upstairs › The left glass cabinet by the window › Second row"_s);
            type(desk, u"copyNewSpot"_s, u"A box of grandfather's letters and postcards"_s);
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
                    u"spots-%1-%2-%3x%4"_s.arg(QString::fromLatin1(language), state).arg(desk.window->width()).arg(desk.window->height()));
            };
            for (const QSize &size : dialogSizes()) {
                QVERIFY(desk.resize(size));
                look(u"dialog"_s);
            }
            // And the spots' own dialog over it, on that long path.
            press(desk, u"copyChangeSpots"_s);
            QTRY_VERIFY(desk.find("spotsManager")->property("opened").toBool());
            press(desk, u"spotsRemove"_s);
            for (const QSize &size : dialogSizes()) {
                QVERIFY(desk.resize(size));
                look(u"spots"_s);
            }
            press(desk, u"spotsClose"_s);
            press(desk, u"spotsClose"_s);
            QTRY_VERIFY(!desk.find("spotsManager")->property("opened").toBool());
            type(desk, u"copyNewSpot"_s, QString());
            press(desk, u"copySave"_s);
            QTRY_VERIFY(desk.popups().isEmpty());
            QTRY_COMPARE(spots(desk).size(), 1);
            for (const QSize &size : sizes()) {
                QVERIFY(desk.resize(size));
                look(u"details"_s);
            }
            QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
        }
        QVERIFY2(found.isEmpty(), qPrintable(found.mid(0, 30).join(u'\n')));
    }
};

QTEST_MAIN(SpotsViewTests)
#include "spotsview_tests.moc"
