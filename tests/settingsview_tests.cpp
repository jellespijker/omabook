// The settings in a narrow window: a check box's long caption wraps rather
// than being cut off (#310).

#include <QQuickStyle>
#include <QtTest>

#include "desk.h"

using namespace Qt::StringLiterals;

class SettingsViewTests : public QObject {
    Q_OBJECT

    // Scrolls what holds `item` so that it shows, for the picture.
    static void scrollTo(const QQuickItem *item) {
        for (QQuickItem *up = item->parentItem(); up; up = up->parentItem()) {
            if (!up->inherits("QQuickFlickable"))
                continue;
            const QQuickItem *content = up->property("contentItem").value<QQuickItem *>();
            up->setProperty("contentY", item->mapToItem(content, QPointF()).y());
            return;
        }
    }

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void checkBoxCaptionsShowWhole_data() {
        QTest::addColumn<QByteArray>("language");
        QTest::addColumn<bool>("touch");
        QTest::newRow("de") << QByteArray("de") << false;
        QTest::newRow("nl, touch") << QByteArray("nl") << true;
        QTest::newRow("fr") << QByteArray("fr") << false;
        QTest::newRow("ar, mirrored") << QByteArray("ar") << false;
    }

    void checkBoxCaptionsShowWhole() {
        QFETCH(QByteArray, language);
        QFETCH(bool, touch);
        Desk desk(language, language == "ar" ? lightTheme : QByteArray(), touch);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.quicken();
        desk.window->setMinimumSize(QSize(420, 360));
        QVERIFY(desk.resize(QSize(480, 700)));
        desk.call("showSettings");
        QVERIFY(desk.waitForPopup());
        desk.settle();
        for (const char *name : {"graphOneTenant", "folioShown", "writeDetails"}) {
            const QQuickItem *box = desk.item(name);
            QVERIFY2(box, name);
            const auto *caption = box->property("contentItem").value<QQuickItem *>();
            QVERIFY2(caption, name);
            QVERIFY2(!caption->property("truncated").toBool(), name);
            QVERIFY2(caption->property("contentWidth").toReal() <= caption->width() + 1.5, name);
            // Every line of it is inside the box, which grew to hold them.
            QVERIFY2(caption->property("contentHeight").toReal() <= box->height() + 1.5, name);
        }
        // A translated caption longer than the window takes a second line.
        if (language != "ar") {
            const auto *longest = desk.item(u"writeDetails"_s)->property("contentItem").value<QQuickItem *>();
            QVERIFY(longest->property("lineCount").toInt() > 1);
        }
        scrollTo(desk.item(u"graphOneTenant"_s));
        desk.settle();
        desk.shot(u"settings-%1-480"_s.arg(QString::fromLatin1(language)));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    // How many books a graph is built for at once is a setting (#432): left
    // to Omabook at first, it shows what is set, and what is picked is kept.
    void graphJobsIsASetting() {
        Desk desk("en", {}, false);
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.call("showSettings");
        QVERIFY(desk.waitForPopup());
        QQuickItem *jobs = desk.item(u"graphJobs"_s);
        QVERIFY(jobs);
        QCOMPARE(jobs->property("currentIndex").toInt(), 0);
        desk.settings->setGraphJobs(4);
        QTRY_COMPARE(jobs->property("currentIndex").toInt(), 4);
        QMetaObject::invokeMethod(jobs, "activated", Q_ARG(int, 1));
        QTRY_COMPARE(desk.settings->graphJobs(), 1);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }
};

QTEST_MAIN(SettingsViewTests)
#include "settingsview_tests.moc"
