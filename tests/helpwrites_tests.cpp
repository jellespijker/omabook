// Asking for help or the version writes nothing (#337): no config.json, no
// plugin approvals, no log, no reports, no library, no view in the file
// manager. Every command of the command line, and each of what it takes, is
// asked by the real binary in a home of its own, which is then as it was.

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

#include "cli.h"
#include "fixtures.h"
#include "helprequest.h"

using namespace Qt::StringLiterals;

namespace {

// What each command takes after its name, besides nothing.
const QHash<QString, QStringList> &takes() {
    static const QHash<QString, QStringList> table{
        {"folio", {"libraries", "details x", "add x", "open 1", "lookup 1", "mark read x", "remove x", "sync x"}},
        {"reports", {"on", "off", "status"}},
        {"libraries", {"--use elsewhere --create", "--forget elsewhere", "--trash elsewhere"}},
        {"meaning", {"index 1", "update", "search all words", "forget 1", "use --all on"}},
        {"ai", {"use ollama", "models", "key"}},
        {"graph", {"show 1", "find x", "node 1", "build 1", "add", "link 1 2", "remove 1", "merge 1 2", "style 1", "chronology"}},
        {"chronology", {"set-when 1", "order 1", "place 1", "timeline"}},
        {"stats", {"goal 3 books"}},
        {"copies", {"1", "add 1", "remove 1", "remove 1 --lent"}},
        {"loans", {"--all", "lend 1 Someone", "return 1", "correct 1", "remove 1", "borrowers", "rename A B"}},
        {"koreader", {"login a b", "serve-as a", "sync", "hash x"}},
        {"sync", {"elsewhere", "elsewhere --pair", "--status", "--replicate x"}},
        {"hub",
         {"run", "status", "cancel", "add host", "remove host", "computers", "sync", "sync host --auto on", "sync --background on",
          "sync --service", "forget computer", "session", "allow"}},
        {"snapshot",
         {"setup", "now", "list", "nightly", "diff x", "restore x --to y", "status", "check", "destination", "destination add a b",
          "destination list", "destination test a", "destination copy", "destination remove a"}},
        {"spaces",
         {"list", "create x", "invite x y", "remove x y", "join x", "name x", "sync", "files x", "annotations x", "fetch 1",
          "private 1 share"}},
        {"plugins", {"enable x", "disable x"}},
        {"plugin",
         {"new x",
          "check asker",
          "run asker x",
          "test asker",
          "list",
          "enable asker",
          "enable asker --yes",
          "disable asker",
          "install x",
          "remove asker",
          "search",
          "add x",
          "sources --updates never",
          "update --all",
          "pin asker x",
          "follow asker",
          "rollback asker",
          "forget-source asker",
          "token --forget",
          "api"}},
        {"calibre", {"libraries", "plugins", "import"}},
        {"collections",
         {"list", "add x", "remove x", "rename x y", "include x 1", "exclude x 1", "follow x 1", "sort --apply", "format x", "share x y",
          "publish x y", "subscribe x"}},
        {"theme", {"show", "list", "use auto", "import x"}},
        {"tidy", {"--apply"}},
        {"goodreads", {"import x", "sync", "export x", "shelves"}},
        {"openlibrary", {"sync", "shelves"}},
        {"sites", {"connect goodreads x", "check goodreads", "disconnect goodreads", "sync"}},
        {"change", {"--undo"}},
        {"skill", {"install", "library"}},
        {"help", {"keys", "new", "reading"}},
        {"mcp", {"install", "install claude", "--tools"}},
    };
    return table;
}

// Everything in a folder, with what each file holds; the cache is not Omabook's alone.
[[nodiscard]] QStringList contents(const QString &folder) {
    QStringList found;
    QDirIterator all(folder, QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (all.hasNext()) {
        const QFileInfo entry = all.nextFileInfo();
        const QString path = QDir(folder).relativeFilePath(entry.filePath());
        if (path == ".cache"_L1 || path.startsWith(".cache/"_L1))
            continue;
        QByteArray sum;
        if (QFile file(entry.filePath()); entry.isFile() && file.open(QIODevice::ReadOnly))
            sum = QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha1).toHex();
        found << path + u' ' + QString::fromLatin1(sum);
    }
    found.sort();
    return found;
}

// A home with plugins in it that were never looked at: one asking for a
// permission, one whose script fails.
struct Home {
    QTemporaryDir dir;

    [[nodiscard]] bool make() const {
        const QString plugins = dir.filePath(".config/omabook/plugins/");
        return QDir().mkpath(plugins + "asker") && QDir().mkpath(plugins + "broken")
               && Fixtures::write(plugins + "asker/plugin.json", R"({"name": "Asker", "script": "main.js", "permissions": ["http"]})")
               && Fixtures::write(plugins + "asker/main.js", "var loaded = true;\n")
               && Fixtures::write(plugins + "broken/plugin.json", R"({"name": "Broken", "script": "main.js"})")
               && Fixtures::write(plugins + "broken/main.js", "this is no script\n");
    }

    // Runs omabook here; its exit code, -1 when it didn't end, and what it said.
    [[nodiscard]] std::pair<int, QByteArray> run(const QStringList &arguments) const {
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert("HOME", dir.path());
        environment.insert("XDG_CONFIG_HOME", dir.filePath(".config"));
        environment.insert("XDG_DATA_HOME", dir.filePath(".local/share"));
        environment.insert("XDG_CACHE_HOME", dir.filePath(".cache"));
        environment.insert("XDG_STATE_HOME", dir.filePath(".local/state"));
        QProcess omabook;
        omabook.setProcessEnvironment(environment);
        omabook.setWorkingDirectory(dir.path());
        omabook.setProcessChannelMode(QProcess::MergedChannels);
        omabook.start(OMABOOK_BINARY, arguments);
        omabook.closeWriteChannel();
        if (!omabook.waitForFinished(20000)) {
            omabook.kill();
            omabook.waitForFinished();
            return {-1, omabook.readAll()};
        }
        return {omabook.exitCode(), omabook.readAll()};
    }
};

} // namespace

class HelpWritesTests : public QObject {
    Q_OBJECT

private slots:
    void whatAsksForHelp() {
        for (const char *line : {"", "help", "help keys", "--help", "--version", "-v", "list -h", "plugin enable x --help",
                                 "open --help-all", "list --version"})
            QVERIFY2(HelpRequest::asked(QStringList{"omabook"} + QString(line).split(u' ', Qt::SkipEmptyParts)), line);
        for (const char *line : {"list", "search -- --help", "search helpful", "open 3", "plugin enable x"})
            QVERIFY2(!HelpRequest::asked(QStringList{"omabook"} + QString(line).split(u' ')), line);
    }

    void everyCommandsHelpWritesNothing_data() {
        QTest::addColumn<QString>("command");
        for (const QString &command : cliCommandNames())
            QTest::newRow(qPrintable(command)) << command;
    }
    void everyCommandsHelpWritesNothing() {
        QFETCH(QString, command);
        const Home home;
        QVERIFY(home.make());
        const QStringList before = contents(home.dir.path());
        for (const QString &words : QStringList{QString()} + takes().value(command)) {
            const QStringList line = QStringList{command} + words.split(u' ', Qt::SkipEmptyParts);
            const auto [code, said] = home.run(line + QStringList{"--help"});
            const QByteArray shown = line.join(u' ').toUtf8() + " --help: " + said;
            QVERIFY2(code == 0, shown.constData());
            QVERIFY2(contents(home.dir.path()) == before, shown.constData());
            // Not every command knows a version; none writes anything for being asked.
            for (const char *asking : {"-h", "--help-all", "--version"}) {
                const auto [other, answer] = home.run(line + QStringList{asking});
                const QByteArray what = line.join(u' ').toUtf8() + ' ' + asking + ": " + answer;
                QVERIFY2(other >= 0, what.constData());
                QVERIFY2(contents(home.dir.path()) == before, what.constData());
            }
        }
    }

    // The window's, and what may stand before a command's name.
    void theProgramsHelpAndVersionWriteNothing_data() {
        QTest::addColumn<QString>("line");
        for (const char *line : {"--help", "-h", "--help-all", "--version", "-v", "open --help", "open --version", "open 1 --help",
                                 "--library elsewhere --create --help", "--library elsewhere --create --version",
                                 "open --library elsewhere --create --version", "list --library elsewhere --create --help",
                                 "help --library elsewhere --create", "--library elsewhere help keys", "help", ""})
            QTest::newRow(*line == '\0' ? "(nothing)" : line) << QString(line);
    }
    void theProgramsHelpAndVersionWriteNothing() {
        QFETCH(QString, line);
        const Home home;
        QVERIFY(home.make());
        const QStringList before = contents(home.dir.path());
        const auto [code, said] = home.run(line.split(u' ', Qt::SkipEmptyParts));
        QVERIFY2(code == 0, said.constData());
        QVERIFY2(!said.isEmpty(), "nothing was said");
        QCOMPARE(contents(home.dir.path()), before);
    }

    // A command that does something still does what it did: here the first
    // look at the plugin folder.
    void aCommandStillWrites() {
        const Home home;
        QVERIFY(home.make());
        const auto [code, said] = home.run({"plugin", "list"});
        QVERIFY2(code == 0, said.constData());
        QFile config(home.dir.filePath(".config/omabook/config.json"));
        QVERIFY(config.open(QIODevice::ReadOnly));
        QVERIFY(config.readAll().contains("plugin_approvals"));
    }
};

QTEST_GUILESS_MAIN(HelpWritesTests)
#include "helpwrites_tests.moc"
