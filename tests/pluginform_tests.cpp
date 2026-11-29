// A plugin's form in the window (PluginForm.qml, #320): where a radio button
// stands, how the keyboard gets through the form and sends it, what is told
// of a tick and to a screen reader, the groups of ticks, and what was filled
// in being there again after Escape.

#include <QQuickStyle>
#include <QtTest>

#include "desk.h"
#include "fixtures.h"

namespace {

// A plugin whose launcher puts the form, and says what it was answered.
const char *const plugin = R"js(
omabook.ui.launcher({id: "new", title: "Start", author: "Teller", open: function () {
    return omabook.ui.form({title: "Start", accept: "Go", fields: [
        {id: "wish", type: "textarea", label: "What should it be?", help: "Anything."},
        {id: "where", type: "choice", label: "Where?", choices: [
            {value: "new", label: "A world of its own", help: "A new world."},
            {value: "world", label: "In the world of another", help: "Shared with it."}]},
        {id: "skills", type: "multi", label: "With", choices: [
            {value: "wry", label: "Wry", help: "Dry wit.", group: "Style"},
            {value: "heist", label: "Heist", help: "A plan.", group: "Erzählperspektive"},
            {value: "lush", label: "Lush", help: "Rich words.", group: "Style"}]},
        {id: "words", type: "number", label: "Words", min: 1, max: 90, value: 12}]})
        .then(function (values) {
            omabook.say(values ? "Sent " + values.wish + " " + values.skills.join("+") : "Left.");
            return null;
        });
}});
)js";

} // namespace

class PluginFormTests : public QObject {
    Q_OBJECT

    static bool start(Desk &desk) {
        QDir(desk.dir.path()).mkpath("plugins/teller");
        if (!Fixtures::write(desk.dir.filePath("plugins/teller/main.js"), plugin)
            || !Fixtures::write(desk.dir.filePath("plugins/teller/plugin.json"), R"({"name": "Teller", "script": "main.js"})"))
            return false;
        if (!desk.show() || !desk.resize({900, 700}))
            return false;
        desk.quicken();
        return QTest::qWaitFor([&] { return desk.backend->books()->count() == 1; });
    }
    static bool open(Desk &desk) {
        QMetaObject::invokeMethod(desk.find("library"), "select", Q_ARG(QVariant, desk.backend->books()->idAt(0)));
        QTest::keyClick(desk.window, Qt::Key_Space);
        return desk.waitForPopup() && focused(desk, "pluginFormText_wish");
    }
    static bool focused(const Desk &desk, const QString &name) {
        return QTest::qWaitFor([&] { return desk.item(name) && desk.item(name)->hasActiveFocus(); }, 2000);
    }
    static QString text(const Desk &desk, const QString &name) {
        QObject *found = desk.find(name);
        return found ? found->property("text").toString() : QString();
    }
    static bool closed(const Desk &desk) {
        return QTest::qWaitFor([&] { return !desk.find("pluginForm")->property("visible").toBool(); }, 2000);
    }
    static bool says(const Desk &desk, const QString &said) {
        return QTest::qWaitFor([&] { return text(desk, "toastText") == said; }, 2000);
    }
    static void type(Desk &desk, const QByteArray &words) {
        for (const char letter : words)
            QTest::keyClick(desk.window, letter);
    }
    static QRectF onScreen(const QQuickItem *item) { return item->mapRectToScene({0, 0, item->width(), item->height()}); }

private slots:

    void aRadioButtonStandsBesideItsWords() {
        Desk desk("en", {}, false);
        QVERIFY(start(desk));
        for (const QSize &size : {QSize(900, 700), QSize(420, 700)}) {
            QVERIFY(desk.resize(size));
            QVERIFY(open(desk));
            QQuickItem *radio = desk.item("pluginFormChoice_where_world");
            QVERIFY(radio);
            auto *circle = radio->property("indicator").value<QQuickItem *>();
            QVERIFY(circle);
            // At the start of the row, before where the words begin.
            QVERIFY2(onScreen(circle).right() < onScreen(radio).left() + 48, qPrintable(QString::number(circle->x())));
            QCOMPARE(radio->property("text").toString(), QString("In the world of another"));
            QTest::keyClick(desk.window, Qt::Key_Escape);
            QVERIFY(closed(desk));
        }
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void theKeyboardGoesThroughTheFormAndSendsIt() {
        Desk desk("en", {}, false);
        QVERIFY(start(desk));
        QVERIFY(open(desk));
        type(desk, "ab");
        // Tab leaves the text area rather than typing into it, and comes back.
        QTest::keyClick(desk.window, Qt::Key_Tab);
        QVERIFY(focused(desk, "pluginFormChoice_where_new"));
        QTest::keyClick(desk.window, Qt::Key_Backtab, Qt::ShiftModifier);
        QVERIFY(focused(desk, "pluginFormText_wish"));
        QCOMPARE(text(desk, "pluginFormText_wish"), QString("ab"));
        // On from the last field to both buttons.
        for (int step = 0; step < 20 && !desk.item("pluginFormCancel")->hasActiveFocus(); ++step)
            QTest::keyClick(desk.window, Qt::Key_Tab);
        QVERIFY(focused(desk, "pluginFormCancel"));
        QTest::keyClick(desk.window, Qt::Key_Tab);
        QVERIFY(focused(desk, "pluginFormDone"));
        desk.item("pluginFormText_wish")->forceActiveFocus();
        QTest::keyClick(desk.window, Qt::Key_Return, Qt::ControlModifier);
        QVERIFY(closed(desk));
        QVERIFY2(says(desk, "Sent ab "), qPrintable(text(desk, "toastText")));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void arrowsMoveAmongTheRadiosWhichAreOneTabStop() {
        Desk desk("en", {}, false);
        QVERIFY(start(desk));
        QVERIFY(open(desk));
        QTest::keyClick(desk.window, Qt::Key_Tab);
        QVERIFY(focused(desk, "pluginFormChoice_where_new"));
        QTest::keyClick(desk.window, Qt::Key_Down);
        QVERIFY(focused(desk, "pluginFormChoice_where_world"));
        QVERIFY(desk.item("pluginFormChoice_where_world")->property("checked").toBool());
        // One stop: Tab goes past the others, and comes back to the one chosen.
        QTest::keyClick(desk.window, Qt::Key_Tab);
        QVERIFY(focused(desk, "pluginFormTick_skills_wry"));
        QTest::keyClick(desk.window, Qt::Key_Backtab, Qt::ShiftModifier);
        QVERIFY(focused(desk, "pluginFormChoice_where_world"));
        QTest::keyClick(desk.window, Qt::Key_Up);
        QVERIFY(focused(desk, "pluginFormChoice_where_new"));
        QVERIFY(desk.item("pluginFormChoice_where_new")->property("checked").toBool());
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // A theme whose accent is too faint for small words: the fields are drawn
    // in the foreground instead.
    void aFaintAccentIsNotWhatAFieldsLabelIsDrawnIn() {
        const QByteArray faint = "mode = \"light\"\naccent = \"#7aa2f7\"\nbackground = \"#fafafa\"\nforeground = \"#202020\"\n";
        Desk desk("en", faint, false);
        QVERIFY(start(desk));
        QVERIFY(open(desk));
        QCOMPARE(desk.find("pluginForm")->property("fieldAccent").value<QColor>(), QColor("#202020"));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void ticksStandInGroupsAndSayWhatTheyAreAbout() {
        Desk desk("en", {}, false);
        QVERIFY(start(desk));
        QVERIFY(open(desk));
        QQuickItem *wry = desk.item("pluginFormTick_skills_wry");
        QQuickItem *lush = desk.item("pluginFormTick_skills_lush");
        QQuickItem *heist = desk.item("pluginFormTick_skills_heist");
        QVERIFY(wry && lush && heist);
        // The two of one group share a row, above the other group's.
        QCOMPARE(onScreen(lush).top(), onScreen(wry).top());
        QVERIFY(onScreen(heist).top() >= onScreen(wry).bottom());
        // A long group name stays on one line, and the boxes line up after it.
        QCOMPARE(onScreen(heist).left(), onScreen(wry).left());
        // What a tick is about is told with the keyboard on it.
        QVERIFY(!heist->property("telling").toBool());
        heist->forceActiveFocus(Qt::TabFocusReason);
        QTRY_VERIFY(desk.find("pluginFormTold_skills_heist")->property("opened").toBool());
        // And after a long press, which ticks nothing.
        const QPoint at = lush->mapToScene({10, lush->height() / 2}).toPoint();
        QTest::mousePress(desk.window, Qt::LeftButton, {}, at);
        QTRY_VERIFY(lush->property("held").toBool());
        QTest::mouseRelease(desk.window, Qt::LeftButton, {}, at);
        QTRY_VERIFY(desk.find("pluginFormTold_skills_lush")->property("opened").toBool());
        QVERIFY(!lush->property("checked").toBool());
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void whatWasFilledInIsThereAfterEscapeAndNotAfterCancel() {
        Desk desk("en", {}, false);
        QVERIFY(start(desk));
        QVERIFY(open(desk));
        type(desk, "ship");
        QTest::keyClick(desk.window, Qt::Key_Escape);
        QVERIFY(closed(desk));
        QVERIFY(says(desk, "Left."));
        QVERIFY(open(desk));
        QTRY_COMPARE(text(desk, "pluginFormText_wish"), QString("ship"));
        QVERIFY(QMetaObject::invokeMethod(desk.find("pluginFormCancel"), "clicked"));
        QVERIFY(closed(desk));
        QVERIFY(open(desk));
        QTRY_COMPARE(text(desk, "pluginFormText_wish"), QString());
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }
};

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle("Material");
    PluginFormTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "pluginform_tests.moc"
