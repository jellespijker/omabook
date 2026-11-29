#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include "cli.h"
#include "fixtures.h"
#include "scripttools.h"
#include "scriptwarnings.h"

// `plugin check` warns of regular expressions that silently never match
// (#317): lookbehind, \p{...} and named groups, with file and line, and never
// for the same words in a comment or an ordinary string.

namespace {

constexpr auto behind = "lookbehind";
constexpr auto unicode = "\\p{...}";
constexpr auto named = "named group";

// "line:kind" of each warning.
QStringList found(const QString &script) {
    QStringList list;
    for (const ScriptWarnings::Warning &warning : ScriptWarnings::inScript(script, "main.js")) {
        QString kind = warning.message;
        for (const char *one : {behind, unicode, named})
            if (warning.message.contains(QLatin1StringView(one)))
                kind = QLatin1StringView(one);
        list << QString::number(warning.line) + ':' + kind;
    }
    return list;
}

} // namespace

class PluginWarningsTests : public QObject {
    Q_OBJECT

private slots:
    void warnsOf_data() {
        QTest::addColumn<QString>("script");
        QTest::addColumn<QStringList>("warnings");
        const auto row = [](const char *name, const char *script, const QStringList &warnings) {
            QTest::newRow(name) << QString::fromUtf8(script) << warnings;
        };
        const QString first = QStringLiteral("1:");
        row("lookbehind", R"js(var a = /(?<=\$)\d+/;)js", {first + behind});
        row("negative lookbehind", R"js(var a = /(?<!a)b/g;)js", {first + behind});
        row("property", R"js(var a = /\p{L}+/u;)js", {first + unicode});
        row("negated property in a class", R"js(var a = /[\P{L}]/u;)js", {first + unicode});
        row("named group", R"js(var a = /(?<year>\d{4})/;)js", {first + named});
        row("all three, each once", R"js(var a = /(?<=a)(?<!b)(?<c>\p{L})(?<d>\p{N})/u;)js",
            {first + behind, first + unicode, first + named});
        row("on its line", "var a = 1;\n\n/* two\nlines */\nvar b = x.split(/(?<=\\.)/);", {"5:" + QString(behind)});
        row("given to RegExp", R"js(var a = new RegExp("(?<=a)b", "g"), b = RegExp('\\p{L}');)js", {first + behind, first + unicode});
        row("in a template given to RegExp", "var a = new RegExp(`(?<year>x)${y}`);", {first + named});
        row("after return", "function f(s) { return /(?<=a)/.test(s); }", {first + behind});
        row("after a condition", "if (x) /(?<=a)/.test(x);", {first + behind});
        row("after a block", "function f() {}\n/(?<=a)/.test(x);", {"2:" + QString(behind)});
        row("inside a template's code", "var a = `x ${s.replace(/(?<=a)/, \"\")} y`;", {first + behind});
        row("after a division", "var a = b / 2; var c = /(?<=a)/;", {first + behind});

        row("a line comment", "// /(?<=a)\\p{L}(?<n>)/\nvar a;", {});
        row("a block comment", "/* var a = /(?<=a)/; */ var a;", {});
        row("an ordinary string", R"js(var a = "/(?<=a)/", b = '(?<name>x) \\p{L}';)js", {});
        row("an ordinary template", "var a = `/(?<=a)/ ${b} (?<!c)`;", {});
        row("a string with an escaped quote", "var a = \"say \\\" /(?<=a)/\";", {});
        row("a comment mark in a string", "var a = \"http://x\"; // (?<=a)", {});
        row("division", "var a = total / (?1:2) / 3;", {});
        row("division after a call", "var a = f(x) /2 + g[0] / h.in / 4; // /(?<=a)/", {});
        row("escaped parenthesis", R"js(var a = /\(?<=/;)js", {});
        row("in a class", R"js(var a = /[(?<=]/;)js", {});
        row("an escaped backslash", R"js(var a = /\\p{2}/;)js", {});
        row("a p that is only a p", R"js(var a = new RegExp("\p{2}");)js", {});
        row("lookahead and groups", R"js(var a = /(?=a)(?!b)(?:c)(d)/;)js", {});
        row("RegExp's second argument", R"js(var a = new RegExp(pattern, "(?<=a)");)js", {});
        row("a method called RegExp's name", R"js(var a = isRegExp("(?<=a)");)js", {});
        row("a slash in a class", R"js(var a = /[/]/, b = "(?<=a)";)js", {});
    }
    void warnsOf() {
        QFETCH(QString, script);
        QFETCH(QStringList, warnings);
        QCOMPARE(found(script), warnings);
    }

    void checkSaysThemApartFromErrorsAndStillPasses() {
        QTemporaryDir home;
        qputenv("HOME", home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", home.filePath("config").toUtf8());
        qputenv("XDG_DATA_HOME", home.filePath("data").toUtf8());
        const QString folder = home.filePath("plugins/units");
        QVERIFY(QDir().mkpath(folder + "/lib"));
        QVERIFY(QDir().mkpath(folder + "/data"));
        QVERIFY(Fixtures::write(folder + "/plugin.json", R"({"name": "Units", "script": "main.js"})"));
        QVERIFY(Fixtures::write(folder + "/main.js", "omabook.include(\"lib/units.js\");\n"));
        QVERIFY(Fixtures::write(folder + "/lib/units.js", "var a = 1;\nvar unit = /(?<=\\d )ft/;\n"));
        QVERIFY(Fixtures::write(folder + "/data/kept.js", "var a = /(?<=a)/;\n"));
        ScriptTools::Context context;
        context.folder = home.filePath("plugins");
        context.throwaway = true;
        const QJsonObject answer = ScriptTools::check(context, "units");
        QVERIFY2(!ScriptTools::failed(answer), qPrintable(answer.value("error").toString()));
        QCOMPARE(answer.value("ok").toBool(), true);
        QCOMPARE(answer.value("errors").toArray(), QJsonArray());
        const QJsonArray warnings = answer.value("warnings").toArray();
        QCOMPARE(warnings.size(), 1);
        QCOMPARE(warnings.first().toObject().value("file").toString(), QString("lib/units.js"));
        QCOMPARE(warnings.first().toObject().value("line").toInt(), 2);
        QVERIFY(warnings.first().toObject().value("message").toString().contains(behind));
        for (const QStringList &more : {QStringList{}, QStringList{"--json"}})
            QCOMPARE(runCli(QStringList{"omabook", "plugin", "check", "units", "--scratch", "--folder", context.folder} + more), 0);
    }
};

QTEST_MAIN(PluginWarningsTests)
#include "pluginwarnings_tests.moc"
