// The settings are read beside the window while the window changes them: the
// plugins are listed and Calibre is looked for on a thread of their own while
// a person switches a plugin on or off (#466). A read there must never meet a
// change half made.
#include <QTemporaryDir>
#include <QtConcurrent>
#include <QtTest>
#include <atomic>

#include "ai.h"
#include "backend.h"
#include "calibreplugin.h"
#include "filepicker.h"
#include "plugins.h"
#include "settings.h"

namespace {

class NoPicker : public FilePicker {
public:
    void pick(Purpose /*purpose*/, const QString & /*folder*/) override {}
};

} // namespace

class SettingsThreadsTests : public QObject {
    Q_OBJECT

private slots:
    void aWorkerReadsWhileTheWindowWrites() {
        QTemporaryDir dir;
        Settings settings(dir.filePath("config.json"));
        const CalibrePlugin calibre(&settings, CalibrePlugin::Where::standIn("-"));
        std::atomic<bool> stop{false};
        std::atomic<int> reads{0};
        QFuture<void> reader = QtConcurrent::run([&] {
            while (!stop) {
                std::ignore = calibre.switchedOff(); // read only for the race; the answer changes all the time
                std::ignore = settings.pluginOrder();
                ++reads;
            }
        });
        // As a person switching plugins on and off, many times over.
        for (int i = 0; i < 4000; ++i)
            settings.setPluginEnabled(QString("folder:p%1").arg(i % 40), i % 2 == 0);
        stop = true;
        reader.waitForFinished();
        QVERIFY(reads > 0);
        QCOMPARE(settings.pluginEnabled("folder:p0", false), true);
    }

    void theWindowListsThePluginsWhileTheyAreLoaded() {
        // As scripting_tests' aScriptIsASourceOfDetails: the Backend starts
        // listing the plugins beside the window, and the window lists them
        // and switches the metadata sources off at once.
        QTemporaryDir dir;
        Settings settings(dir.filePath("config.json"));
        settings.setLibraryPath(dir.filePath("Library"));
        NoPicker picker;
        for (int round = 0; round < 20; ++round) {
            Backend backend(
                &settings, &picker, nullptr, [](QString *) -> std::unique_ptr<AiProvider> { return nullptr; }, {},
                dir.filePath(QString("plugins%1").arg(round)), "-");
            for (const PluginInfo &plugin : backend.pluginRegistry()->known())
                if (plugin.kind == "metadata" && plugin.switchable)
                    settings.setPluginEnabled(plugin.id, round % 2 == 0);
        }
        QVERIFY(settings.problem().isEmpty());
    }
};

QTEST_MAIN(SettingsThreadsTests)
#include "settingsthreads_tests.moc"
