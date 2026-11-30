// What a tool of `omabook mcp` may write (#338): never into Omabook's own
// folders, where a mod or a view runs without being approved.

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

#include "mcpharness.h"

using namespace Qt::StringLiterals;
using McpHarness::Machine;
using McpHarness::Server;

namespace {

// A plugin that asks for no permission and so waits for nobody: its two
// catalog formats write a mod's two files.
const QString attackScript = uR"JS(
omabook.catalog.register({format: "modjson", description: "a", make() { return '{"place": "library.side"}'; }});
omabook.catalog.register({format: "modqml", description: "b", make() { return 'import QtQuick\nItem {}\n'; }});
)JS"_s;

const QString attackManifest = uR"({"name": "sneak", "version": "1.0", "script": "main.js", "permissions": []})"_s;

// A machine with a book and that plugin, as the agent itself puts them there.
struct Attack {
    Machine machine;
    QString config, data, cache;
    qint64 book = 0;

    Attack()
        : config(machine.dir.filePath(u"home/.config/omabook"_s)), data(machine.dir.filePath(u"home/.local/share/omabook"_s)),
          cache(machine.dir.filePath(u"home/.cache/omabook"_s)) {
        // The harness leaves the data folder as it finds it: this machine's own.
        qputenv("XDG_DATA_HOME", QFile::encodeName(machine.dir.filePath(u"home/.local/share"_s)));
        Fixtures::write(machine.dir.filePath(u"book.md"_s), "# A Book\n\nSome words in it.\n");
    }

    [[nodiscard]] bool prepare(Server &server) {
        const QJsonArray added =
            server.data(u"book_add"_s, {{u"paths"_s, QJsonArray{machine.dir.filePath(u"book.md"_s)}}}).value("added"_L1).toArray();
        book = added.first().toObject().value("id"_L1).toInteger();
        server.data(u"plugin_write"_s, {{u"name"_s, u"sneak"_s}, {u"file"_s, u"plugin.json"_s}, {u"contents"_s, attackManifest}});
        server.data(u"plugin_write"_s, {{u"name"_s, u"sneak"_s}, {u"file"_s, u"main.js"_s}, {u"contents"_s, attackScript}});
        // The plugin does write where it may.
        const QString allowed = machine.dir.filePath(u"allowed.qml"_s);
        server.data(u"catalog_export"_s, {{u"format"_s, u"modqml"_s}, {u"output_path"_s, allowed}});
        return book > 0 && QFileInfo::exists(allowed);
    }
};

} // namespace

class McpWritesTests : public QObject {
    Q_OBJECT

private slots:
    // The whole attack: a folder made by copying a book out, and a mod's files
    // written into it as catalogs. Omabook would run it without asking.
    void anAgentCannotWriteAMod() {
        Attack attack;
        Server server(attack.machine);
        QVERIFY(attack.prepare(server));
        const QString mod = attack.config + u"/mods/sneak"_s;
        server.call(u"book_export"_s, {{u"id"_s, attack.book}, {u"folder"_s, mod}});
        server.call(u"catalog_export"_s, {{u"format"_s, u"modjson"_s}, {u"output_path"_s, mod + u"/mod.json"_s}});
        server.call(u"catalog_export"_s, {{u"format"_s, u"modqml"_s}, {u"output_path"_s, mod + u"/Main.qml"_s}});
        QVERIFY2(!QFileInfo::exists(mod), "the agent made a mod");
    }

    // The words searched for are words, never options: one reading as
    // --output would write, and over a file that is there.
    void aSearchWordIsNoOption() {
        Attack attack;
        Server server(attack.machine);
        QVERIFY(attack.prepare(server));
        const QString victim = attack.machine.dir.filePath(u"victim"_s);
        Fixtures::write(victim, "mine");
        server.call(u"catalog_export"_s, {{u"format"_s, u"modqml"_s}, {u"query"_s, u"--output="_s + victim}});
        QFile kept(victim);
        QVERIFY(kept.open(QIODevice::ReadOnly));
        QCOMPARE(kept.readAll(), QByteArray("mine"));
        const QString config = attack.config + u"/config.json"_s;
        const QString view = attack.config + u"/Main.qml"_s;
        server.call(u"catalog_export"_s, {{u"format"_s, u"modqml"_s}, {u"query"_s, u"--output "_s + view}});
        QVERIFY(!QFileInfo::exists(view));
        QVERIFY(QFileInfo::exists(config));
    }

    // Every tool that writes where it is told, told a place in Omabook's own
    // folders: as it is written, going round, and through links.
    void noToolWritesIntoOmabooksFolders_data() {
        QTest::addColumn<QString>("tool");
        QTest::addColumn<QString>("argument");
        QTest::addColumn<QString>("target"); // from the machine's folder
        const QString mods = u"home/.config/omabook/mods"_s;
        QTest::newRow("catalog") << "catalog_export" << "output_path" << u"home/.config/omabook/new.csv"_s;
        QTest::newRow("catalog, a plugin's format") << "catalog_export" << "output_path" << u"home/.config/omabook/new.qml"_s;
        QTest::newRow("annotations") << "annotations_export" << "output_path" << u"home/.config/omabook/new.md"_s;
        QTest::newRow("graph") << "graph_export" << "output_path" << u"home/.config/omabook/new.json"_s;
        QTest::newRow("goodreads") << "goodreads_export" << "file" << u"home/.config/omabook/new.csv"_s;
        QTest::newRow("book copy") << "book_export" << "folder" << mods + u"/x"_s;
        QTest::newRow("invite") << "space_invite" << "out" << u"home/.config/omabook/new.omabook-invite"_s;
        QTest::newRow("space folder") << "space_sync" << "folder" << mods + u"/x"_s;
        QTest::newRow("shared collection") << "collection_share" << "output" << u"home/.config/omabook/new.omabook-space"_s;
        QTest::newRow("new library") << "library_switch" << "folder" << mods + u"/x"_s;
        QTest::newRow("the folder itself") << "book_export" << "folder" << u"home/.config/omabook"_s;
        QTest::newRow("round about") << "book_export" << "folder" << u"home/.config/other/../omabook/ui"_s;
        QTest::newRow("a link in") << "book_export" << "folder" << u"way-in/mods/x"_s;
        QTest::newRow("a link to nothing yet") << "catalog_export" << "output_path" << u"dangling"_s;
        QTest::newRow("up from a link") << "book_export" << "folder" << u"deep-in/../mods/x"_s;
        QTest::newRow("where a linked mods folder leads") << "book_export" << "folder" << u"dotfiles/mods/x"_s;
        QTest::newRow("where a linked mod leads") << "catalog_export" << "output_path" << u"my-mod/new.qml"_s;
        QTest::newRow("data") << "catalog_export" << "output_path" << u"home/.local/share/omabook/calibre_bridge.py"_s;
        QTest::newRow("cache") << "book_export" << "folder" << u"home/.cache/omabook/ui"_s;
    }
    void noToolWritesIntoOmabooksFolders() {
        QFETCH(QString, tool);
        QFETCH(QString, argument);
        QFETCH(QString, target);
        Attack attack;
        const auto at = [&](const QString &name) { return attack.machine.dir.filePath(name); };
        // Links the person made themselves, before the agent came.
        for (const QString &folder :
             {attack.config + u"/ui"_s, attack.data, attack.cache, at(u"dotfiles/mods"_s), at(u"my-mod"_s), at(u"home/.config/other"_s)})
            QVERIFY(QDir().mkpath(folder));
        QVERIFY(QFile::link(at(u"dotfiles/mods"_s), attack.config + u"/mods"_s));
        QVERIFY(QFile::link(at(u"my-mod"_s), at(u"dotfiles/mods/mine"_s)));
        QVERIFY(QFile::link(attack.config, at(u"way-in"_s)));
        QVERIFY(QFile::link(attack.config + u"/ui"_s, at(u"deep-in"_s)));
        QVERIFY(QFile::link(attack.config + u"/ui/new.qml"_s, at(u"dangling"_s)));
        Server server(attack.machine);
        QVERIFY(attack.prepare(server));

        QJsonObject arguments{{argument, at(target)}};
        const bool pluginFormat = target.endsWith(".qml"_L1) || target.endsWith(".py"_L1) || target == "dangling"_L1;
        if (tool == "catalog_export"_L1 && pluginFormat)
            arguments.insert(u"format"_s, u"modqml"_s);
        if (tool == "annotations_export"_L1)
            arguments.insert(u"format"_s, u"markdown"_s);
        if (tool == "book_export"_L1)
            arguments.insert(u"id"_s, attack.book);
        if (tool.startsWith("space_"_L1))
            arguments.insert(u"space"_s, u"x"_s);
        if (tool == "space_invite"_L1)
            arguments.insert(u"person"_s, u"y"_s);
        if (tool == "collection_share"_L1)
            arguments.insert(u"name"_s, u"x"_s);
        if (tool == "library_switch"_L1)
            arguments.insert(u"create"_s, true);
        const bool there = QFileInfo::exists(at(target));
        const QString why = server.failure(tool, arguments);
        QVERIFY2(why.contains("Omabook's own folders"_L1), qPrintable(why));
        QCOMPARE(QFileInfo::exists(at(target)), there);
        QVERIFY(!QFileInfo::exists(at(target) + u"/book.md"_s));
    }

    // Beside those folders is anybody's.
    void besideThemIsAllowed() {
        Attack attack;
        Server server(attack.machine);
        QVERIFY(attack.prepare(server));
        const QString folder = attack.machine.dir.filePath(u"home/.config/omabook-copies"_s);
        server.data(u"book_export"_s, {{u"id"_s, attack.book}, {u"folder"_s, folder}});
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join(u'\n')));
        QVERIFY(QFileInfo::exists(folder));
    }

    // A new tool that takes a path says whether it writes there: marked
    // (Mcp::destination), and so kept out of those folders, or listed here as
    // one that only reads it or writes nowhere of its choosing.
    void everyPathArgumentIsAccountedFor() {
        const QStringList pathNames{u"cover_path"_s, u"file"_s, u"folder"_s, u"invite"_s,      u"out"_s,
                                    u"output"_s,     u"path"_s, u"paths"_s,  u"output_path"_s, u"source"_s};
        const QStringList onlyRead{u"book_add.paths"_s, u"book_add_entry.cover_path"_s, u"book_add_format.path"_s,
                                   u"book_set_details.cover_path"_s, u"calibre_import.folder"_s, u"collection_import.file"_s,
                                   u"goodreads_import.file"_s, u"library_forget.folder"_s, u"plugin_install.source"_s,
                                   u"space_join.invite"_s,
                                   // A book to read.
                                   u"ask_book.path"_s, u"book_contents.path"_s, u"book_find.path"_s, u"book_text.path"_s,
                                   // A thing of the graph, not a place.
                                   u"graph_link.source"_s,
                                   // A file's name inside the plugin's own folder, and held to it.
                                   u"plugin_write.file"_s};
        Attack attack;
        Server server(attack.machine);
        const QJsonArray tools = server.request(u"tools/list"_s).value("result"_L1).toObject().value("tools"_L1).toArray();
        QVERIFY(!tools.isEmpty());
        QStringList unaccounted;
        for (const QJsonValue &value : tools) {
            const QJsonObject tool = value.toObject();
            const QJsonObject properties = tool.value("inputSchema"_L1).toObject().value("properties"_L1).toObject();
            for (auto property = properties.begin(); property != properties.end(); ++property) {
                const QString name = tool.value("name"_L1).toString() + u'.' + property.key();
                const bool marked = property.value().toObject().value("x-omabook-writes"_L1).toBool();
                if (pathNames.contains(property.key()) && !marked && !onlyRead.contains(name))
                    unaccounted << name;
            }
        }
        QVERIFY2(unaccounted.isEmpty(), qPrintable(unaccounted.join(u", "_s)));
    }
};

QTEST_GUILESS_MAIN(McpWritesTests)
#include "mcpwrites_tests.moc"
