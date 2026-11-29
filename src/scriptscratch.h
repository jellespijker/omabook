#pragma once

#include <QList>
#include <QString>
#include <QTemporaryDir>
#include <expected>
#include <memory>
#include <optional>
#include <utility>

#include "audiodevices.h"
#include "failure.h"
#include "formatprovider.h"
#include "library.h"
#include "scripttools.h"
#include "settings.h"

// A throwaway place to try a plugin in (#315): a new library with a few
// made-up books, a copy of the plugin whose data/ folder is empty, settings of
// its own at their defaults, silent sound, and no book format but Omabook's
// own, so that none of the person's other plugins is woken by it. The script
// run there starts no programs, asks no AI and fetches nothing from the
// person's other computers (ScriptServices::contained): nothing it writes
// reaches the person's library, the plugin's data or their settings. It all
// goes when this does.
class ScriptScratch {
public:
    // The place for one call on the plugin `name` of what `asked` names (its
    // folder, the wait, a test's sound); why not, when it can't be made.
    [[nodiscard]] static std::expected<std::unique_ptr<ScriptScratch>, Failure> make(const ScriptTools::Context &asked,
                                                                                     const QString &name);

    ScriptScratch(const ScriptScratch &) = delete;
    ScriptScratch &operator=(const ScriptScratch &) = delete;
    ScriptScratch(ScriptScratch &&) = delete;
    ScriptScratch &operator=(ScriptScratch &&) = delete;
    ~ScriptScratch() = default;

    // What the call works with there. Good while this is.
    [[nodiscard]] ScriptTools::Context context();

private:
    // Only Omabook's own book formats while it lives: a command loads the
    // person's plugins, on their library, once a format is asked about, and
    // those loaded already would open books there.
    class OwnFormatsOnly {
    public:
        OwnFormatsOnly();
        OwnFormatsOnly(const OwnFormatsOnly &) = delete;
        OwnFormatsOnly &operator=(const OwnFormatsOnly &) = delete;
        OwnFormatsOnly(OwnFormatsOnly &&) = delete;
        OwnFormatsOnly &operator=(OwnFormatsOnly &&) = delete;
        ~OwnFormatsOnly();

    private:
        std::function<void()> m_loader;
        QList<FormatProvider> m_aside;
    };

    explicit ScriptScratch(ScriptTools::Context asked) : m_asked(std::move(asked)) {}
    [[nodiscard]] std::expected<void, Failure> fill(const QString &name);

    ScriptTools::Context m_asked;
    // The folder first, so that it is removed after what is open in it.
    QTemporaryDir m_folder;
    OwnFormatsOnly m_formats;
    std::unique_ptr<Settings> m_settings;
    std::unique_ptr<Library> m_library;
    std::optional<AudioDevices> m_silence;
};
