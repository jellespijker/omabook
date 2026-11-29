// The language a plugin is told (omabook.ui.language, #323): Omarchy's
// choice, English with none, and the new one once it is changed.

#include <QDir>
#include <QtTest>
#include <optional>

#include "fixtures.h"
#include "library.h"
#include "scriptplugin.h"
#include "settings.h"
#include "translator.h"

class PluginLanguageTests : public QObject {
    Q_OBJECT

private slots:
    void aPluginIsToldTheLanguageTheWindowSpeaks() {
        QTemporaryDir dir;
        Settings settings{dir.filePath("config.json")};
        Library library{dir.filePath("Library")};
        QVERIFY(library.open());
        const QString folder = dir.filePath("plugins/teller");
        QVERIFY(QDir().mkpath(folder));
        QVERIFY(Fixtures::write(folder + "/plugin.json", R"({"name": "Teller", "script": "main.js"})"));
        QVERIFY(Fixtures::write(folder + "/main.js", "function speaks() { return omabook.ui.language(); }"));
        ScriptServices services;
        services.settings = &settings;
        services.library = [&library] { return &library; };
        ScriptPlugin plugin(ScriptManifest::read(folder), services);
        QString problem;
        QVERIFY2(plugin.load(&problem), qPrintable(problem));

        // The tests' home is theirs alone; the choice is taken away again.
        const QString choice = Translator::defaultFile();
        QVERIFY(choice.startsWith(QDir::homePath()));
        QFile::remove(choice);
        QCOMPARE(plugin.callNow("speaks", {}, &problem).toString(), QString("en"));
        QVERIFY(QDir().mkpath(QFileInfo(choice).path()));
        QVERIFY(Fixtures::write(choice, "nl\n"));
        QCOMPARE(plugin.callNow("speaks", {}, &problem).toString(), QString("nl"));
        QVERIFY(QFile::remove(choice));
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
    }
};

QTEST_GUILESS_MAIN(PluginLanguageTests)
#include "pluginlanguage_tests.moc"
