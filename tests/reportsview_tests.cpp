// Saying what is sent, in the window (#18, #326): the note at the first start,
// with keeping reports on and turning them off as two buttons of one weight, the settings' section
// with the switch, the last report and the install's id, and a build that
// can send nothing, which offers nothing to switch. Looked at as the layout
// tests look at the window (desk.h): at several sizes, in German, right to
// left and under fingers.
//
// OMABOOK_SHOTS=<folder> saves a picture of every state.

#include <QQuickStyle>
#include <QtTest>

#include "desk.h"
#include "reportdesk.h"
#include "reportstore.h"

using namespace Qt::StringLiterals;

namespace {

// Made up: no such organisation, key or project; nothing here sends.
const QString address = u"https://0123456789abcdef@o0.ingest.de.sentry.io/1"_s;

// The window with the reports' desk of a build given `dsn`, in `environment`.
struct Shown {
    Desk desk;
    QList<bool> applied;
    std::optional<ReportDesk> reports;

    Shown(const QByteArray &language, bool touch, const QString &dsn, const QProcessEnvironment &environment = {})
        : desk(language, language == "ar" ? lightTheme : QByteArray(), touch) {
        reports.emplace(&*desk.settings,
                        ReportDesk::Ground{.build = {.dsn = dsn, .environment = u"release"_s, .release = u"omabook@1.2.3"_s},
                                           .configFile = desk.settings->file(),
                                           .environment = environment,
                                           .folder = desk.dir.filePath(u"reports"_s),
                                           .apply = [this](bool on) { applied << on; }});
        desk.alsoExpose = [this](QQmlContext &context) { context.setContextProperty("reportsDesk", &*reports); };
    }
    ~Shown() { desk.interface.reset(); }
    Shown(const Shown &) = delete;
    Shown &operator=(const Shown &) = delete;
    Shown(Shown &&) = delete;
    Shown &operator=(Shown &&) = delete;

    // Scrolls what holds `name` so that it shows, as a wheel or a finger would.
    void reveal(const QString &name) {
        QQuickItem *item = desk.item(name);
        for (QQuickItem *up = item ? item->parentItem() : nullptr; up; up = up->parentItem()) {
            if (!up->inherits("QQuickFlickable"))
                continue;
            const QQuickItem *content = up->property("contentItem").value<QQuickItem *>();
            const qreal top = item->mapToItem(content, QPointF()).y();
            const qreal furthest = up->property("contentHeight").toReal() - up->height();
            up->setProperty("contentY", std::clamp(top, 0.0, std::max(furthest, 0.0)));
            break;
        }
        desk.settle();
    }
    bool press(const QString &name) {
        QObject *button = desk.find(name);
        return button && QMetaObject::invokeMethod(button, "clicked");
    }
};

} // namespace

class ReportsViewTests : public QObject {
    Q_OBJECT

    QStringList found;

    void look(Desk &desk, const QString &state) {
        desk.settle(1);
        Survey survey{desk.window, desk.touch, {}};
        survey.walk();
        const QString where = QString("%1%2 %3x%4 %5")
                                  .arg(QString::fromLatin1(desk.language), desk.touch ? " touch" : "")
                                  .arg(desk.window->width())
                                  .arg(desk.window->height())
                                  .arg(state);
        survey.problems.removeDuplicates();
        // Of the reports' own views; the rest of the window, and of the settings,
        // is the layout tests' to look at.
        for (const QString &problem : std::as_const(survey.problems))
            if (problem.contains(u"Report"_s) || problem.contains(u"reports"_s))
                found << where + " — " + problem;
        desk.shot(QString("reports-%1%2-%3-%4x%5")
                      .arg(QString::fromLatin1(desk.language), desk.touch ? "-touch" : "", state)
                      .arg(desk.window->width())
                      .arg(desk.window->height()));
    }

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void theNoteAndTheSettingsFitEveryWindow() {
        struct Way {
            QByteArray language;
            bool touch;
        };
        for (const Way &way : {Way{"en", false}, Way{"de", false}, Way{"ar", false}, Way{"nl", true}, Way{"fr", true}}) {
            Shown shown(way.language, way.touch, address);
            Desk &desk = shown.desk;
            QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
            desk.quicken();
            if (desk.window->minimumWidth() > 420 || desk.window->minimumHeight() > 360)
                desk.window->setMinimumSize(QSize(420, 360));
            QTRY_VERIFY(desk.shows("reportsNote"));
            for (const QSize &size : sizes()) {
                QVERIFY(desk.resize(size));
                look(desk, "note");
            }
            QVERIFY(shown.press("reportsNoteSend"));
            QTRY_VERIFY(!desk.shows("reportsNote"));
            Reports::Store store(desk.dir.filePath("reports"));
            QVERIFY(store.make());
            store.sent({}, "{\"event_id\":\"made-up\"}\n{\"type\":\"event\"}\n"
                           "{\"level\":\"fatal\",\"logger\":\"library\"}\n");
            for (const QSize &size : dialogSizes()) {
                QVERIFY(desk.resize(size));
                desk.call("showSettings");
                QVERIFY(desk.waitForPopup());
                // Scrolled to the end, where the section stands.
                QQuickItem *section = desk.item("reportsSettings");
                QVERIFY(section);
                QTRY_VERIFY(desk.shows("reportsSwitch"));
                QQuickItem *toggle = desk.item("reportsSwitch");
                toggle->forceActiveFocus(Qt::TabFocusReason);
                shown.reveal("reportsSettings");
                look(desk, "settings");
                QVERIFY(shown.press("reportsShowLast"));
                QVERIFY(desk.waitForPopup());
                QTRY_VERIFY(desk.shows("reportShownText"));
                look(desk, "last");
                QVERIFY(desk.closePopups());
            }
            QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
        }
        QVERIFY2(found.isEmpty(), qPrintable(found.mid(0, 40).join('\n')));
    }

    void nothingIsChosenUntilAButtonIsPressed() {
        Shown shown("en", false, address);
        QVERIFY(shown.desk.show());
        QTRY_VERIFY(shown.desk.shows("reportsNote"));
        QVERIFY(!shown.desk.settings->reportsTold());
        QVERIFY(shown.applied.isEmpty());
        // Equal weight: neither is the filled one.
        QCOMPARE(shown.desk.find("reportsNoteSend")->property("primary"), QVariant(false));
        QCOMPARE(shown.desk.find("reportsNoteDecline")->property("primary"), QVariant(false));
    }

    // The run that shows the note sends nothing; once its window closes, the person was told.
    void aNoteLeftUnansweredCountsAsToldWhenTheWindowCloses() {
        Shown shown("en", false, address);
        QVERIFY(shown.desk.show());
        QTRY_VERIFY(shown.desk.shows("reportsNote"));
        QVERIFY(!shown.desk.settings->reportsTold());
        shown.reports->ending();
        QVERIFY(shown.desk.settings->reportsTold());
        QVERIFY(shown.desk.settings->reports());
        QVERIFY(shown.applied.isEmpty());
    }

    void aNoteNobodySawTellsNobody() {
        QProcessEnvironment environment;
        environment.insert(u"DO_NOT_TRACK"_s, u"1"_s);
        Shown shown("en", false, address, environment);
        QVERIFY(shown.desk.show());
        shown.desk.settle(3);
        shown.reports->ending();
        QVERIFY(!shown.desk.settings->reportsTold());
    }

    // On unless turned off: the switch says so before anyone answered.
    void theSwitchIsOnBeforeAnyAnswer() {
        Shown shown("en", false, address);
        QVERIFY(shown.desk.show());
        shown.desk.call("showSettings");
        QVERIFY(shown.desk.waitForPopup());
        QCOMPARE(shown.desk.find("reportsSwitch")->property("checked"), QVariant(true));
    }

    void turnOffTurnsThemOffByTheKeyboard() {
        Shown shown("en", false, address);
        QVERIFY(shown.desk.show());
        QTRY_VERIFY(shown.desk.shows("reportsNoteDecline"));
        QQuickItem *decline = shown.desk.item("reportsNoteDecline");
        QVERIFY(decline->activeFocusOnTab());
        decline->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(shown.desk.window, Qt::Key_Return);
        QTRY_VERIFY(!shown.desk.shows("reportsNote"));
        QVERIFY(!shown.desk.settings->reports());
        QVERIFY(shown.desk.settings->reportsTold());
        QCOMPARE(shown.applied, QList<bool>{false});
    }

    void aNoThrowsAwayWhatWaited() {
        Shown shown("en", false, address);
        const Reports::Store store(shown.desk.dir.filePath("reports"));
        QVERIFY(store.keep({{u"event_id"_s, u"a"_s}}, u"a"_s, QDateTime::currentDateTimeUtc()));
        QVERIFY(shown.desk.show());
        QTRY_VERIFY(shown.desk.shows("reportsNote"));
        QVERIFY(shown.press("reportsNoteDecline"));
        QVERIFY(store.waiting().isEmpty());
    }

    void sendingIsAppliedOnceItIsChosen() {
        Shown shown("en", false, address);
        QVERIFY(shown.desk.show());
        QTRY_VERIFY(shown.desk.shows("reportsNote"));
        QVERIFY(shown.press("reportsNoteSend"));
        QVERIFY(shown.desk.settings->reports());
        QVERIFY(shown.desk.settings->reportsTold());
        QCOMPARE(shown.applied, QList<bool>{true});
    }

    void whatIsSentOpensTheHelpsPage() {
        Shown shown("en", false, address);
        QVERIFY(shown.desk.show());
        QTRY_VERIFY(shown.desk.shows("reportsNoteWhat"));
        QVERIFY(shown.press("reportsNoteWhat"));
        QVERIFY(shown.desk.waitForPopup());
        const QObject *help = shown.desk.popups().value(0);
        QCOMPARE(help->property("page").toString(), u"reports"_s);
        QVERIFY(!shown.desk.settings->reportsTold());
    }

    void theSettingsSwitchShowsAndRenews() {
        Shown shown("en", false, address);
        shown.desk.settings->setReportsTold(true);
        const Reports::Store store(shown.desk.dir.filePath("reports"));
        const QString before = store.installId();
        QVERIFY(shown.desk.show());
        QVERIFY(!shown.desk.shows("reportsNote"));
        shown.desk.call("showSettings");
        QVERIFY(shown.desk.waitForPopup());
        QObject *toggle = shown.desk.find("reportsSwitch");
        QVERIFY(toggle);
        QCOMPARE(toggle->property("checked"), QVariant(true));
        shown.desk.item("reportsSwitch")->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(shown.desk.window, Qt::Key_Space);
        QTRY_VERIFY(!shown.desk.settings->reports());
        QCOMPARE(shown.applied, QList<bool>{false});
        QVERIFY(shown.press("reportsResetId"));
        QVERIFY(store.installId() != before);
        QVERIFY(shown.press("reportsShowLast"));
        QTRY_VERIFY(shown.desk.shows("reportShownNone"));
    }

    // A build with no address offers nothing, and says nothing is sent.
    void aBuildThatSendsNothingSaysSo() {
        Shown shown("en", false, {});
        QVERIFY(shown.desk.show());
        shown.desk.settle(3);
        QVERIFY(!shown.desk.find("reportsNote"));
        shown.desk.call("showSettings");
        QVERIFY(shown.desk.waitForPopup());
        QVERIFY(shown.desk.find("reportsNone")->property("visible").toBool());
        for (const char *absent : {"reportsSwitch", "reportsShowLast", "reportsResetId", "reportsWhat"})
            QVERIFY2(!shown.desk.shows(absent), absent);
        QVERIFY2(shown.desk.warnings.isEmpty(), qPrintable(shown.desk.warnings.join('\n')));
        shown.reveal("reportsSettings");
        shown.desk.shot("reports-dormant");
    }

    void theEnvironmentsNoIsSaidAndNothingIsOffered() {
        QProcessEnvironment environment;
        environment.insert(u"DO_NOT_TRACK"_s, u"1"_s);
        Shown shown("en", false, address, environment);
        QVERIFY(shown.desk.show());
        shown.desk.settle(3);
        QVERIFY(!shown.desk.find("reportsNote"));
        shown.desk.call("showSettings");
        QVERIFY(shown.desk.waitForPopup());
        QVERIFY(shown.desk.find("reportsHeldOff")->property("text").toString().contains(u"DO_NOT_TRACK"_s));
        shown.reveal("reportsSettings");
        shown.desk.shot("reports-held-off");
    }

    // `omabook reports off` in a terminal while the window is open.
    void aChoiceMadeElsewhereIsFollowed() {
        Shown shown("en", false, address);
        QVERIFY(shown.desk.show());
        QTRY_VERIFY(shown.desk.shows("reportsNote"));
        Settings elsewhere(shown.desk.settings->file());
        elsewhere.setReports(false);
        QTRY_VERIFY(!shown.desk.shows("reportsNote"));
        QCOMPARE(shown.applied, QList<bool>{false});
    }
};

QTEST_MAIN(ReportsViewTests)
#include "reportsview_tests.moc"
