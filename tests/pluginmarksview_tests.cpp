// The words plugins mark, on the page (#313), the whole window on a made-up
// book: a dotted line under them that never moves the text, and what is said
// of them on a card, for the pointer, a finger and the keys, beside what the
// graph knows of the same words; hidden by the reader's choice, gone with a
// plugin switched off.
//
// OMABOOK_SHOTS=<folder> saves a picture of each, to look at by eye.

#include <QJSValue>
#include <QPointingDevice>
#include <QQuickStyle>
#include <QQuickTextDocument>
#include <QStyleHints>
#include <QTextDocument>
#include <QtTest>

#include "desk.h"
#include "scriptplugins.h"

namespace {

const QString story = "Mira climbed the tower, which was a hundred feet high and 1,000 miles from anywhere. She counted the "
                      "steps twice, as she always did, and wrote the number in a book that nobody read.";

const QByteArray script = R"js(
function mark(book) {
    return omabook.marks.set(book, 0, [{text: "a hundred feet", tooltip: "about <b>30</b> metres"},
                                       {text: "Mira", tooltip: "a name", after: "climbed"}]);
}
)js";

// The window, the book open in it, and its marks set by a running plugin.
struct Bench {
    Desk desk;
    qint64 book = 0;

    explicit Bench(bool touch = false, const QString &layout = "scroll") : desk("en", {}, touch) {
        const QString plugin = desk.dir.filePath("plugins/units");
        QVERIFY(QDir().mkpath(plugin));
        QVERIFY(Fixtures::write(plugin + "/plugin.json", R"({"name": "Barbarian units", "script": "main.js"})"));
        QVERIFY(Fixtures::write(plugin + "/main.js", script));
        desk.backend->scripts()->reload();
        const QString file = desk.dir.filePath("tower.epub");
        QVERIFY(Fixtures::chapteredEpub(file, "The Tower", {{"One", "<p>" + story + "</p>"}}));
        book = desk.backend->library()->add(file).id;
        QVERIFY(book > 0);
        desk.backend->reload();
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        QVERIFY(desk.resize(QSize(1180, 780)));
        desk.settings->setOption("layout", layout);
        desk.settings->setMarks("always");
        desk.reader->openBook(book);
        QTRY_VERIFY(desk.reader->isOpen());
        QTRY_VERIFY(text() && document() && document()->toPlainText().contains("tower"));
        desk.settle();
    }

    [[nodiscard]] QVariant mark() { return desk.backend->scripts()->call("units", "mark", {book}); }
    [[nodiscard]] QQuickItem *text() const { return desk.item("flowText") ? desk.item("flowText") : onScreen("spreadText"); }
    [[nodiscard]] QTextDocument *document() const {
        auto *quick = text()->property("textDocument").value<QQuickTextDocument *>();
        return quick ? quick->textDocument() : nullptr;
    }
    // A point of the window in the middle of a word of the page.
    [[nodiscard]] QPoint at(const QString &words, int offset = 1) const {
        const int position = static_cast<int>(document()->toPlainText().indexOf(words)) + offset;
        QRectF rect;
        QMetaObject::invokeMethod(text(), "positionToRectangle", Q_RETURN_ARG(QRectF, rect), Q_ARG(int, position));
        return text()->mapToScene(QPointF(rect.x() + 2, rect.center().y())).toPoint();
    }
    // The visible items of a name, wherever they are.
    [[nodiscard]] QList<QQuickItem *> all(const QString &name) const {
        QList<QQuickItem *> found, items{desk.window->contentItem()};
        while (!items.isEmpty()) {
            QQuickItem *item = items.takeFirst();
            if (item->objectName() == name && item->isVisible())
                found << item;
            items << item->childItems();
        }
        return found;
    }
    [[nodiscard]] QQuickItem *onScreen(const QString &name) const { return all(name).value(0); }
    [[nodiscard]] QStringList said(const QString &name = "pluginNoteText") const {
        QStringList words;
        for (QQuickItem *item : all(name))
            words << item->property("text").toString();
        return words;
    }
    [[nodiscard]] bool menuShown() const { return desk.find("readingMenu")->property("shown").toBool(); }
    [[nodiscard]] QString mode() const { return desk.find("readingMenu")->property("mode").toString(); }
    void key(int key, Qt::KeyboardModifiers modifiers = {}) const { QTest::keyClick(desk.window, static_cast<Qt::Key>(key), modifiers); }
    void tap(QPointingDevice *finger, QPoint point) const {
        QTest::touchEvent(desk.window, finger).press(0, point, desk.window);
        QTest::touchEvent(desk.window, finger).release(0, point, desk.window);
    }
};

} // namespace

class PluginMarksViewTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    // Marked while the book is open: lined at once, the text where it was.
    void marksShowWithoutMovingTheText() {
        Bench bench;
        QVERIFY(bench.all("pluginMarkLine").isEmpty());
        const double height = bench.text()->property("contentHeight").toDouble();
        const QPoint word = bench.at("nobody");
        QCOMPARE(bench.mark().toInt(), 2);
        QTRY_VERIFY(bench.all("pluginMarkLine").size() >= 2);
        bench.desk.settle();
        QCOMPARE(bench.text()->property("contentHeight").toDouble(), height);
        QCOMPARE(bench.at("nobody"), word);
        // The line is under the words.
        const QQuickItem *line = bench.all("pluginMarkLine").first();
        QVERIFY(line->width() > 4);
        bench.desk.shot("plugin-marks");
        QVERIFY2(bench.desk.warnings.isEmpty(), qPrintable(bench.desk.warnings.join('\n')));
    }

    // The pointer on the words: a card with the text, as plain text, and whose it is.
    void pointingAtThemShowsACard() {
        Bench bench;
        QCOMPARE(bench.mark().toInt(), 2);
        QTRY_VERIFY(!bench.all("pluginMarkLine").isEmpty());
        QTest::mouseMove(bench.desk.window, bench.at("hundred"));
        QTRY_VERIFY(bench.menuShown());
        QCOMPARE(bench.mode(), QString("card"));
        QTRY_COMPARE(bench.said(), QStringList{"about <b>30</b> metres"});
        QCOMPARE(bench.said("pluginNoteFrom"), QStringList{"Barbarian units"});
        // Nothing of the graph to do with it.
        QVERIFY(!bench.onScreen("readingAction_graph"));
        bench.desk.shot("plugin-mark-card");
        // Away from them, the card goes.
        QTest::mouseMove(bench.desk.window, QPoint(20, bench.desk.window->height() - 40));
        QTRY_VERIFY(!bench.menuShown());
        // A click keeps it.
        QTest::mouseClick(bench.desk.window, Qt::LeftButton, {}, bench.at("hundred"));
        QTRY_VERIFY(bench.menuShown());
        bench.key(Qt::Key_Escape);
        QTRY_VERIFY(!bench.menuShown());
        QVERIFY2(bench.desk.warnings.isEmpty(), qPrintable(bench.desk.warnings.join('\n')));
    }

    // The book closed while the pointer is on marked words, before their card
    // comes: no card comes, of a page that is gone.
    void aBookClosedUnderThePointerHasNoCard() {
        Bench bench;
        QCOMPARE(bench.mark().toInt(), 2);
        QTRY_VERIFY(!bench.all("pluginMarkLine").isEmpty());
        // From elsewhere: a pointer already on the words, from a test before, isn't moved onto them.
        const QPoint away(20, bench.desk.window->height() - 40);
        QTest::mouseMove(bench.desk.window, away);
        QTest::mouseMove(bench.desk.window, bench.at("hundred"));
        QTRY_VERIFY(bench.desk.find("readerView")->property("pointedThing").value<QJSValue>().isObject());
        bench.desk.reader->close();
        QTest::qWait(600);
        QVERIFY(!bench.menuShown());
        QVERIFY2(bench.desk.warnings.isEmpty(), qPrintable(bench.desk.warnings.join('\n')));
        QTest::mouseMove(bench.desk.window, away);
    }

    // Where the graph marks the same words, the card has both.
    void theGraphsMarkAndAPluginsAreBothThere() {
        Bench bench;
        Graph graph = Graph::ofLibrary(*bench.desk.backend->library());
        QVERIFY(graph.upsert({}, "character", "Mira", "A climber of towers.", {}, GraphPlace{bench.book, 0, 0}) > 0);
        bench.desk.reader->marks()->refresh();
        QCOMPARE(bench.mark().toInt(), 2);
        QTRY_VERIFY(!bench.all("pluginMarkLine").isEmpty());
        bench.desk.settle();
        QTRY_VERIFY((QTest::mouseMove(bench.desk.window, bench.at("Mira")), bench.menuShown() && bench.onScreen("readingMenuName")));
        QCOMPARE(bench.onScreen("readingMenuName")->property("text").toString(), QString("Mira"));
        QTRY_COMPARE(bench.said(), QStringList{"a name"});
        QVERIFY(bench.onScreen("readingAction_graph"));
        bench.desk.shot("plugin-mark-over-graph");
        QVERIFY2(bench.desk.warnings.isEmpty(), qPrintable(bench.desk.warnings.join('\n')));
    }

    // The keys: V selects the first word, Enter shows its menu, with what is said of it.
    void theKeysReachThem() {
        Bench bench;
        QCOMPARE(bench.mark().toInt(), 2);
        QTRY_VERIFY(!bench.all("pluginMarkLine").isEmpty());
        bench.key(Qt::Key_V);
        bench.key(Qt::Key_Return);
        QTRY_VERIFY(bench.menuShown());
        QCOMPARE(bench.mode(), QString("menu"));
        QTRY_COMPARE(bench.said(), QStringList{"a name"});
        // A word that isn't marked has no text of a plugin's.
        bench.key(Qt::Key_Escape);
        QTRY_VERIFY(!bench.menuShown());
        bench.key(Qt::Key_V);
        bench.key(Qt::Key_L);
        bench.key(Qt::Key_Return);
        QTRY_VERIFY(bench.menuShown());
        QTRY_COMPARE(bench.said(), QStringList());
        QVERIFY2(bench.desk.warnings.isEmpty(), qPrintable(bench.desk.warnings.join('\n')));
    }

    // A finger's tap on the words shows the card.
    void aTapShowsThem() {
        Bench bench(true);
        QCOMPARE(bench.mark().toInt(), 2);
        QTRY_VERIFY(!bench.all("pluginMarkLine").isEmpty());
        QPointingDevice *finger = QTest::createTouchDevice();
        bench.tap(finger, bench.at("hundred"));
        QTRY_VERIFY(bench.menuShown());
        QTRY_COMPARE(bench.said(), QStringList{"about <b>30</b> metres"});
        QVERIFY2(bench.desk.warnings.isEmpty(), qPrintable(bench.desk.warnings.join('\n')));
    }

    // Shift+U hides them, the choice kept, and shows them again; a plugin
    // switched off marks nothing, and its marks are there when it is on again.
    void theyAreHiddenAndGoWithTheirPlugin() {
        Bench bench;
        QCOMPARE(bench.mark().toInt(), 2);
        QTRY_VERIFY(!bench.all("pluginMarkLine").isEmpty());
        bench.key(Qt::Key_U, Qt::ShiftModifier);
        QTRY_VERIFY(bench.all("pluginMarkLine").isEmpty());
        QVERIFY(!Settings(bench.desk.dir.filePath("config.json")).pluginMarks());
        QTest::mouseClick(bench.desk.window, Qt::LeftButton, {}, bench.at("hundred"));
        bench.desk.settle();
        QVERIFY(!bench.menuShown());
        bench.key(Qt::Key_U, Qt::ShiftModifier);
        QTRY_VERIFY(!bench.all("pluginMarkLine").isEmpty());

        bench.desk.settings->setPluginEnabled("folder:units", false);
        bench.desk.backend->scripts()->reload();
        QTRY_VERIFY(bench.all("pluginMarkLine").isEmpty());
        bench.desk.settings->setPluginEnabled("folder:units", true);
        bench.desk.backend->scripts()->reload();
        QTRY_VERIFY(!bench.all("pluginMarkLine").isEmpty());
        QVERIFY2(bench.desk.warnings.isEmpty(), qPrintable(bench.desk.warnings.join('\n')));
    }

    // Pages side by side have them too.
    void pagesThatTurnHaveThem() {
        Bench bench(false, "pages");
        QCOMPARE(bench.mark().toInt(), 2);
        QTRY_VERIFY(!bench.all("pluginMarkLine").isEmpty());
        QTest::mouseMove(bench.desk.window, bench.at("hundred"));
        QTRY_COMPARE(bench.said(), QStringList{"about <b>30</b> metres"});
        QVERIFY2(bench.desk.warnings.isEmpty(), qPrintable(bench.desk.warnings.join('\n')));
    }
};

QTEST_MAIN(PluginMarksViewTests)
#include "pluginmarksview_tests.moc"
