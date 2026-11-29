// Whether crash reports are sent at all, and where to (#13, #14): only an
// address in Sentry's EU region, and nothing where a person said no, where
// config.json can't be read, in a build with no address or under a test runner.

#include <QProcessEnvironment>
#include <QtTest>

#include "fixtures.h"
#include "reportconfig.h"

using namespace Qt::StringLiterals;

namespace {

// Made up: no such organisation, key or project.
const QString address = u"https://0123456789abcdef@o0.ingest.de.sentry.io/1"_s;

[[nodiscard]] Reports::Build built(const QString &dsn) { return {.dsn = dsn, .environment = u"release"_s, .release = u"omabook@1.2.3"_s}; }

[[nodiscard]] QProcessEnvironment environment(const QString &name = {}, const QString &value = {}) {
    QProcessEnvironment made;
    if (!name.isEmpty())
        made.insert(name, value);
    return made;
}

} // namespace

class ReportConfigTests : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;

    // A config.json holding `contents`; none at all for an empty one.
    [[nodiscard]] QString config(const QByteArray &contents) const {
        static int made = 0;
        const QString path = m_dir.filePath(u"config-%1.json"_s.arg(++made));
        if (!contents.isEmpty() && !Fixtures::write(path, contents))
            return {};
        return path;
    }

private slots:
    void anAddressOfTheEuRegionIsRead() {
        const auto read = Reports::parseDsn(address);
        QVERIFY(read.has_value());
        QCOMPARE(read->key, QByteArray("0123456789abcdef"));
        QCOMPARE(read->envelope, QUrl(u"https://o0.ingest.de.sentry.io/api/1/envelope/"_s));
    }

    void anyOtherAddressIsRefused_data() {
        QTest::addColumn<QString>("dsn");
        QTest::newRow("none") << QString();
        QTest::newRow("the US region") << u"https://k@o0.ingest.us.sentry.io/1"_s;
        QTest::newRow("no region") << u"https://k@o0.ingest.sentry.io/1"_s;
        QTest::newRow("not over https") << u"http://k@o0.ingest.de.sentry.io/1"_s;
        QTest::newRow("a host that only begins so") << u"https://k@o0.ingest.de.sentry.io.example.org/1"_s;
        QTest::newRow("a host that only ends so") << u"https://k@evilingest.de.sentry.io/1"_s;
        QTest::newRow("the EU host as a password") << u"https://k:o0.ingest.de.sentry.io@example.org/1"_s;
        QTest::newRow("another host after the at") << u"https://k@o0.ingest.de.sentry.io@example.org/1"_s;
        QTest::newRow("a port") << u"https://k@o0.ingest.de.sentry.io:8080/1"_s;
        QTest::newRow("a secret key") << u"https://k:s@o0.ingest.de.sentry.io/1"_s;
        QTest::newRow("no key") << u"https://o0.ingest.de.sentry.io/1"_s;
        QTest::newRow("no project") << u"https://k@o0.ingest.de.sentry.io/"_s;
        QTest::newRow("a query") << u"https://k@o0.ingest.de.sentry.io/1?x=y"_s;
        QTest::newRow("a line after it") << u"https://k@o0.ingest.de.sentry.io/1\n"_s;
    }
    void anyOtherAddressIsRefused() {
        QFETCH(QString, dsn);
        QVERIFY(!Reports::parseDsn(dsn));
    }

    void onWhereNothingSaysNo() {
        QCOMPARE(Reports::decide(built(address), config({}), environment()), Reports::Why::On);
        QCOMPARE(Reports::decide(built(address), config(R"({"reports": true})"), environment()), Reports::Why::On);
        QCOMPARE(Reports::decide(built(address), config({}), environment(u"OMABOOK_NO_REPORTS"_s, u"0"_s)), Reports::Why::On);
    }

    void eachWayOfSayingNo_data() {
        QTest::addColumn<QByteArray>("contents");
        QTest::addColumn<QString>("variable");
        QTest::addColumn<QString>("value");
        QTest::addColumn<int>("why");
        const auto row = [](const char *name, const QByteArray &contents, const QString &variable, const QString &value, Reports::Why why) {
            QTest::newRow(name) << contents << variable << value << static_cast<int>(why);
        };
        row("config.json", R"({"reports": false})", {}, {}, Reports::Why::Config);
        row("config.json, as a word", R"({"reports": "false"})", {}, {}, Reports::Why::Config);
        row("a config.json that can't be read", R"({"reports": )", {}, {}, Reports::Why::ConfigUnreadable);
        row("OMABOOK_NO_REPORTS", {}, u"OMABOOK_NO_REPORTS"_s, u"1"_s, Reports::Why::NoReportsVariable);
        row("DO_NOT_TRACK", {}, u"DO_NOT_TRACK"_s, u"1"_s, Reports::Why::DoNotTrack);
        row("DO_NOT_TRACK as a word", {}, u"DO_NOT_TRACK"_s, u"true"_s, Reports::Why::DoNotTrack);
        row("ctest", {}, u"CTEST_INTERACTIVE_DEBUG_MODE"_s, u"0"_s, Reports::Why::TestRun);
        row("offscreen", {}, u"QT_QPA_PLATFORM"_s, u"offscreen"_s, Reports::Why::TestRun);
        row("offscreen with options", {}, u"QT_QPA_PLATFORM"_s, u"offscreen:size=1x1"_s, Reports::Why::TestRun);
        row("CI", {}, u"CI"_s, u"true"_s, Reports::Why::TestRun);
    }
    void eachWayOfSayingNo() {
        QFETCH(QByteArray, contents);
        QFETCH(QString, variable);
        QFETCH(QString, value);
        QFETCH(int, why);
        QCOMPARE(static_cast<int>(Reports::decide(built(address), config(contents), environment(variable, value))), why);
    }

    void aDesktopsPlatformIsNoTestRun() {
        QCOMPARE(Reports::decide(built(address), config({}), environment(u"QT_QPA_PLATFORM"_s, u"wayland;xcb"_s)), Reports::Why::On);
    }

    void silentWithoutAnAddress() {
        QCOMPARE(Reports::decide(built({}), config({}), environment()), Reports::Why::NoAddress);
        QCOMPARE(Reports::decide(built(u"https://k@o0.ingest.us.sentry.io/1"_s), config({}), environment()), Reports::Why::WrongAddress);
    }

    // The suites of a release run with its address built in, and under ctest: off.
    void thisRunIsATestRun() {
        QVERIFY(Reports::decide(built(address), config({}), QProcessEnvironment::systemEnvironment()) != Reports::Why::On);
    }

    // Read before the log is there: a mistake is left for Settings to say, which keeps it.
    void aMistakeIsNotSaidBeforeTheLogIsThere() {
        QTest::failOnWarning();
        QCOMPARE(Reports::decide(built(address), config(R"({"reports": )"), environment()), Reports::Why::ConfigUnreadable);
    }

    void saidOnlyWhenConfigSaysSo() {
        QVERIFY(!Reports::told(config({})));
        QVERIFY(!Reports::told(config(R"({"reports_told_starts": )")));
        // Asked about crash reports alone, before starts were reported too.
        QVERIFY(!Reports::told(config(R"({"reports_told": true})")));
        QVERIFY(Reports::told(config(R"({"reports_told_starts": true})")));
    }

    void aBuildNamesItsReleaseAndEnvironment() {
        const Reports::Build build = Reports::thisBuild();
        QVERIFY(!build.environment.isEmpty());
        QVERIFY(!build.release.isEmpty());
    }
};

QTEST_MAIN(ReportConfigTests)
#include "reportconfig_tests.moc"
