// A plugin waiting for approval, in the plugin manager (#316).
#include <QQuickStyle>

#include "desk.h"
#include "scriptplugins.h"

namespace {

[[nodiscard]] QVariant value(const Desk &desk, const char *name, const char *property) {
    const QObject *found = desk.find(name);
    return found ? found->property(property) : QVariant();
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
};

QTEST_MAIN(PluginApprovalViewTests)
#include "pluginapprovalview_tests.moc"
