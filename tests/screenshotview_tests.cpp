// Pictures of the window's views without a desktop (#205):
// `omabook --screenshot <file> --screenshot-view <view>` brings a view up
// first, a plugin's too, and says so when there is no such view.

#include <QImage>
#include <QProcess>
#include <QQuickStyle>
#include <QTemporaryDir>
#include <QtTest>

#include "desk.h"
#include "fixtures.h"
#include "library.h"
#include "screenshotview.h"
#include "scriptplugins.h"

namespace {

const QByteArray manifest = R"({"name": "Notebooks", "version": "1.0", "script": "main.js"})";
const QByteArray script = R"js(omabook.ui.view({id: "notebooks", title: "Notebooks", source: "View.qml"});)js";
const QByteArray view = R"(import QtQuick
Rectangle { objectName: "notebookView"; property bool beside: false; property var args: ({}); color: "#ff00ff" }
)";

bool writePlugin(const QString &folder) {
    return QDir().mkpath(folder) && Fixtures::write(folder + "/plugin.json", manifest) && Fixtures::write(folder + "/main.js", script)
           && Fixtures::write(folder + "/View.qml", view);
}

struct Run {
    int code = -1;
    QString said;
};

// Runs this build's omabook, offscreen, in a home of its own.
Run run(const QString &home, const QStringList &arguments) {
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert("QT_QPA_PLATFORM", "offscreen");
    environment.insert("HOME", home);
    for (const char *name : {"CONFIG", "DATA", "CACHE", "STATE"})
        environment.insert(QStringLiteral("XDG_%1_HOME").arg(QLatin1StringView(name)), home + "/" + QLatin1StringView(name));
    QProcess omabook;
    omabook.setProcessEnvironment(environment);
    omabook.start(OMABOOK_BINARY, arguments);
    Run ran;
    if (omabook.waitForFinished(60'000) && omabook.exitStatus() == QProcess::NormalExit)
        ran.code = omabook.exitCode();
    omabook.kill();
    omabook.waitForFinished();
    ran.said = QString::fromUtf8(omabook.readAllStandardError());
    return ran;
}

} // namespace

class ScreenshotViewTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void aViewIsKnownByItsName() {
        for (const char *name : {"library", "graph", "chronology", "settings", "settings/ai", "notebooks/notebooks"})
            QVERIFY2(ScreenshotView::known(name), name);
        for (const char *name : {"", "grap", "settings/nothing", "notebooks/", "/notebooks"})
            QVERIFY2(!ScreenshotView::known(name), name);
    }

    void eachViewComesUp() {
        Desk desk("en", {}, false);
        QVERIFY(writePlugin(desk.dir.filePath("plugins/notebooks")));
        QVERIFY(desk.show());
        const QList<qint64> ids = stock(desk);
        QVERIFY(!ids.isEmpty());
        desk.quicken();

        QVERIFY(ScreenshotView::show(*desk.window, "graph", 0));
        QTRY_VERIFY(desk.shows("libraryGraph"));
        QVERIFY(ScreenshotView::show(*desk.window, "chronology", ids.first()));
        QTRY_VERIFY(desk.shows("chronology"));
        QMetaObject::invokeMethod(desk.find("chronology"), "done");
        QVERIFY(ScreenshotView::show(*desk.window, "settings/ai", 0));
        QTRY_VERIFY(desk.find("aiSettings")->property("opened").toBool());
        QVERIFY(desk.closePopups());
        QVERIFY(ScreenshotView::show(*desk.window, "settings", 0));
        QTRY_VERIFY(desk.find("settings")->property("opened").toBool());
        QVERIFY(desk.closePopups());

        QVERIFY(!ScreenshotView::show(*desk.window, "notebooks/drawings", 0));
        QVERIFY(Fixtures::allows(desk, "notebooks", "interface"));
        desk.backend->scripts()->reload();
        QTRY_VERIFY(ScreenshotView::show(*desk.window, "notebooks/notebooks", 0));
        QTRY_VERIFY(desk.shows("notebookView"));
    }

    // The whole of it, as the site's pictures are made: the picture saved is
    // the view's, a plugin's once its plugin has loaded.
    void theCommandLineSavesAPictureOfAView() {
        const QTemporaryDir dir;
        const QString home = dir.filePath("home");
        QVERIFY(QDir().mkpath(home));
        QVERIFY(writePlugin(home + "/CONFIG/omabook/plugins/notebooks"));
        const QStringList base{"open", "--library", dir.filePath("Library"), "--create", "--screenshot"};

        const Run plain = run(home, base + QStringList{dir.filePath("plain.png")});
        QCOMPARE(plain.code, 0);
        const Run plugin = run(home, base + QStringList{dir.filePath("plugin.png"), "--screenshot-view", "notebooks/notebooks"});
        QVERIFY2(plugin.code == 0, qPrintable(plugin.said));
        const QImage picture(dir.filePath("plugin.png"));
        QVERIFY(!picture.isNull());
        QCOMPARE(picture.pixelColor(picture.width() / 2, picture.height() / 2), QColor("#ff00ff"));
        QVERIFY(QImage(dir.filePath("plain.png")) != picture);
    }

    void aViewThatIsNotThereIsSaid() {
        const QTemporaryDir dir;
        const Run ran = run(dir.filePath("home"), {"open", "--library", dir.filePath("Library"), "--create", "--screenshot",
                                                   dir.filePath("none.png"), "--screenshot-view", "nowhere"});
        QCOMPARE(ran.code, 1);
        QVERIFY2(ran.said.contains("there is no view \"nowhere\""), qPrintable(ran.said));
        QVERIFY(!QFile::exists(dir.filePath("none.png")));
    }
};

QTEST_MAIN(ScreenshotViewTests)
#include "screenshotview_tests.moc"
