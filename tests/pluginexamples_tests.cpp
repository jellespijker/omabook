#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include "cli.h"
#include "fixtures.h"
#include "mcp.h"
#include "scriptapi.h"
#include "scriptexamples.h"
#include "scripttools.h"

// `omabook plugin test` (#314): the examples in a plugin's tests.json, each
// run on a throwaway library, with what was expected and what came back.

namespace {

const QByteArray converter = R"js(
function convert(text) { return text.replace(/(\d+) ft\b/g, function (all, feet) { return (feet * 0.3048).toFixed(2) + " m"; }); }
function shape() { return {list: [1, 2.5, "3", null, true], nested: {a: 2}}; }
function nothing() {}
function boom() { throw new Error("boom"); }
function count() {
    var kept = omabook.settings.get("count", 0) + 1;
    omabook.settings.set("count", kept);
    omabook.library.addEntry({title: "One more"}, true);
    return [kept, omabook.library.list().length];
}
omabook.commands.register({id: "titles", title: "Titles", place: "library", run: function (context) {
    return omabook.library.get(context.book).title;
}});
)js";

const QByteArray passing = R"json([
  {"name": "feet become metres", "run": "convert", "arguments": ["a 5 ft pole"], "expect": "a 1.52 m pole"},
  {"name": "a raft is left alone", "run": "convert", "arguments": "a raft", "expect": "a raft"},
  {"name": "a whole answer", "run": "shape", "expect": {"nested": {"a": 2.0}, "list": [1, 2.5, "3", null, true]}},
  {"name": "no answer", "run": "nothing", "expect": null},
  {"name": "a command", "run": "command:titles", "arguments": {"book": 2}, "expect": "A Field Guide to Paper Birds"},
  {"name": "counts from nothing", "run": "count", "expect": [1, 4]},
  {"name": "and again from nothing", "run": "count", "expect": [1, 4]}
])json";

const QByteArray failing = R"json([
  {"name": "right", "run": "convert", "arguments": ["1 ft"], "expect": "0.30 m"},
  {"name": "wrong", "run": "convert", "arguments": ["1 ft"], "expect": "1 ft"},
  {"name": "a number is not its digits", "run": "shape", "expect": {"nested": {"a": "2"}, "list": [1, 2.5, "3", null, true]}},
  {"name": "an extra key", "run": "shape", "expect": {"list": [1, 2.5, "3", null, true]}},
  {"name": "it throws", "run": "boom", "expect": null},
  {"name": "nothing to run", "run": "nowhere", "expect": null}
])json";

} // namespace

class PluginExamplesTests : public QObject {
    Q_OBJECT

    QTemporaryDir m_home;

    [[nodiscard]] ScriptTools::Context context() const {
        ScriptTools::Context context;
        context.folder = m_home.filePath("plugins");
        return context;
    }
    [[nodiscard]] bool examples(const QByteArray &list) const { return Fixtures::write(m_home.filePath("plugins/units/tests.json"), list); }

private slots:
    void initTestCase() {
        qputenv("HOME", m_home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", m_home.filePath("config").toUtf8());
        qputenv("XDG_CACHE_HOME", m_home.filePath("cache").toUtf8());
        qputenv("XDG_DATA_HOME", m_home.filePath("data").toUtf8());
        QVERIFY(QDir().mkpath(m_home.filePath("plugins/units")));
        QVERIFY(Fixtures::write(m_home.filePath("plugins/units/plugin.json"), R"({"name": "Units", "script": "main.js"})"));
        QVERIFY(Fixtures::write(m_home.filePath("plugins/units/main.js"), converter));
    }

    void examplesThatHoldPass() {
        QVERIFY(examples(passing));
        const QJsonObject answer = ScriptTools::test(context(), "units");
        QVERIFY2(!ScriptTools::failed(answer), qPrintable(QString::fromUtf8(QJsonDocument(answer).toJson())));
        QCOMPARE(answer.value("ok").toBool(), true);
        QCOMPARE(answer.value("passed").toInt(), 7);
        QCOMPARE(answer.value("failed").toInt(), 0);
        QVERIFY(!QFile::exists(m_home.filePath("plugins/units/data/settings.json")));
        QCOMPARE(runCli({"omabook", "plugin", "test", "units", "--folder", context().folder}), 0);
        QCOMPARE(runCli({"omabook", "plugin", "test", "units", "--json", "--folder", context().folder}), 0);
    }

    void eachFailureSaysWhatWasExpectedAndWhatCame() {
        QVERIFY(examples(failing));
        const QJsonObject answer = ScriptTools::test(context(), "units");
        QVERIFY(ScriptTools::failed(answer));
        QCOMPARE(answer.value("passed").toInt(), 1);
        QCOMPARE(answer.value("failed").toInt(), 5);
        const QJsonArray cases = answer.value("cases").toArray();
        const QJsonObject wrong = cases.at(1).toObject();
        QCOMPARE(wrong.value("name").toString(), QString("wrong"));
        QCOMPARE(wrong.value("ok").toBool(), false);
        QCOMPARE(wrong.value("expected").toString(), QString("1 ft"));
        QCOMPARE(wrong.value("actual").toString(), QString("0.30 m"));
        QVERIFY(cases.at(4).toObject().value("error").toString().contains("boom"));
        QVERIFY(cases.at(5).toObject().value("error").toString().contains("nowhere"));
        QCOMPARE(runCli({"omabook", "plugin", "test", "units", "--folder", context().folder}), 1);
        QCOMPARE(runCli({"omabook", "plugin", "test", "units", "--json", "--folder", context().folder}), 1);
    }

    void aFileThatIsNoListOfCasesIsRefused_data() {
        QTest::addColumn<QByteArray>("list");
        QTest::addColumn<QString>("why");
        QTest::newRow("not JSON") << QByteArray("[\n  {,\n]") << "tests.json:2:";
        QTest::newRow("no list") << QByteArray("{}") << "a list of at least one case";
        QTest::newRow("empty") << QByteArray("[]") << "a list of at least one case";
        QTest::newRow("no object") << QByteArray("[1]") << "Case 1 of tests.json is no object";
        QTest::newRow("no expect") << QByteArray(R"([{"name": "a", "run": "nothing"}])") << "Case 1 of tests.json is no object with";
        QTest::newRow("a typo") << QByteArray(R"([{"name": "a", "run": "nothing", "expected": 1}])") << "\"expected\"";
        QTest::newRow("twice") << QByteArray(R"([{"name": "a", "run": "nothing", "expect": null},
                                                 {"name": "a", "run": "nothing", "expect": null}])")
                               << "two cases called";
    }
    void aFileThatIsNoListOfCasesIsRefused() {
        QFETCH(QByteArray, list);
        QFETCH(QString, why);
        QVERIFY(examples(list));
        const QJsonObject answer = ScriptTools::test(context(), "units");
        QVERIFY2(answer.value("error").toString().contains(why), qPrintable(answer.value("error").toString()));
        QVERIFY(!answer.contains("cases"));
    }

    void aPluginWithNoneIsNotPassed() {
        QFile::remove(m_home.filePath("plugins/units/tests.json"));
        QVERIFY(ScriptTools::test(context(), "units").value("error").toString().contains("no examples"));
        QVERIFY(ScriptTools::test(context(), "nothing-there").value("error").toString().contains("no plugin"));
        QCOMPARE(runCli({"omabook", "plugin", "test", "units", "--folder", context().folder}), 1);
        QCOMPARE(runCli({"omabook", "plugin", "test", "--folder", context().folder}), 1);
    }

    // The example in the reference is a file `plugin test` takes.
    void theReferenceSaysHow() {
        const QString guide = ScriptApi::guide();
        QVERIFY(guide.contains("plugin_test"));
        QVERIFY(guide.contains("not\ndone until"));
        const QString example = guide.section("### Examples", 1).section("```json\n", 1).section("```", 0, 0);
        const QString file = m_home.filePath("reference.json");
        QVERIFY(Fixtures::write(file, example.toUtf8()));
        const auto read = ScriptExamples::read(file);
        QVERIFY2(read.has_value(), qPrintable(Fixtures::whyNot(read)));
        QCOMPARE(read->size(), 3);
    }

    void theMcpToolAnswersWithTheCases() {
        const QString folder = m_home.filePath("config/omabook/plugins/units");
        QVERIFY(QDir().mkpath(folder));
        QVERIFY(Fixtures::write(folder + "/plugin.json", R"({"name": "Units", "script": "main.js"})"));
        QVERIFY(Fixtures::write(folder + "/main.js", converter));
        QVERIFY(Fixtures::write(folder + "/tests.json", failing));
        const QJsonObject request{{"jsonrpc", "2.0"},
                                  {"id", 1},
                                  {"method", "tools/call"},
                                  {"params", QJsonObject{{"name", "plugin_test"}, {"arguments", QJsonObject{{"name", "units"}}}}}};
        const QJsonObject result =
            QJsonDocument::fromJson(Mcp::handle(QJsonDocument(request).toJson(QJsonDocument::Compact))).object().value("result").toObject();
        // Examples that fail have answered: which ones is the answer.
        QVERIFY(!result.value("isError").toBool());
        const QString text = result.value("content").toArray().first().toObject().value("text").toString();
        QCOMPARE(QJsonDocument::fromJson(text.toUtf8()).object().value("failed").toInt(), 5);
    }
};

QTEST_MAIN(PluginExamplesTests)
#include "pluginexamples_tests.moc"
