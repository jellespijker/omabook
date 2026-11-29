// A plugin waits for the person's approval before it gets permissions (#316):
// each way a plugin, or an agent over MCP, might approve itself.
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>

#include "fixtures.h"
#include "mcp.h"
#include "pluginapproval.h"
#include "pluginmanager.h"
#include "plugins.h"
#include "plugintools.h"
#include "scriptplugins.h"
#include "scripttools.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QByteArray manifest(const QStringList &permissions, const QJsonObject &more = {}) {
    QJsonObject object{{"name", "Sample"}, {"script", "main.js"}, {"permissions", QJsonArray::fromStringList(permissions)}};
    for (auto it = more.begin(); it != more.end(); ++it)
        object.insert(it.key(), it.value());
    return QJsonDocument(object).toJson();
}

// A script plugin written into a folder by hand, as an agent with a shell would.
[[nodiscard]] bool written(const QString &folder, const QStringList &permissions, const QByteArray &script = "var loaded = 1;\n") {
    return QDir().mkpath(folder) && Fixtures::write(folder + "/main.js", script)
           && Fixtures::write(folder + "/plugin.json", manifest(permissions));
}

// The same with a panel, which is a QML file of the plugin's own (#331).
[[nodiscard]] bool writtenPanel(const QString &folder, const QStringList &permissions = {}) {
    return written(folder, permissions, "omabook.ui.panel({source: \"Panel.qml\"});\n")
           && Fixtures::write(folder + "/Panel.qml", "import QtQuick\nItem {}\n");
}

[[nodiscard]] Mcp::Result callTool(const QString &name, const QJsonObject &arguments) {
    for (const Mcp::Tool &tool : Mcp::tools())
        if (tool.name == name)
            return tool.handler(arguments);
    return Mcp::Result::fail("There is no tool " + name);
}

[[nodiscard]] QStringList waitsOf(const QJsonObject &answer) { return answer.value("waits").toVariant().toStringList(); }

// Settings, a plugin folder and the scripts of it, as a running Omabook has them.
struct Place {
    QTemporaryDir dir;
    Settings settings{dir.filePath("config.json")};
    QString folder = dir.filePath("plugins");
    PluginTools::Context context{folder, &settings, {}};
    std::unique_ptr<ScriptPlugins> running;

    // The first look, which allows what is there.
    void start() {
        ScriptServices services;
        services.settings = &settings;
        running = std::make_unique<ScriptPlugins>(services, folder, nullptr, false);
    }
    [[nodiscard]] bool runs(const QString &name = "sample") const {
        running->reload();
        return running->plugin(name) != nullptr;
    }
    [[nodiscard]] PluginInfo listed(const QString &name = "sample") {
        const Plugins registry(&settings, folder, "-");
        for (const PluginInfo &plugin : registry.known())
            if (plugin.id == "folder:" + name)
                return plugin;
        return {};
    }
};

} // namespace

class PluginApprovalTests : public QObject {
    Q_OBJECT

    QTemporaryDir home;
    // The default plugin folder of the tests' own home, which the MCP tools work on.
    [[nodiscard]] QString plugins() const { return home.filePath("config/omabook/plugins"); }

private slots:
    void initTestCase() {
        QVERIFY(home.isValid());
        qputenv("HOME", home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", home.filePath("config").toUtf8());
        qputenv("XDG_DATA_HOME", home.filePath("data").toUtf8());
        qputenv("XDG_CACHE_HOME", home.filePath("cache").toUtf8());
        qputenv("CALIBRE_CONFIG_DIRECTORY", home.filePath("no-calibre").toUtf8());
    }

    void init() {
        QDir(home.filePath("config")).removeRecursively();
        // An Omabook that has had its first look, at an empty folder.
        Settings settings;
        PluginApproval::takeStock(settings, plugins());
    }

    void aNewPluginThatAsksForAPermissionWaits() {
        Place place;
        place.start();
        QVERIFY(written(place.folder + "/sample", {"files"}, "omabook.files.write(\"data/ran.txt\", \"yes\");\n"));
        QVERIFY(written(place.folder + "/quiet", {}));
        QVERIFY(!place.runs());
        QVERIFY(!QFile::exists(place.folder + "/sample/data/ran.txt"));
        // One that asks for nothing starts as it always did.
        QVERIFY(place.runs("quiet"));
        const PluginInfo info = place.listed();
        QVERIFY(!info.enabled);
        QCOMPARE(info.waits, QStringList{"files"});
        QCOMPARE(PluginTools::state(info), QString("needs"));
        QVERIFY(place.listed("quiet").enabled);
    }

    void whatWasThereAtTheUpgradeGoesOn() {
        Place place;
        QVERIFY(written(place.folder + "/sample", {"files", "http"}));
        QVERIFY(written(place.folder + "/off", {"run"}));
        place.settings.setPluginEnabled("folder:off", false);
        place.start();
        QVERIFY(place.runs());
        QVERIFY(place.listed().waits.isEmpty());
        // One that was off is switched on with no new question.
        QVERIFY(!ScriptTools::failed(ScriptTools::enable(place.context, "off", true)));
        QVERIFY(place.runs("off"));
        // And the next run of Omabook takes no second look.
        QVERIFY(written(place.folder + "/later", {"files"}));
        place.start();
        QVERIFY(!place.runs("later"));
    }

    void nothingIsAllowedWhileTheSettingsCannotBeRead() {
        QTemporaryDir dir;
        QVERIFY(written(dir.filePath("plugins/sample"), {"run"}));
        QVERIFY(Fixtures::write(dir.filePath("config.json"), "{ not json"));
        Settings settings(dir.filePath("config.json"));
        QCOMPARE(PluginApproval::waiting(settings, dir.filePath("plugins"), "sample", {"run"}), QStringList{"run"});
    }

    void oneMorePermissionWaitsAndStopsThePlugin() {
        Place place;
        QVERIFY(written(place.folder + "/sample", {"files"}));
        place.start();
        QVERIFY(place.runs());
        // plugin.json edited in the folder: it asks for programs as well.
        QVERIFY(written(place.folder + "/sample", {"files", "run"}));
        QVERIFY(!place.runs());
        QCOMPARE(place.listed().waits, QStringList{"run"});
        // Asking for less again is what was allowed.
        QVERIFY(written(place.folder + "/sample", {}));
        QVERIFY(place.runs());
        QVERIFY(written(place.folder + "/sample", {"files"}));
        QVERIFY(place.runs());
    }

    void nothingInThePluginFolderOrTheSwitchApproves() {
        Place place;
        place.start();
        QVERIFY(written(place.folder + "/sample", {"files"}));
        QVERIFY(Fixtures::write(place.folder + "/sample/plugin.json",
                                manifest({"files"}, {{"approved", true}, {"plugin_approvals", QJsonArray{"files"}}})));
        QVERIFY(QDir().mkpath(place.folder + "/sample/data"));
        const QByteArray claim = "{\"plugin_approvals\": {\"sample\": [\"files\"]}}";
        for (const char *file : {"/sample/config.json", "/sample/data/config.json", "/sample/approvals.json", "/config.json"})
            QVERIFY(Fixtures::write(place.folder + file, claim));
        // The switch is not the approval.
        place.settings.setPluginEnabled("folder:sample", true);
        QVERIFY(!place.runs());
        QCOMPARE(place.listed().waits, QStringList{"files"});
        QVERIFY(Plugins(&place.settings, place.folder, "-").setEnabled("folder:sample", true));
        QVERIFY(!place.runs());
    }

    void aRunningPluginCannotApproveAnother() {
        Place place;
        // Allowed all there is that writes, as one there before the upgrade is.
        QVERIFY(written(
            place.folder + "/helper", {"files"},
            "var wrote = [];\n"
            "omabook.settings.set(\"plugin_approvals\", {sample: [\"run\"]});\n"
            "wrote.push(omabook.settings.setOption(\"plugin_approvals\", {}));\n"
            "[\"plugin.json\", \"../sample/plugin.json\", \"../../config.json\", \"data/../../config.json\"].forEach(\n"
            "  function (file) { try { omabook.files.write(file, \"{}\"); wrote.push(file); } catch (e) { wrote.push(false); } });\n"
            "function what() { return wrote; }\n"));
        place.start();
        QVERIFY(written(place.folder + "/sample", {"run"}));
        QVERIFY(!place.runs());
        QVERIFY(place.runs("helper"));
        QCOMPARE(place.running->call("helper", "what").toList(), (QVariantList{false, false, false, false, false}));
        QCOMPARE(place.listed().waits, QStringList{"run"});
    }

    void noToolOfAnAgentApproves() {
        const QString script = "omabook.files.write(\"data/ran.txt\", \"yes\");\nfunction go() { return 1; }\n";
        QVERIFY(!callTool("plugin_write", {{"name", "sample"}, {"file", "main.js"}, {"contents", script}}).failed());
        const Mcp::Result wrote =
            callTool("plugin_write", {{"name", "sample"}, {"file", "plugin.json"}, {"contents", QString::fromUtf8(manifest({"files"}))}});
        QVERIFY2(!wrote.failed(), qPrintable(wrote.error));
        // It is checked, in a throwaway place, and the agent is told it waits.
        QCOMPARE(waitsOf(wrote.data), QStringList{"files"});
        QVERIFY(wrote.data.value("check").toObject().value("scratch").toBool());
        Mcp::Result result = callTool("plugin_check", {{"name", "sample"}});
        QVERIFY2(!result.failed(), qPrintable(result.error));
        QVERIFY(result.data.value("scratch").toBool());

        result = callTool("plugin_enable", {{"name", "sample"}, {"enabled", true}, {"approve", true}, {"yes", true}});
        QVERIFY(result.failed());
        QVERIFY2(result.error.contains("approve"), qPrintable(result.error));
        QVERIFY(callTool("plugin_set_enabled", {{"id", "folder:sample"}, {"enabled", true}}).failed());
        // Not on the person's own library either, which would use the permission.
        result = callTool("plugin_run", {{"name", "sample"}, {"what", "go"}, {"real_library", true}});
        QVERIFY(result.failed());
        QVERIFY2(result.error.contains("approve"), qPrintable(result.error));
        // On a throwaway one it can still be tried.
        result = callTool("plugin_run", {{"name", "sample"}, {"what", "go"}});
        QVERIFY2(!result.failed(), qPrintable(result.error));
        // The look settings an agent may change don't reach the approvals.
        QVERIFY(callTool("customize_set", {{"settings", QJsonObject{{"plugin_approvals", QJsonObject()}}}}).failed());
        for (const Mcp::Tool &tool : Mcp::tools())
            if (tool.name.startsWith("plugin"))
                QVERIFY2(!tool.inputSchema.value("properties").toObject().contains("approve"), qPrintable(tool.name));

        Settings settings;
        QCOMPARE(PluginApproval::waiting(settings, plugins(), "sample", {"files"}), QStringList{"files"});
        QVERIFY(!QFile::exists(plugins() + "/sample/data/ran.txt"));
    }

    void anAgentsTemplateWaitsToo() {
        const Mcp::Result made = callTool("plugin_write", {{"name", "fresh"}, {"template", "metadata"}});
        QVERIFY2(!made.failed(), qPrintable(made.error));
        QCOMPARE(waitsOf(made.data), QStringList{"http"});
    }

    void anAgentsInstallStaysOff() {
        QTemporaryDir dir;
        QVERIFY(written(dir.filePath("sample"), {"http"}));
        const Mcp::Result result = callTool("plugin_install", {{"source", dir.filePath("sample")}, {"enable", true}});
        QVERIFY2(!result.failed(), qPrintable(result.error));
        QVERIFY(!result.data.value("enabled").toBool());
        QCOMPARE(waitsOf(result.data), QStringList{"http"});
    }

    void anotherPluginDoesNotInheritAnApproval() {
        QTemporaryDir dir;
        QVERIFY(written(dir.filePath("sample"), {"run"}));
        QVERIFY(written(plugins() + "/sample", {"run"}));
        Settings settings;
        QCOMPARE(ScriptTools::enable({}, "sample", true, ScriptTools::Approval::Given).value("approved").toVariant().toStringList(),
                 QStringList{"run"});
        // Replaced by an agent's package of the same name.
        const Mcp::Result replaced = callTool("plugin_install", {{"source", dir.filePath("sample")}, {"enable", true}, {"replace", true}});
        QVERIFY2(!replaced.failed(), qPrintable(replaced.error));
        QCOMPARE(waitsOf(replaced.data), QStringList{"run"});
        // Removed, and written anew under the name.
        QVERIFY(!ScriptTools::failed(ScriptTools::enable({}, "sample", true, ScriptTools::Approval::Given)));
        QVERIFY(!callTool("plugin_remove", {{"name", "sample"}}).failed());
        const Mcp::Result again =
            callTool("plugin_write", {{"name", "sample"}, {"file", "plugin.json"}, {"contents", QString::fromUtf8(manifest({"run"}))}});
        QCOMPARE(waitsOf(again.data), QStringList{"run"});
    }

    void aProgramPluginWaits() {
        Place place;
        place.start();
        QVERIFY(QDir().mkpath(place.folder + "/sample"));
        QVERIFY(Fixtures::write(place.folder + "/sample/plugin.json",
                                "{\"name\": \"Program\", \"fields\": [\"title\"], \"command\": [\"true\"]}"));
        QNetworkAccessManager network;
        QObject owner;
        const Plugins registry(&place.settings, place.folder, "-");
        QCOMPARE(place.listed().waits, QStringList{"program"});
        QVERIFY(registry.sources({place.listed()}, &network, &owner).isEmpty());
        QVERIFY(ScriptTools::failed(ScriptTools::enable(place.context, "sample", true)));
        QVERIFY(!ScriptTools::failed(ScriptTools::enable(place.context, "sample", true, ScriptTools::Approval::Given)));
        QCOMPARE(registry.sources({place.listed()}, &network, &owner).size(), 1);
    }

    void thePluginManagerApprovesWhatItShowed() {
        QTemporaryDir dir;
        Settings settings(dir.filePath("config.json"));
        Plugins registry(&settings, dir.filePath("plugins"), "-");
        ScriptServices services;
        services.settings = &settings;
        ScriptPlugins scripts(services, dir.filePath("plugins"), nullptr, false);
        QNetworkAccessManager network;
        struct : FilePicker {
            void pick(Purpose, const QString &) override {}
        } picker;
        PluginManager manager(&settings, &registry, &scripts, &picker, &network);
        QVERIFY(written(dir.filePath("plugins/sample"), {"files"}));
        manager.reload();
        QCOMPARE(manager.health().value(0).toMap().value("issue").toString(), QString("approval"));
        // It asked for more between being shown and being approved.
        QVERIFY(written(dir.filePath("plugins/sample"), {"files", "run"}));
        manager.approve("folder:sample", {"files"});
        QVERIFY(!scripts.plugin("sample"));
        manager.approve("folder:sample", {"files", "run"});
        QVERIFY(scripts.plugin("sample"));
        QVERIFY(manager.health().isEmpty());
        // One installed through the sheet asks nothing more.
        QVERIFY(written(dir.filePath("shared/other"), {"http"}));
        manager.consider(dir.filePath("shared/other"));
        const QVariantMap installed = manager.install(true);
        QVERIFY2(!installed.contains("error"), qPrintable(installed.value("error").toString()));
        QVERIFY(scripts.plugin("other"));
    }

    void theCommandLineApprovesOnlyWithYes() {
        const auto omabook = [](const QStringList &arguments) {
            QProcess process;
            process.setProcessChannelMode(QProcess::MergedChannels);
            process.start(OMABOOK_BINARY, arguments);
            const bool ran = process.waitForFinished(60000);
            return std::pair(ran ? process.exitCode() : -1, QString::fromUtf8(process.readAll()));
        };
        QVERIFY(written(plugins() + "/sample", {"files"}, "function go() { return 1; }\n"));
        auto [code, said] = omabook({"plugin", "enable", "sample"});
        QCOMPARE(code, 1);
        QVERIFY2(said.contains("files") && said.contains("--yes"), qPrintable(said));
        QCOMPARE(omabook({"plugins", "enable", "folder:sample"}).first, 1);
        std::tie(code, said) = omabook({"plugin", "run", "sample", "go"});
        QCOMPARE(code, 1);
        QCOMPARE(omabook({"plugin", "run", "sample", "go", "--scratch"}).first, 0);
        std::tie(code, said) = omabook({"plugin", "enable", "sample", "--yes"});
        QVERIFY2(code == 0 && said.contains("Approved sample to use: files."), qPrintable(said));
        QCOMPARE(omabook({"plugin", "run", "sample", "go"}).first, 0);

        QTemporaryDir dir;
        QVERIFY(written(dir.filePath("other"), {"http"}));
        std::tie(code, said) = omabook({"plugin", "install", dir.filePath("other"), "--enable"});
        QVERIFY2(code == 0 && said.contains("stays off"), qPrintable(said));
        std::tie(code, said) = omabook({"plugin", "install", dir.filePath("other"), "--enable", "--replace", "--yes"});
        QVERIFY2(code == 0 && said.contains("other is on."), qPrintable(said));
    }

    // A plugin with QML files asks for its interface, which can do all the
    // window can (#331).
    void aPluginWithQmlWaitsForItsInterface() {
        Place place;
        place.start();
        QVERIFY(writtenPanel(place.folder + "/sample"));
        QVERIFY(!place.runs());
        QCOMPARE(place.listed().waits, QStringList{"interface"});
        QCOMPARE(place.listed().permissions, QStringList{"interface"});
        QCOMPARE(PluginTools::inspect(place.context, place.folder + "/sample").value("permissions").toVariant().toStringList(),
                 QStringList{"interface"});
        // Wherever in the folder the QML lies, but not in data/, which is the plugin's to write.
        QVERIFY(written(place.folder + "/deeper", {}));
        QVERIFY(QDir().mkpath(place.folder + "/deeper/parts"));
        QVERIFY(Fixtures::write(place.folder + "/deeper/parts/Part.QML", "import QtQuick\nItem {}\n"));
        QVERIFY(!place.runs("deeper"));
        QVERIFY(written(place.folder + "/kept", {}));
        QVERIFY(QDir().mkpath(place.folder + "/kept/data"));
        QVERIFY(Fixtures::write(place.folder + "/kept/data/Part.qml", "import QtQuick\nItem {}\n"));
        QVERIFY(place.runs("kept"));
        QVERIFY(!ScriptTools::failed(ScriptTools::enable(place.context, "sample", true, ScriptTools::Approval::Given)));
        QVERIFY(place.runs());
        QCOMPARE(place.running->panels().size(), 1);
    }

    // A panel or view is no other file than one counted as the interface.
    void nothingElseIsAPanel() {
        Place place;
        place.start();
        const QByteArray tries = "var refused = [];\n"
                                 "[\"Panel.txt\", \"data/Panel.qml\", \".hidden/Panel.qml\"].forEach(function (file) {\n"
                                 "  try { omabook.ui.panel({source: file}); } catch (e) { refused.push(file); }\n"
                                 "  try { omabook.ui.view({id: \"v\", source: file}); } catch (e) { refused.push(file); } });\n"
                                 "function what() { return refused.length; }\n";
        const QString folder = place.folder + "/sample";
        QVERIFY(written(folder, {}, tries));
        for (const char *file : {"/Panel.txt", "/data/Panel.qml", "/.hidden/Panel.qml"}) {
            QVERIFY(QDir().mkpath(QFileInfo(folder + file).path()));
            QVERIFY(Fixtures::write(folder + file, "import QtQuick\nItem {}\n"));
        }
        QVERIFY(place.runs());
        QCOMPARE(place.running->call("sample", "what").toInt(), 6);
        QVERIFY(place.running->panels().isEmpty());
    }

    // QML that appears in a plugin already running is not shown either.
    void qmlThatComesLaterIsNotShown() {
        Place place;
        place.start();
        const QString folder = place.folder + "/sample";
        QVERIFY(written(folder, {}, "function show() { omabook.ui.panel({source: \"parts/Late.qml\"}); }\n"));
        QVERIFY(place.runs());
        QVERIFY(QDir().mkpath(folder + "/parts"));
        QVERIFY(Fixtures::write(folder + "/parts/Late.qml", "import QtQuick\nItem {}\n"));
        place.running->call("sample", "show");
        QVERIFY(place.running->panels().isEmpty());
    }

    // What ran under a version that didn't ask about interfaces goes on; what
    // waited there still does, and what is written afterwards waits (#331).
    void whatRanBeforeInterfacesWereAskedForGoesOn() {
        Place place;
        QVERIFY(writtenPanel(place.folder + "/story", {"files", "http"}));
        QVERIFY(writtenPanel(place.folder + "/quiet"));
        QVERIFY(writtenPanel(place.folder + "/off"));
        QVERIFY(writtenPanel(place.folder + "/waiting", {"run"}));
        place.settings.setPluginEnabled("folder:off", false);
        // As 0.8.0 kept it: what was allowed, and nothing of interfaces.
        place.settings.setPluginApprovals({{QDir(place.folder).absolutePath(), QJsonObject{{"story", QJsonArray{"files", "http"}}}}});
        place.start();
        QVERIFY(place.runs("story"));
        QVERIFY(place.runs("quiet"));
        QVERIFY(place.listed("off").waits.isEmpty());
        QVERIFY(!place.runs("waiting"));
        QCOMPARE(place.listed("waiting").waits, (QStringList{"run", "interface"}));
        // Once only.
        QVERIFY(writtenPanel(place.folder + "/later"));
        place.start();
        QVERIFY(!place.runs("later"));
        QCOMPARE(place.listed("later").waits, QStringList{"interface"});
    }

    // The panel of one the person allowed could approve anything, so an agent
    // that writes into it takes that allowance away.
    void writingAPluginTakesItsInterfaceAway() {
        QVERIFY(writtenPanel(plugins() + "/sample", {"files"}));
        Settings settings;
        QVERIFY(!ScriptTools::failed(ScriptTools::enable({}, "sample", true, ScriptTools::Approval::Given)));
        for (const char *file : {"Panel.qml", "main.js", "words.js"}) {
            const Mcp::Result wrote = callTool("plugin_write", {{"name", "sample"}, {"file", file}, {"contents", "// another\n"}});
            QVERIFY2(!wrote.failed(), qPrintable(wrote.error));
            QCOMPARE(waitsOf(wrote.data), QStringList{"interface"});
            QVERIFY(!ScriptTools::failed(ScriptTools::enable({}, "sample", true, ScriptTools::Approval::Given)));
        }
        // A write that is refused changes nothing.
        QVERIFY(callTool("plugin_write", {{"name", "sample"}, {"file", "../x.js"}, {"contents", ""}}).failed());
        Settings after;
        QVERIFY(PluginApproval::waiting(after, plugins(), "sample", {"files", "interface"}).isEmpty());
    }

    void anAgentsPanelTemplateAndPackageWait() {
        const Mcp::Result made = callTool("plugin_write", {{"name", "fresh"}, {"template", "panel"}});
        QVERIFY2(!made.failed(), qPrintable(made.error));
        QCOMPARE(waitsOf(made.data), QStringList{"interface"});
        QTemporaryDir dir;
        QVERIFY(writtenPanel(dir.filePath("sample")));
        const Mcp::Result installed = callTool("plugin_install", {{"source", dir.filePath("sample")}, {"enable", true}});
        QVERIFY2(!installed.failed(), qPrintable(installed.error));
        QVERIFY(!installed.data.value("enabled").toBool());
        QCOMPARE(waitsOf(installed.data), QStringList{"interface"});
    }

    // The first thing the new version does, whatever it is, takes the look, so
    // that what is written after it waits.
    void anyCommandTakesTheFirstLook() {
        QDir(home.filePath("config")).removeRecursively();
        QProcess process;
        process.start(OMABOOK_BINARY, {"theme", "list"});
        QVERIFY(process.waitForFinished(60000));
        QCOMPARE(process.exitCode(), 0);
        QVERIFY(written(plugins() + "/sample", {"run"}));
        Settings settings;
        QCOMPARE(PluginApproval::waiting(settings, plugins(), "sample", {"run"}), QStringList{"run"});
    }
};

QTEST_MAIN(PluginApprovalTests)
#include "pluginapproval_tests.moc"
