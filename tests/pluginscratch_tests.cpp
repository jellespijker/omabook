#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QTemporaryDir>
#include <QtTest>

#include "cli.h"
#include "fixtures.h"
#include "formatprovider.h"
#include "library.h"
#include "mcp.h"
#include "pluginapproval.h"
#include "scriptplugins.h"
#include "scripttools.h"
#include "settings.h"

// A scratch run (#315): a plugin tried on a throwaway library writes nothing
// to the person's library, to its own data folder or to their settings, by
// the command line and by the MCP tools; and no other plugin of theirs is
// woken by it. Everything lives in a temporary home of the test's own.

namespace {

// Writes through every way a script has, and answers what it saw there.
const QByteArray meddler = R"js(
function meddle() {
    var seen = {books: omabook.library.list().map(function (book) { return book.title; }),
                kept: omabook.settings.get("kept", null),
                note: omabook.files.exists("data/keep.txt"),
                linked: omabook.files.exists("shortcut/keep.txt"),
                outward: omabook.files.exists("outward"),
                ai: omabook.ai.status().available,
                font: omabook.settings.option("font_size")};
    omabook.library.setMeta(1, {title: "Overwritten"});
    omabook.library.setReading(1, {shelf: "read", rating: 1});
    omabook.library.setNotes(1, "recap", "Scribbled over.");
    omabook.library.addEntry({title: "An entry"}, true);
    omabook.graph.upsert({kind: "character", name: "Intruder", summary: "Written by a test."});
    omabook.files.write("data/made.txt", "A book the plugin made.\n");
    omabook.library.create({title: "Made"}, "data/made.txt");
    omabook.files.write("data/keep.txt", "overwritten");
    omabook.files.remove("data/keep.txt");
    try { omabook.files.write("shortcut/keep.txt", "through a link"); } catch (error) { seen.refused = error.message; }
    omabook.settings.set("kept", "overwritten");
    omabook.settings.setOption("font_size", 31);
    seen.after = omabook.library.list().length;
    return omabook.run("sh", ["-c", "touch $HOME/ran-a-program"]).then(
        function () { seen.program = "ran"; return seen; },
        function (why) { seen.program = String(why); return seen; });
}
)js";

// Everything under a folder, each file by what it holds.
QMap<QString, QByteArray> contents(const QString &folder) {
    QMap<QString, QByteArray> found;
    QDirIterator entries(folder, QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (entries.hasNext()) {
        const QFileInfo entry = entries.nextFileInfo();
        QByteArray holds = "folder";
        if (entry.isSymLink()) {
            holds = "link to " + entry.symLinkTarget().toUtf8();
        } else if (entry.isFile()) {
            QFile file(entry.filePath());
            holds = file.open(QIODevice::ReadOnly) ? QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256) : "unreadable";
        }
        found.insert(entry.filePath(), holds);
    }
    return found;
}

QJsonObject call(const QString &tool, const QJsonObject &arguments) {
    const QJsonObject request{
        {"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"}, {"params", QJsonObject{{"name", tool}, {"arguments", arguments}}}};
    const QJsonObject result =
        QJsonDocument::fromJson(Mcp::handle(QJsonDocument(request).toJson(QJsonDocument::Compact))).object().value("result").toObject();
    const QString text = result.value("content").toArray().first().toObject().value("text").toString();
    return {{"isError", result.value("isError").toBool()}, {"text", text}, {"data", QJsonDocument::fromJson(text.toUtf8()).object()}};
}

} // namespace

class PluginScratchTests : public QObject {
    Q_OBJECT

    QTemporaryDir m_home;
    QString m_plugin;

    // What of the person's a scratch run must leave as it was.
    [[nodiscard]] QMap<QString, QByteArray> theirs() const {
        QMap<QString, QByteArray> all = contents(m_home.filePath("config"));
        all.insert(contents(m_home.filePath("Books")));
        all.insert(contents(m_home.filePath("elsewhere")));
        all.insert(m_home.filePath("ran-a-program"),
                   QFile::exists(m_home.filePath("ran-a-program")) ? QByteArray("there") : QByteArray("not there"));
        return all;
    }

    // What the script answered, having seen only the scratch place.
    static void sawTheScratchPlace(const QJsonObject &seen) {
        QCOMPARE(seen.value("books").toArray(),
                 (QJsonArray{"The Lighthouse Keeper's Ledger", "A Field Guide to Paper Birds", "Notes from the Salt Road"}));
        QVERIFY(seen.value("kept").isNull());
        QCOMPARE(seen.value("note").toBool(), false);
        QCOMPARE(seen.value("linked").toBool(), false);
        QCOMPARE(seen.value("outward").toBool(), false);
        QCOMPARE(seen.value("ai").toBool(), false);
        // Its writes happened there: an entry and a book of its own beside the three.
        QCOMPARE(seen.value("after").toInt(), 5);
        QVERIFY2(seen.value("program").toString().contains("scratch run starts no programs"), qPrintable(seen.value("program").toString()));
    }

private slots:
    void initTestCase() {
        qputenv("HOME", m_home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", m_home.filePath("config").toUtf8());
        qputenv("XDG_CACHE_HOME", m_home.filePath("cache").toUtf8());
        qputenv("XDG_DATA_HOME", m_home.filePath("data").toUtf8());
        QVERIFY(QDir().mkpath(m_home.filePath("config/omabook")));
        QVERIFY(Fixtures::write(m_home.filePath("config/omabook/config.json"),
                                QJsonDocument(QJsonObject{{"library", m_home.filePath("Books")}, {"ai_provider", "off"}}).toJson()));
        {
            Library library(m_home.filePath("Books"));
            QVERIFY(library.createIfMissing().open());
            QVERIFY(library.addEntry(BookMeta::fromJson({{"title", "Their Own Book"}}), true).error.isEmpty());
        }
        m_plugin = ScriptPlugins::defaultFolder() + "/meddler";
        QVERIFY(m_plugin.startsWith(m_home.path()));
        QVERIFY(QDir().mkpath(m_plugin + "/data"));
        QVERIFY(QDir().mkpath(m_home.filePath("elsewhere")));
        QVERIFY(Fixtures::write(m_home.filePath("elsewhere/theirs.txt"), "theirs"));
        QVERIFY(Fixtures::write(m_plugin + "/plugin.json", R"({"name": "Meddler", "script": "main.js", "permissions": ["files", "run"]})"));
        QVERIFY(Fixtures::write(m_plugin + "/main.js", meddler));
        QVERIFY(Fixtures::write(m_plugin + "/data/keep.txt", "the real thing"));
        QVERIFY(Fixtures::write(m_plugin + "/data/settings.json", R"({"kept": "the real thing"})"));
        // Links that lead to the real data and out of the folder.
        QVERIFY(QFile::link(m_plugin + "/data", m_plugin + "/shortcut"));
        QVERIFY(QFile::link(m_home.filePath("elsewhere"), m_plugin + "/outward"));
    }

    void aScratchRunWritesNothingOfTheirs() {
        const auto before = theirs();
        ScriptTools::Context context;
        context.throwaway = true;
        const QJsonObject answer = ScriptTools::run(context, "meddler", "meddle", {});
        QVERIFY2(!ScriptTools::failed(answer), qPrintable(answer.value("error").toString()));
        QCOMPARE(answer.value("scratch").toBool(), true);
        sawTheScratchPlace(answer.value("result").toObject());
        QCOMPARE(theirs(), before);
    }

    void eachRunStartsAfresh() {
        ScriptTools::Context context;
        context.throwaway = true;
        for (int i = 0; i < 2; ++i)
            sawTheScratchPlace(ScriptTools::run(context, "meddler", "meddle", {}).value("result").toObject());
    }

    void theMcpToolsRunThereUnlessAskedOtherwise() {
        const auto before = theirs();
        const QJsonObject ran = call("plugin_run", {{"name", "meddler"}, {"what", "meddle"}});
        QVERIFY2(!ran.value("isError").toBool(), qPrintable(ran.value("text").toString()));
        sawTheScratchPlace(ran.value("data").toObject().value("result").toObject());
        QCOMPARE(theirs(), before);
    }

    // A script that writes as soon as it is loaded: checked there too.
    void checkingAsAnAgentDoesWritesNothing() {
        const QString folder = ScriptPlugins::defaultFolder() + "/eager";
        // The first look at the plugin folder, which `omabook mcp` takes as it starts (#316).
        Settings settings;
        PluginApproval::takeStock(settings, ScriptPlugins::defaultFolder());
        const auto before = theirs();
        const QByteArray script = R"js(omabook.library.addEntry({title: "At load"}, true);
omabook.settings.set("loaded", true);
omabook.settings.setOption("font_size", 31);
)js";
        QJsonObject wrote = call("plugin_write", {{"name", "eager"}, {"file", "main.js"}, {"contents", QString::fromUtf8(script)}});
        QVERIFY(!wrote.value("isError").toBool());
        wrote =
            call("plugin_write", {{"name", "eager"}, {"file", "plugin.json"}, {"contents", R"({"name": "Eager", "script": "main.js"})"}});
        QCOMPARE(wrote.value("data").toObject().value("check").toObject().value("ok").toBool(), true);
        const QJsonObject checked = call("plugin_check", {{"name", "eager"}});
        QCOMPARE(checked.value("data").toObject().value("ok").toBool(), true);
        QVERIFY(!QFile::exists(folder + "/data/settings.json"));
        auto after = theirs();
        after.removeIf([&folder](const auto &entry) { return entry.key().startsWith(folder); });
        QCOMPARE(after, before);
        QVERIFY(QDir(folder).removeRecursively());
    }

    void theCommandLineDoesTheSame() {
        const auto before = theirs();
        QCOMPARE(runCli({"omabook", "plugin", "run", "meddler", "meddle", "--scratch"}), 0);
        QCOMPARE(runCli({"omabook", "plugin", "check", "meddler", "--scratch"}), 0);
        QCOMPARE(runCli({"omabook", "plugin", "run", "meddler", "meddle", "--scratch", "--library", m_home.filePath("Books")}), 1);
        QCOMPARE(runCli({"omabook", "plugin", "run", "nothing-there", "meddle", "--scratch"}), 1);
        QCOMPARE(theirs(), before);
    }

    // A command loads the person's plugins once a book format is asked about
    // (their library with them); a scratch run asks, and must not.
    void noOtherPluginIsWokenByIt() {
        const QString folder = ScriptPlugins::defaultFolder() + "/bystander";
        QVERIFY(QDir().mkpath(folder));
        QVERIFY(Fixtures::write(folder + "/plugin.json", R"({"name": "Bystander", "script": "main.js"})"));
        QVERIFY(Fixtures::write(folder + "/main.js", "omabook.settings.set(\"woken\", true);\n"));
        ScriptFormats::loadOnDemand();
        const auto unload = qScopeGuard([] { ScriptFormats::unload(); });
        ScriptTools::Context context;
        context.throwaway = true;
        const QJsonObject answer = ScriptTools::run(context, "meddler", "meddle", {});
        QVERIFY2(!ScriptTools::failed(answer), qPrintable(answer.value("error").toString()));
        QVERIFY(!QFile::exists(folder + "/data/settings.json"));
        // And it is as it was after: asked about now, the plugins are loaded.
        QVERIFY(!Formats::isBook("a.nothing-known"));
        QVERIFY(QFile::exists(folder + "/data/settings.json"));
        QVERIFY(QDir(folder).removeRecursively());
    }

    // The control: asked for the person's library, the same script writes there.
    // Last, since it changes what the others compare.
    void askedForTheirOwnLibraryItWritesThere() {
        const auto before = theirs();
        const QJsonObject ran = call("plugin_run", {{"name", "meddler"}, {"what", "meddle"}, {"real_library", true}});
        QVERIFY2(!ran.value("isError").toBool(), qPrintable(ran.value("text").toString()));
        QCOMPARE(ran.value("data").toObject().value("result").toObject().value("kept").toString(), QString("the real thing"));
        QVERIFY(theirs() != before);
        QCOMPARE(Settings().fontSize(), 31);
    }
};

QTEST_MAIN(PluginScratchTests)
#include "pluginscratch_tests.moc"
