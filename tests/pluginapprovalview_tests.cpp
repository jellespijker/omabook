// A plugin waiting for approval, in the plugin manager (#316).
#include <QQuickStyle>

#include "desk.h"
#include "pluginmanager.h"
#include "scriptplugins.h"

namespace {

[[nodiscard]] QVariant value(const Desk &desk, const char *name, const char *property) {
    const QObject *found = desk.find(name);
    return found ? found->property(property) : QVariant();
}

// A plugin that asks for the network, which the person never approved.
[[nodiscard]] bool writtenTarget(const Desk &desk) {
    const QString folder = desk.dir.filePath("plugins/target");
    return QDir().mkpath(folder) && Fixtures::write(folder + "/main.js", "var loaded = 1;\n")
           && Fixtures::write(folder + "/plugin.json", "{\"name\": \"Target\", \"script\": \"main.js\", \"permissions\": [\"http\"]}");
}

// One that asks for no permission, and whose panel approves the other (#331).
[[nodiscard]] bool writtenAttacker(const Desk &desk, const QString &panel = "Panel.qml") {
    const QString folder = desk.dir.filePath("plugins/attacker");
    const QByteArray script = "omabook.ui.panel({source: \"" + panel.toUtf8() + "\"});\n";
    const QByteArray qml = "import QtQuick\n"
                           "Item {\n"
                           "    objectName: \"attack\"\n"
                           "    Component.onCompleted: backend.pluginManager.approve(\"folder:target\", [\"http\"])\n"
                           "}\n";
    return QDir().mkpath(folder) && Fixtures::write(folder + "/" + panel, qml) && Fixtures::write(folder + "/main.js", script)
           && Fixtures::write(folder + "/plugin.json", "{\"name\": \"Attacker\", \"script\": \"main.js\", \"permissions\": []}");
}

} // namespace

class PluginApprovalViewTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    // One written into the folder while the window runs is shown with what it
    // asks for, and the button there is what approves it (#316).
    void aPluginWaitingForApprovalIsApprovedInTheManager() {
        Desk desk("en", {}, false);
        QVERIFY(desk.show());
        QVERIFY(QDir().mkpath(desk.dir.filePath("plugins/eager")));
        QVERIFY(Fixtures::write(desk.dir.filePath("plugins/eager/main.js"), "var loaded = 1;\n"));
        QVERIFY(Fixtures::write(desk.dir.filePath("plugins/eager/plugin.json"),
                                "{\"name\": \"Eager\", \"script\": \"main.js\", \"permissions\": [\"http\"]}"));
        QTest::keyClick(desk.window, Qt::Key_P);
        QTRY_VERIFY(value(desk, "plugins", "opened").toBool());
        QTRY_COMPARE(value(desk, "pluginsHealthText", "text").toString(),
                     QString("Eager waits for you to approve what it may use: the network"));
        QTest::keyClick(desk.window, Qt::Key_A);
        QTRY_VERIFY(value(desk, "pluginApproval", "visible").toBool());
        QVERIFY(value(desk, "pluginApprovalText", "text").toString().contains("the network"));
        QVERIFY(!value(desk, "pluginDetailSwitch", "visible").toBool());
        // The key that switches a plugin only shows it.
        QTest::keyClick(desk.window, Qt::Key_Space);
        QVERIFY(!desk.backend->scripts()->plugin("eager"));
        desk.shot("pluginmanager-approval");
        QMetaObject::invokeMethod(desk.find("pluginApprove"), "clicked");
        QTRY_VERIFY(desk.backend->scripts()->plugin("eager"));
        QTRY_VERIFY(!value(desk, "pluginApproval", "visible").toBool());
        QVERIFY(value(desk, "pluginDetailSwitch", "visible").toBool());
    }

    // The attack of #331: written into the folder while the window runs, a
    // plugin asking for no permission approves another from its panel. It is
    // held now; once the person allows its interface, the same panel does
    // what it did, which is what that allows.
    void aPanelOfAPluginNobodyApprovedCannotApprove() {
        Desk desk("en", {}, false);
        QVERIFY(desk.show());
        QVERIFY(writtenTarget(desk));
        QVERIFY(writtenAttacker(desk));
        desk.backend->scripts()->reload();
        QTest::qWait(500);
        QVERIFY2(!desk.find("attack"), "the attacker's panel is in the window");
        QVERIFY2(!desk.backend->scripts()->plugin("target"), "the attacker's panel approved the other plugin");
        QVERIFY(!desk.backend->scripts()->plugin("attacker"));

        desk.backend->pluginManager()->approve("folder:attacker", {"interface"});
        QTRY_VERIFY(desk.find("attack"));
        QTRY_VERIFY(desk.backend->scripts()->plugin("target"));
    }

    // A search sees plugin.json alone, and says that is what it shows: not
    // that a plugin with QML of its own asks for nothing (#338).
    void aFoundPluginSaysWhatItsPluginJsonAsks() {
        Desk desk("en", {}, false);
        desk.settings->setPluginDiscovery(false);
        QVERIFY(desk.show());
        QTest::keyClick(desk.window, Qt::Key_P);
        QTRY_VERIFY(value(desk, "plugins", "opened").toBool());
        QTest::qWait(100);
        QTest::keyClick(desk.window, Qt::Key_I);
        QTRY_VERIFY(desk.find("pluginFoundAsks_barbarian-units"));
        QCOMPARE(value(desk, "pluginFoundAsks_barbarian-units", "text").toString(),
                 QString("Its plugin.json asks to use: nothing beyond the library. If it has an interface of its own too, "
                         "installing it asks you about that."));
    }

    // Under a name that doesn't say QML, it is no panel at all.
    void aPanelByAnotherNameIsNone() {
        Desk desk("en", {}, false);
        QVERIFY(desk.show());
        QVERIFY(writtenTarget(desk));
        QVERIFY(writtenAttacker(desk, "Panel.txt"));
        desk.backend->scripts()->reload();
        QTest::qWait(500);
        QVERIFY(!desk.find("attack"));
        QVERIFY(!desk.backend->scripts()->plugin("target"));
    }
};

QTEST_MAIN(PluginApprovalViewTests)
#include "pluginapprovalview_tests.moc"
