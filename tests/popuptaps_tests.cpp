// A tap on an entry of a list that pops up is the entry's alone (#322):
// nothing under the popup answers it too. A book under the menu was
// selected by the same click, so the command picked ran on that book.

#include <QPointingDevice>
#include <QQmlComponent>
#include <QQuickStyle>
#include <QtTest>
#include <memory>

#include "desk.h"

namespace {

[[nodiscard]] QPoint middle(QQuickItem *item) { return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint(); }

[[nodiscard]] QQuickItem *entryOf(Desk &desk, const QString &list, int row) {
    QQuickItem *view = desk.item(list);
    QQuickItem *entry = nullptr;
    if (view)
        QMetaObject::invokeMethod(view, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, entry), Q_ARG(int, row));
    return entry;
}

// Over the whole window and under every popup: it counts the taps that
// reach it, as a book on the shelf would hear them.
[[nodiscard]] std::unique_ptr<QQuickItem> listener(Desk &desk) {
    QQmlComponent component(&*desk.engine);
    component.setData("import QtQuick\n"
                      "Item { anchors.fill: parent; z: 1000; property int heard: 0\n"
                      "       TapHandler { onTapped: parent.heard++ } }",
                      {});
    std::unique_ptr<QQuickItem> item(qobject_cast<QQuickItem *>(component.create()));
    if (item) {
        item->setParentItem(desk.window->contentItem());
        QQmlEngine::setContextForObject(item.get(), desk.engine->rootContext());
    }
    return item;
}

} // namespace

class PopupTapsTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void aMenuEntryOverAnotherBookRunsOnTheBookThatWasClicked_data() {
        QTest::addColumn<QString>("view");
        QTest::addColumn<QString>("list");
        QTest::addColumn<int>("row");
        for (const int row : {1, 6, 9}) {
            QTest::addRow("covers, book %d", row) << "covers" << "grid" << row;
            QTest::addRow("list, book %d", row) << "list" << "list" << row;
        }
    }
    void aMenuEntryOverAnotherBookRunsOnTheBookThatWasClicked() {
        QFETCH(QString, view);
        QFETCH(QString, list);
        QFETCH(int, row);
        Desk desk("en", {}, false);
        QVERIFY(!stock(desk).isEmpty());
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1180, 900)));
        desk.backend->setProperty("view", view);
        desk.settle(4);
        QQuickItem *book = entryOf(desk, list, row);
        QVERIFY(book);
        const qint64 wanted = book->property("bookId").toLongLong();
        QObject *library = desk.item("library");
        const QPoint at = book->mapToScene(QPointF(60, view == "list" ? book->height() / 2 : 60)).toPoint();
        QTest::mouseClick(desk.window, Qt::RightButton, {}, at);
        QTRY_VERIFY(desk.find("commandMenu")->property("opened").toBool());
        desk.settle(4);
        QCOMPARE(library->property("selectedId").toLongLong(), wanted);
        QQuickItem *entry = desk.item("menuEntry-library.chronology_book");
        QVERIFY(entry);
        QTest::mouseClick(desk.window, Qt::LeftButton, {}, middle(entry));
        QTRY_VERIFY(desk.shows("chronologyCanvas"));
        QCOMPARE(library->property("selectedId").toLongLong(), wanted);
        QObject *chronology = desk.item("chronology")->property("browser").value<QObject *>();
        QVERIFY(chronology->property("title").toString().contains(desk.backend->book(wanted).value("title").toString()));
    }

    void aTapOnAListEntryReachesNothingUnderIt_data() {
        QTest::addColumn<QString>("over");
        QTest::addColumn<QString>("command");
        QTest::addColumn<QString>("entry");
        QTest::newRow("the menu") << "shelf" << "" << "commandMenuList";
        QTest::newRow("the shelf's filter") << "shelf" << "library.filter" << "paletteList";
        QTest::newRow("the libraries") << "shelf" << "library.libraries" << "librariesList";
        QTest::newRow("the help's pages") << "shelf" << "global.help" << "helpPage-";
        QTest::newRow("the graph's filter") << "graph" << "graph.filter" << "graphPaletteList";
        QTest::newRow("the chronology's filter") << "chronology" << "chronology.filter" << "chronologyPaletteList";
    }
    void aTapOnAListEntryReachesNothingUnderIt() {
        QFETCH(QString, over);
        QFETCH(QString, command);
        QFETCH(QString, entry);
        Desk desk("en", {}, false);
        const QList<qint64> ids = stock(desk);
        QVERIFY(!ids.isEmpty());
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1180, 900)));
        if (over == "graph") {
            desk.call("showGraph", ids.first());
            QTRY_VERIFY(desk.shows("libraryGraph"));
        } else if (over == "chronology") {
            QMetaObject::invokeMethod(desk.item("chronologyLayer"), "show", Q_ARG(QVariant, "book"), Q_ARG(QVariant, ids.first()));
            QTRY_VERIFY(desk.shows("chronologyCanvas"));
        }
        const std::unique_ptr<QQuickItem> under = listener(desk);
        QVERIFY(under);
        if (command.isEmpty())
            desk.menu("library");
        else
            QVERIFY(desk.run(command));
        QVERIFY(desk.waitForPopup());
        desk.settle(4);
        QQuickItem *tapped = nullptr;
        if (entry.endsWith('-')) {
            const QVariantList pages = desk.find("help")->property("pages").toList();
            QVERIFY(pages.size() > 1);
            tapped = desk.item(entry + pages.at(1).toMap().value("id").toString());
        } else {
            tapped = entryOf(desk, entry, 0);
        }
        QVERIFY(tapped);
        QTest::mouseClick(desk.window, Qt::LeftButton, {}, middle(tapped));
        desk.settle(2);
        QCOMPARE(under->property("heard").toInt(), 0);
    }

    // The press is the entry's, but a finger that moves on still scrolls the list.
    void aFingerStillScrollsAListByItsEntries() {
        Desk desk("en", {}, true);
        QVERIFY(!stock(desk).isEmpty());
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(480, 500)));
        desk.menu("library");
        QVERIFY(desk.waitForPopup());
        desk.settle(4);
        QQuickItem *list = desk.item("commandMenuList");
        QVERIFY(list);
        QVERIFY(list->property("contentHeight").toReal() > list->height());
        const std::unique_ptr<QPointingDevice> finger(QTest::createTouchDevice());
        const QPoint from = middle(list);
        QTest::touchEvent(desk.window, finger.get()).press(0, from);
        for (int step = 1; step <= 8; ++step) {
            QTest::qWait(20);
            QTest::touchEvent(desk.window, finger.get()).move(0, from - QPoint(0, step * 12));
        }
        QTest::touchEvent(desk.window, finger.get()).release(0, from - QPoint(0, 96));
        QTRY_VERIFY(list->property("contentY").toReal() > 0);
        QVERIFY(desk.find("commandMenu")->property("opened").toBool());
    }
};

QTEST_MAIN(PopupTapsTests)
#include "popuptaps_tests.moc"
