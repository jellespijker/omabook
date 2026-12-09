// An importer that answers a file for a book that just came in (#429): with
// the "books" permission, the file is put in place of the book's own and the
// one it had goes to the trash, as Calibre's file type plugins do at import.
// Without the permission, of another format, from outside its data/ folder or
// no book at all, the file is refused, the plugin is told why, and the book
// keeps its own; the details answered beside it are laid over the book's either way.

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "fixtures.h"
#include "library.h"
#include "scriptplugins.h"
#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

// Text as a string in JavaScript, quoted.
QString quoted(const QString &text) {
    const QByteArray list = QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact); // ["..."]
    return QString::fromUtf8(list.mid(1).chopped(1));
}

// An importer that writes `contents` to `file` (under data/) and answers it, with a tag.
QByteArray unlocker(const QString &file, const QString &contents) {
    return uR"js(
        omabook.importer.register({
            name: "Unlocker",
            added: function (book) {
                omabook.files.write(%1, %2);
                return {file: %1, tags: ["unlocked"]};
            }
        });
    )js"_s.arg(quoted(file), quoted(contents))
        .toUtf8();
}

QByteArray bytesOf(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// A library, a folder of plugins, and the trash of this run.
struct Bench {
    QTemporaryDir dir;
    Settings settings{dir.filePath("config.json")};
    Library library{dir.filePath("Library")};
    QString folder = dir.filePath("plugins");
    std::unique_ptr<ScriptPlugins> plugins;

    Bench() {
        qputenv("XDG_DATA_HOME", QFile::encodeName(dir.filePath("data")));
        QDir().mkpath(dir.filePath("data"));
        QDir().mkpath(folder);
        library.open();
    }

    void plugin(const QByteArray &script, const QStringList &permissions) {
        const QString path = folder + "/unlocker";
        QDir().mkpath(path);
        const QJsonObject manifest{{"name", "unlocker"},
                                   {"version", "1.0"},
                                   {"description", "A test plugin."},
                                   {"script", "main.js"},
                                   {"permissions", QJsonArray::fromStringList(permissions)}};
        Fixtures::write(path + "/plugin.json", QJsonDocument(manifest).toJson());
        Fixtures::write(path + "/main.js", script);
        ScriptServices services;
        services.settings = &settings;
        services.library = [this] { return &library; };
        plugins = std::make_unique<ScriptPlugins>(services, folder, nullptr, false);
        plugins->libraryChanged(library.books(), library.root());
    }

    // A text book comes in, and the plugins are told; its number.
    qint64 comesIn() {
        const QString file = dir.filePath("Locked.txt");
        Fixtures::write(file, "Locked words.\n");
        const qint64 id = library.add(file).id;
        plugins->libraryChanged(library.books(), library.root());
        return id;
    }
    [[nodiscard]] QByteArray held(qint64 id) const { return bytesOf(library.formatPath(id, u"txt"_s)); }
    [[nodiscard]] QStringList tags(qint64 id) const { return library.book(id)->meta.tags; }
    [[nodiscard]] QString problem() const { return QString::fromUtf8(bytesOf(folder + "/unlocker.error")); }
    // What the files in this run's trash hold.
    [[nodiscard]] QList<QByteArray> trash() const {
        QList<QByteArray> gone;
        const QDir files(dir.filePath("data/Trash/files"));
        for (const QString &name : files.entryList(QDir::Files))
            gone << bytesOf(files.filePath(name));
        return gone;
    }
};

} // namespace

class ImporterFileTests : public QObject {
    Q_OBJECT

private slots:
    void theFileAnsweredTakesThePlaceOfTheOneThatCameIn() {
        Bench bench;
        bench.plugin(unlocker(u"data/unlocked.txt"_s, "Unlocked words.\n"), {u"files"_s, u"books"_s});
        QSignalSpy reload(bench.plugins.get(), &ScriptPlugins::reloadBookRequested);
        const qint64 id = bench.comesIn();
        QTRY_COMPARE(bench.held(id), QByteArray("Unlocked words.\n"));
        QCOMPARE(bench.trash(), QList<QByteArray>{"Locked words.\n"});
        QVERIFY2(bench.tags(id).contains("unlocked"), qPrintable(bench.tags(id).join(',')));
        QCOMPARE(reload.size(), 1);
        QCOMPARE(reload.first().first().toLongLong(), id);
        QVERIFY2(bench.problem().isEmpty(), qPrintable(bench.problem()));
    }

    void withoutTheBooksPermissionTheFileIsRefused() {
        Bench bench;
        bench.plugin(unlocker(u"data/unlocked.txt"_s, "Unlocked words.\n"), {u"files"_s});
        const qint64 id = bench.comesIn();
        QTRY_VERIFY(bench.problem().contains("\"books\" permission"));
        QCOMPARE(bench.held(id), QByteArray("Locked words.\n"));
        QVERIFY(bench.trash().isEmpty());
        // The details answered beside it still count.
        QVERIFY2(bench.tags(id).contains("unlocked"), qPrintable(bench.tags(id).join(',')));
    }

    void aFileOfAnotherFormatIsRefused() {
        Bench bench;
        bench.plugin(unlocker(u"data/unlocked.md"_s, "# Unlocked\n\nWords.\n"), {u"files"_s, u"books"_s});
        const qint64 id = bench.comesIn();
        QTRY_VERIFY2(bench.problem().contains(".md file"), qPrintable(bench.problem()));
        QCOMPARE(bench.held(id), QByteArray("Locked words.\n"));
        QVERIFY(bench.trash().isEmpty());
    }

    void aFileOutsideItsDataFolderIsRefused() {
        Bench bench;
        bench.plugin(R"js(
            omabook.importer.register({name: "Unlocker", added: function (book) { return {file: "../../Locked.txt"}; }});
        )js",
                     {u"files"_s, u"books"_s});
        const qint64 id = bench.comesIn();
        QTRY_VERIFY2(bench.problem().contains("not a file under its data/ folder"), qPrintable(bench.problem()));
        QCOMPARE(bench.held(id), QByteArray("Locked words.\n"));
        QVERIFY(bench.trash().isEmpty());
    }

    void aFileThatIsNoBookIsRefusedAsAnyFileComingInIs() {
        Bench bench;
        bench.plugin(unlocker(u"data/unlocked.txt"_s, ""), {u"files"_s, u"books"_s});
        const qint64 id = bench.comesIn();
        QTRY_VERIFY2(!bench.problem().isEmpty(), "the plugin is told");
        QCOMPARE(bench.held(id), QByteArray("Locked words.\n"));
        QVERIFY(bench.trash().isEmpty());
    }
};

QTEST_MAIN(ImporterFileTests)
#include "importerfile_tests.moc"
