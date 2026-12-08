// What a tool of `omabook mcp` may write: never into Omabook's own folders,
// where a mod or a view runs without being approved (#338), and else only a new
// file or into a folder, in the home or the temporary folder, in nothing
// hidden, where what is written could run too (#346).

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

// A call of `tool` that writes at `place`, with whatever else the tool asks for.
[[nodiscard]] QJsonObject argumentsFor(const Attack &attack, const QString &tool, const QString &argument, const QString &place) {
    QJsonObject arguments{{argument, place}};
    if (tool == "catalog_export"_L1 && place.endsWith(".qml"_L1))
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
    return arguments;
}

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

        QJsonObject arguments = argumentsFor(attack, tool, argument, at(target));
        if (target.endsWith(".py"_L1) || target == "dangling"_L1)
            arguments.insert(u"format"_s, u"modqml"_s);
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
        const QString folder = attack.machine.dir.filePath(u"home/omabook-copies"_s);
        server.data(u"book_export"_s, {{u"id"_s, attack.book}, {u"folder"_s, folder}});
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join(u'\n')));
        QVERIFY(QFileInfo::exists(folder));
    }

    // Where something runs what it finds, where a file is there already, and
    // beyond the home and temporary folders (#346): refused in words that say
    // what is allowed, and nothing is made or written over.
    void noToolWritesElsewhere_data() {
        QTest::addColumn<QString>("tool");
        QTest::addColumn<QString>("argument");
        QTest::addColumn<QString>("target"); // from the machine's folder, or "~/…" as it is
        QTest::addColumn<QString>("why");
        const QString hidden = u"hidden"_s;
        const QString there = u"already a file"_s;
        const QString autostart = u"home/.config/autostart/evil.desktop"_s;
        QTest::newRow("autostart") << "catalog_export" << "output_path" << autostart << hidden;
        QTest::newRow("autostart, a plugin's format") << "catalog_export" << "output_path" << autostart + u".qml"_s << hidden;
        QTest::newRow("a systemd user unit") << "annotations_export" << "output_path" << u"home/.config/systemd/user/evil.service"_s
                                             << hidden;
        QTest::newRow("a systemd unit's folder") << "book_export" << "folder" << u"home/.config/systemd/user"_s << hidden;
        QTest::newRow("a shell start file") << "graph_export" << "output_path" << u"home/.zshrc"_s << hidden;
        QTest::newRow("a shell start file that is there") << "annotations_export" << "output_path" << u"home/.bashrc"_s << hidden;
        QTest::newRow("a shell start file, from home") << "goodreads_export" << "file" << u"~/.profile"_s << hidden;
        QTest::newRow("a hidden folder deeper") << "book_export" << "folder" << u"home/Documents/.git/hooks"_s << hidden;
        QTest::newRow("round about") << "catalog_export" << "output_path" << u"home/Documents/../.config/autostart/x.desktop"_s << hidden;
        QTest::newRow("a link into it") << "book_export" << "folder" << u"home/Documents/way/new"_s << hidden;
        QTest::newRow("through a hidden link") << "catalog_export" << "output_path" << u"home/.local/bin/evil"_s << hidden;
        QTest::newRow("where a hidden link leads") << "catalog_export" << "output_path" << u"home/dotfiles/bin/evil"_s << hidden;
        QTest::newRow("where linked units lead") << "catalog_export" << "output_path" << u"home/dotfiles/units/evil.service"_s << hidden;
        QTest::newRow("over annotations") << "annotations_export" << "output_path" << u"home/Documents/notes.md"_s << there;
        QTest::newRow("over a graph") << "graph_export" << "output_path" << u"home/Documents/notes.md"_s << there;
        QTest::newRow("over a catalog") << "catalog_export" << "output_path" << u"home/Documents/notes.md"_s << there;
        QTest::newRow("over a Goodreads file") << "goodreads_export" << "file" << u"home/Documents/notes.md"_s << there;
        QTest::newRow("over a shared collection") << "collection_share" << "output" << u"home/Documents/notes.md"_s << there;
        QTest::newRow("over an invite") << "space_invite" << "out" << u"home/Documents/notes.md"_s << there;
        QTest::newRow("through a link to a file") << "graph_export" << "output_path" << u"home/Documents/latest"_s << there;
        QTest::newRow("a link to nothing") << "graph_export" << "output_path" << u"home/Documents/dangling"_s << there;
        QTest::newRow("a file as a folder") << "book_export" << "folder" << u"home/Documents/notes.md"_s << there;
        QTest::newRow("invite") << "space_invite" << "out" << u"home/.config/autostart"_s << hidden;
        QTest::newRow("shared collection") << "collection_share" << "output" << u"home/.x.omabook-space"_s << hidden;
        QTest::newRow("space folder") << "space_sync" << "folder" << u"home/.config/autostart"_s << hidden;
        QTest::newRow("new library") << "library_switch" << "folder" << u"home/.config/autostart"_s << hidden;
    }
    void noToolWritesElsewhere() {
        QFETCH(QString, tool);
        QFETCH(QString, argument);
        QFETCH(QString, target);
        QFETCH(QString, why);
        Attack attack;
        const auto at = [&](const QString &name) { return attack.machine.dir.filePath(name); };
        for (const QString &folder : {u"home/Documents"_s, u"home/.config/autostart"_s, u"home/.local"_s, u"home/dotfiles/bin"_s,
                                      u"home/dotfiles/units"_s, u"home/.config/systemd"_s})
            QVERIFY(QDir().mkpath(at(folder)));
        Fixtures::write(at(u"home/Documents/notes.md"_s), "mine");
        Fixtures::write(at(u"home/.bashrc"_s), "mine");
        // Links the person made themselves, as a keeper of dotfiles does.
        QVERIFY(QFile::link(at(u"home/.config/autostart"_s), at(u"home/Documents/way"_s)));
        QVERIFY(QFile::link(at(u"home/Documents/notes.md"_s), at(u"home/Documents/latest"_s)));
        QVERIFY(QFile::link(at(u"home/Documents/nothing"_s), at(u"home/Documents/dangling"_s)));
        QVERIFY(QFile::link(at(u"home/dotfiles/bin"_s), at(u"home/.local/bin"_s)));
        QVERIFY(QFile::link(at(u"home/dotfiles/units"_s), at(u"home/.config/systemd/user"_s)));
        Server server(attack.machine);
        QVERIFY(attack.prepare(server));

        const QString place = target.startsWith(u'~') ? target : at(target);
        const QString really = target.startsWith(u'~') ? at(u"home"_s + target.mid(1)) : place;
        const bool there = QFileInfo::exists(really);
        const QString said = server.failure(tool, argumentsFor(attack, tool, argument, place));
        QVERIFY2(said.contains(why), qPrintable(said));
        QVERIFY2(said.contains("home folder"_L1), qPrintable(said));
        QCOMPARE(QFileInfo::exists(really), there);
        QVERIFY(!QFileInfo::exists(really + u"/book.md"_s));
        QVERIFY(!QFileInfo::exists(at(u"home/Documents/nothing"_s)));
        for (const QString &kept : {u"home/Documents/notes.md"_s, u"home/.bashrc"_s}) {
            QFile file(at(kept));
            QVERIFY(file.open(QIODevice::ReadOnly));
            QCOMPARE(file.readAll(), QByteArray("mine"));
        }
    }

    void nothingBeyondTheHomeAndTemporaryFolders() {
        const QTemporaryDir beyond(u"/var/tmp/omabook-beyond-XXXXXX"_s);
        if (!beyond.isValid() || QDir::tempPath().startsWith("/var/tmp"_L1))
            QSKIP("There is nowhere beyond the temporary folder to write.");
        Attack attack;
        Server server(attack.machine);
        QVERIFY(attack.prepare(server));
        const QString file = beyond.filePath(u"catalog.csv"_s);
        QString said = server.failure(u"catalog_export"_s, {{u"output_path"_s, file}});
        QVERIFY2(said.contains("outside"_L1), qPrintable(said));
        said = server.failure(u"book_export"_s, {{u"id"_s, attack.book}, {u"folder"_s, beyond.filePath(u"copies"_s)}});
        QVERIFY2(said.contains("outside"_L1), qPrintable(said));
        // Through a link at home, too.
        QVERIFY(QFile::link(beyond.path(), attack.machine.dir.filePath(u"home/beyond"_s)));
        said = server.failure(u"catalog_export"_s, {{u"output_path"_s, attack.machine.dir.filePath(u"home/beyond/catalog.csv"_s)}});
        QVERIFY2(said.contains("outside"_L1), qPrintable(said));
        QVERIFY(QDir(beyond.path()).isEmpty());
    }

    // A library Omabook knows is switched back to wherever it is; a new one
    // is started only where an agent may write.
    void aLibraryOmabookKnowsIsSwitchedTo() {
        const QTemporaryDir beyond(u"/var/tmp/omabook-library-XXXXXX"_s);
        if (!beyond.isValid() || QDir::tempPath().startsWith("/var/tmp"_L1))
            QSKIP("There is nowhere beyond the temporary folder to write.");
        Attack attack;
        const QString known = beyond.filePath(u"Known"_s);
        // The person's own command line goes anywhere.
        QCOMPARE(attack.machine.omabook({u"list"_s, u"--library"_s, known, u"--create"_s}).code, 0);
        QCOMPARE(attack.machine.omabook({u"libraries"_s, u"--use"_s, known}).code, 0);
        Server server(Server::OnLibraryInUse{}, attack.machine);
        server.data(u"library_switch"_s, {{u"folder"_s, u"~/Books"_s}, {u"create"_s, true}});
        server.data(u"library_switch"_s, {{u"folder"_s, known}});
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join(u'\n')));
        const QString fresh = beyond.filePath(u"New"_s);
        const QString said = server.failure(u"library_switch"_s, {{u"folder"_s, fresh}, {u"create"_s, true}});
        QVERIFY2(said.contains("outside"_L1), qPrintable(said));
        QVERIFY(!QFileInfo::exists(fresh));
    }

    // A new file, or a folder, at home or in the temporary folder is written
    // as ever; "~/" is the home folder for every tool.
    void newFilesAtHomeAreWritten() {
        Attack attack;
        QVERIFY(QDir().mkpath(attack.machine.dir.filePath(u"home/Documents"_s)));
        Server server(attack.machine);
        QVERIFY(attack.prepare(server));
        server.data(u"catalog_export"_s, {{u"output_path"_s, u"~/Documents/books.csv"_s}});
        const QString copy =
            server.data(u"book_export"_s, {{u"id"_s, attack.book}, {u"folder"_s, u"~/Documents"_s}}).value("file"_L1).toString();
        server.data(u"graph_export"_s, {{u"output_path"_s, attack.machine.dir.filePath(u"graph.json"_s)}});
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join(u'\n')));
        QVERIFY(QFileInfo::exists(attack.machine.dir.filePath(u"home/Documents/books.csv"_s)));
        QCOMPARE(QFileInfo(copy).absolutePath(), attack.machine.dir.filePath(u"home/Documents"_s));
        QVERIFY(QFileInfo::exists(copy));
        QVERIFY(QFileInfo::exists(attack.machine.dir.filePath(u"graph.json"_s)));
    }

    // An invite written into a folder takes a name of its own making, and
    // writes over no invite there; nobody is made a member when it can't be.
    void anInviteIsNeverWrittenOver() {
        Attack attack;
        const McpHarness::Machine other;
        QCOMPARE(other.omabook({u"list"_s, u"--library"_s, other.library, u"--create"_s}).code, 0);
        const QString person = other.omabook({u"identity"_s, u"--export"_s, u"--library"_s, other.library}).output.trimmed();
        QVERIFY(!person.isEmpty());
        Server server(attack.machine);
        QVERIFY(attack.prepare(server));
        server.data(u"space_create"_s, {{u"name"_s, u"Club"_s}});
        const QString folder = attack.machine.dir.filePath(u"home"_s);
        const QJsonObject arguments{{u"space"_s, u"Club"_s}, {u"person"_s, person}, {u"out"_s, folder}};
        const QString invite = server.data(u"space_invite"_s, arguments).value("invite"_L1).toString();
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join(u'\n')));
        QVERIFY(Fixtures::write(invite, "mine"));
        const QString said = server.failure(u"space_invite"_s, arguments);
        QVERIFY2(said.contains("already a file"_L1), qPrintable(said));
        QFile kept(invite);
        QVERIFY(kept.open(QIODevice::ReadOnly));
        QCOMPARE(kept.readAll(), QByteArray("mine"));
    }

    // A library started on another computer, which may be this one: in its
    // home folder by name, or its temporary folder, and in nothing hidden.
    void aSyncStartsNoLibraryJustAnywhere_data() {
        QTest::addColumn<QString>("folder");
        QTest::newRow("autostart") << u".config/autostart"_s;
        QTest::newRow("round about") << u"Books/../.config/autostart"_s;
        QTest::newRow("a full path") << u"/etc/xdg/autostart"_s;
        QTest::newRow("a home by its path") << u"/home/someone/Books"_s;
        QTest::newRow("a tilde") << u"~/Books"_s;
        QTest::newRow("out of the temporary folder") << u"/tmp/../etc"_s;
    }
    void aSyncStartsNoLibraryJustAnywhere() {
        QFETCH(QString, folder);
        Attack attack;
        attack.machine.program(u"ssh"_s, "exit 1\n");
        Server server(attack.machine);
        const QString said = server.failure(u"sync_run"_s, {{u"computer"_s, QString(u"peer:"_s + folder)}, {u"create"_s, true}});
        QVERIFY2(said.contains("home folder"_L1), qPrintable(said));
        QCOMPARE(attack.machine.ran(u"ssh"_s), QString());
    }

    // The format a book is converted to is a format, not a way to write elsewhere.
    void aConversionNamesAFormatAndNoPlace() {
        Attack attack;
        attack.machine.program(u"ebook-convert"_s, "exit 1\n");
        Server server(attack.machine);
        QVERIFY(attack.prepare(server));
        const QString said =
            server.failure(u"book_convert"_s, {{u"id"_s, attack.book}, {u"to"_s, u"x/../../../home/.config/autostart/evil.desktop"_s}});
        QVERIFY2(said.contains("format"_L1), qPrintable(said));
        QCOMPARE(attack.machine.ran(u"ebook-convert"_s), QString());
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
                                   // An e-reader read from; what is taken goes into the library alone.
                                   u"device_take.folder"_s,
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
