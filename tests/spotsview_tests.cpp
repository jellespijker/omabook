// Where a paper copy stands, in the window (#396): a book's details say the
// path of each copy's spot, and a copy's dialog offers the spots there are,
// adds a new one inside the one chosen, and takes a copy out of its spot.
// Laid out at every size, in German and right to left (the layout survey).

#include <QQuickItem>
#include <QQuickStyle>
#include <QtTest>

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

// The spots the dialog offers, in its order, and the one chosen.
[[nodiscard]] QStringList offered(const Desk &desk) {
    QObject *const box = desk.find("copySpotChoice");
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
