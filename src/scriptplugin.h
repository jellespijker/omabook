#pragma once

#include <QHash>
#include <QJSEngine>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <optional>

#include "library.h"
#include <QThread>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>

#include "formatprovider.h"
#include "formats.h"
#include "referencework.h"
#include "scriptwatchdog.h"

class AiProvider;
class AudioDevices;
class QNetworkAccessManager;
class ScriptDesk;
class Settings;
class Transcriber;

// What a script plugin is given to work with. Each is optional: a plugin
// checked from the command line has no window, and may have no library.
struct ScriptServices {
    Settings *settings = nullptr;
    // The library that is open, or null.
    std::function<Library *()> library;
    // A model to ask, or null with the reason; as Backend::AiFactory.
    std::function<std::unique_ptr<AiProvider>(QString *why)> ai;
    QNetworkAccessManager *network = nullptr;
    // The book open in the reader: {id, section, fraction, percent}, or empty.
    std::function<QJsonObject()> reading;
    // The words selected in it, as a passage: {book, global_id, passage}, or empty (#137).
    std::function<QJsonObject()> selection;
    // The microphone and speakers, and who records now (#79); without them
    // the desktop's own, with no window to show a recording in.
    AudioDevices *audio = nullptr;
    // The person said yes to recording before the plugin asked: only for a
    // test in a scratch library (`omabook plugin run --allow-microphone`, #135).
    bool microphoneGranted = false;
    // Files the person picks, and the clipboard (#131); none where there is no window.
    ScriptDesk *desk = nullptr;
    // Fetches an on-demand file of a plugin's (by its path under data/) from
    // where the last sync saw it (PluginFileSync::fetch), and says whether it
    // is here then, later or at once; none where nothing can fetch (#135).
    std::function<void(const QString &plugin, const QString &path, const std::function<void(bool here)> &done)> fetchFile;
    // What writes recordings out (#151), one at a time for the window and every
    // plugin; none, and a plugin makes one of its own.
    Transcriber *transcriber = nullptr;
    // A throwaway place (ScriptScratch, #315): no programs are started and no
    // AI is asked, since either reaches beyond it.
    bool contained = false;
    // The settings the AI is chosen by; none where none is to be asked.
    [[nodiscard]] Settings *aiSettings() const noexcept { return contained ? nullptr : settings; }
};

// plugin.json of a script plugin (read in scriptmanifest.cpp):
//   {"name": "Gutenberg", "version": "1.0", "author": "...", "description": "...",
//    "script": "main.js", "permissions": ["http", "files", "run"],
//    "formats": [{"extension": "omanotebook", "name": "Notebook", "view": "notebook"}]}
struct ScriptManifest {
    QString id;          // the folder's name, which is what the command line calls it
    QString name, version, author, description;
    QString script;      // empty for a folder plugin that isn't a script
    QString folder;
    QStringList permissions;
    QString problem;     // why it can't be used as it is, if it can't
    bool needsNewer = false; // the problem is that it asks for a newer Omabook than this
    // The formats it says it reads, known while it isn't running too (#125):
    // a book in one says which plugin opens it; with a view, it opens there.
    QList<PluginFormat> formats;
    // The reference work it is, if it is one (#442, referencework.h): it then
    // asks for no `http`, since every request it needs is core's.
    std::optional<Reference::Declaration> reference;

    static ScriptManifest read(const QString &folder);
    // Why this script plugin can't load, as far as that is said without
    // running any of it (#289): what is wrong with its plugin.json, or where
    // its script doesn't parse ("main.js:1: SyntaxError: ..."). None for one
    // that waits for a newer Omabook, or is no script plugin.
    [[nodiscard]] std::optional<QString> whyNotLoaded() const;
    bool isScript() const noexcept { return !script.isEmpty(); }
    QString dataFolder() const { return folder + "/data"; }
};

class ScriptAi;
class ScriptFiles;
class ScriptGraph;
class ScriptHost;
class ScriptPdf;
class ScriptPlugin;
class ScriptReading;
class ScriptSharing;
class ScriptWindow;

// The way into a plugin from another thread. A format a script adds is asked
// for books from wherever a book is opened (the reader opens them beside the
// window), while the script's engine lives on one thread. So a provider
// holds one of these rather than the plugin: it runs the work on the
// plugin's thread and waits for it, at once when the caller is that thread.
// It outlives the plugin, and says so once the plugin is gone; and it never
// waits for ever, so a thread that is itself waited for by the plugin's is
// let go with an error rather than left hanging.
class ScriptGate : public std::enable_shared_from_this<ScriptGate> {
public:
    explicit ScriptGate(ScriptPlugin *plugin);

    // The plugin is going away, or the app is: whoever waits is let go.
    void close();
    // Whether it still leads to the plugin.
    [[nodiscard]] bool isOpen() {
        const std::scoped_lock locker(m_mutex);
        return m_plugin != nullptr;
    }
    // Runs `work` on the plugin's thread and waits for it, `patience` at
    // most. False, with why, when it was never run or didn't finish in
    // time; `work` may then still be running, so everything it touches
    // must be its own (captured by value, or shared).
    bool run(const std::function<void(ScriptPlugin &)> &work, std::chrono::milliseconds patience, QString *error);

private:
    std::mutex m_mutex;
    std::condition_variable m_wake;
    ScriptPlugin *m_plugin; // null once closed; read under the lock off its thread
    QThread *const m_thread;
};

// One plugin's script in an engine of its own. Everything that calls into
// the script goes through here: it is timed, an error it throws is reported
// rather than raised, and what it answers (a value or a promise of one)
// arrives in a callback. Nothing here knows of the window.
class ScriptPlugin : public QObject {
    Q_OBJECT

public:
    struct Source {
        QString name;
        QStringList fields;
        QJSValue search;
    };
    struct Catalog {
        QString format, description;
        QJSValue make;
    };
    struct Importer {
        QString name;
        QJSValue added;
    };
    struct Command {
        QString id;     // "<place>.<plugin>:<id>", as keys.json names it
        QString title, place, key;
        QJSValue run;
        QString when;        // "always", or "generated": only for a book this plugin made
        bool enabled = true; // what the script last said with commands.setEnabled
    };
    struct Panel {
        QString place, title, source; // the source as a path
        int width = 280;
        QString when;        // as a command's
        bool visible = true; // what the script last said with ui.setVisible
        QString view;        // a view's id (omabook.ui.view), whose place is "view"; empty for a panel
    };
    struct Format {
        QString name;
        QStringList extensions;
        QJSValue claims, open; // claims is not callable when the script gave none, open when it gave a view
        // The plugin's view (omabook.ui.view) a book in it opens in, in place
        // of the reader (#125); empty for a format the reader reads.
        QString view;
    };
    // An entry on the shelf that is not a book: opening it calls the
    // script (omabook.ui.launcher). Nothing of it is in the library.
    struct Launcher {
        QString id, title, author, description;
        QString cover;  // a picture in the plugin's folder, as a path; empty for one drawn from the theme
        QJSValue open, removed; // removed is not callable when the script gave none
    };
    // What a call answered, or why it failed (with file and line when known).
    using Done = std::function<void(const QJsonValue &result, const QString &problem)>;

    ScriptPlugin(const ScriptManifest &manifest, const ScriptServices &services, QObject *parent = nullptr);
    ~ScriptPlugin() override;

    // Runs the script's top level. False, with `problem`, when it throws.
    bool load(QString *problem);
    const ScriptManifest &manifest() const noexcept { return m_manifest; }
    // A path of the script's as a real one under its data/ folder, or empty
    // when it leads anywhere else.
    QString dataFile(const QString &path) const { return inside(path, true); }
    // How long a call may run before it is stopped; five seconds unless said.
    void setTimeLimit(std::chrono::milliseconds limit) { m_limit = limit; }

    const QList<Source> &sources() const noexcept { return m_sources; }
    const QList<Catalog> &catalogs() const noexcept { return m_catalogs; }
    const QList<Importer> &importers() const noexcept { return m_importers; }
    const QList<Command> &commands() const noexcept { return m_commands; }
    const QList<Panel> &panels() const noexcept { return m_panels; }
    const QList<Format> &formats() const noexcept { return m_formats; }
    const QList<Launcher> &launchers() const noexcept { return m_launchers; }
    // Opening a launcher, and the reader taking it off the shelf: the
    // script is told, and the launcher goes until the script puts it back.
    void launch(const QString &id, const Done &done = {});
    void dropLauncher(const QString &id);
    // A format of the script's as the Formats layer takes it (see
    // formatprovider.h): safe to call from any thread, and after the plugin
    // is gone, when it answers that the plugin was switched off.
    FormatProvider provider(const Format &format) const;
    // The same two questions, asked on the plugin's own thread. The book is
    // what the script's `open` answered, as JSON; described() makes of it
    // what the Formats layer wants, on any thread.
    bool claimsBook(const QString &format, const BookSource &source);
    QJsonObject openBook(const QString &format, const BookSource &source, QString *problem);
    static std::optional<BookDescription> described(const QJsonObject &book, QString *problem);
    // Stops answering for the script's formats from other threads.
    void closeGate() { m_gate->close(); }
    // The way in from other threads, for what holds on to it (a reference work, scriptreferencework.h).
    [[nodiscard]] std::shared_ptr<ScriptGate> gate() const { return m_gate; }
    [[nodiscard]] std::chrono::milliseconds timeLimit() const noexcept { return m_limit; }
    // Reads the words of the books in the script's formats it reads (with
    // `open`) whose file changed since, or were never read, for the search
    // (BookWords, #136). What can't be read is said in its log.
    void indexWords();
    // What of the plugin's goes into spaces (omabook.sharing).
    ScriptSharing &sharing() { return *m_sharing; }
    // What it puts in the window: the notices it gives among it (#135).
    ScriptWindow &window() { return *m_window; }
    // The events the script listens to.
    QStringList events() const;
    // What the script set for its panels.
    QJsonObject data() const { return m_data; }

    void emitEvent(const QString &event, const QJsonObject &payload);
    void search(const QString &source, const QJsonObject &book, const Done &done);
    void makeCatalog(const QString &format, const QJsonArray &books, const Done &done);
    void imported(const QString &importer, const QJsonObject &book, const Done &done);
    void runCommand(const QString &id, const QJsonObject &context, const Done &done = {});
    // A function the script defines at its top level.
    void callFunction(const QString &name, const QJsonArray &arguments, const Done &done);
    // The same, for a caller that can't wait: what it answers at once.
    QJsonValue callNow(const QString &name, const QJsonArray &arguments, QString *problem);

    // What the reader typed for an omabook.ui.ask, or null when they
    // dismissed it.
    void answerAsk(int token, const QJsonValue &text);
    // What was filled in on a form (ScriptForm::values), or null for none.
    void answerForm(int token, const QJsonValue &values);

    // Whether nothing the script started is still under way: no promise
    // unsettled, no timer, request or program running.
    bool idle() const { return m_busy == 0; }
    // How many such things are under way.
    int underway() const { return m_busy; }
    // Whether every call into the script has been answered (a promise it
    // returned included) and nothing it asked to be waited for is pending.
    // Timers and requests it merely started don't count: that is when a
    // command that ran one thing of the plugin's is done.
    bool answered() const { return m_waiting.isEmpty() && m_holds == 0; }
    // The lines the script logged since the last time this was asked.
    QStringList takeLog();
    // The real path of a file of the plugin's folder that it may read, or why
    // not: it needs the `files` permission, and a path that leads out of the
    // folder leads nowhere (#304).
    [[nodiscard]] std::expected<QString, Failure> fileToRead(const QString &path) const;
    // Whether the person just did something of the plugin's: ran one of its
    // commands, opened its launcher, or used its view or panel, which called
    // it, with a key, a button or a touch a moment ago (#131). Its files and
    // the clipboard are reached only then.
    [[nodiscard]] bool acting() const;

    // The `omabook` object as the script sees it, for the test that holds
    // it against the table in scriptapi.cpp: every function and value by
    // its path ("library.get").
    QStringList surface();

signals:
    void said(const QString &text);
    // Something the script did went wrong after it loaded.
    void failed(const QString &problem);
    // The script added or took away a source, command, panel or handler.
    void registered();
    void dataChanged();
    // The script changed the library.
    void touchedLibrary();
    // Opens a book, at a place in it when `section` is not negative.
    void openBookRequested(qint64 id, int section, double fraction);
    // The window should show the knowledge graph: of a book, else of a scope.
    void graphRequested(const QString &scope, qint64 book);
    // The window should show one of the plugin's views (ScriptWindow), or put it away.
    void viewRequested(const QString &view, const QJsonObject &args, bool toggle);
    void viewClosed(const QString &view);
    // The script marked words in a book, or took marks away (omabook.marks).
    void marksChanged();
    // Something said briefly in the window (omabook.ui.notify), with the
    // words of a button that acts on it (empty for none) and the number
    // window().act takes for it.
    void notified(const QString &text, const QString &action, int token);
    // The reader should open this book's file anew and stay where it is:
    // the book grew. 0 is whichever book is open.
    void reloadBookRequested(qint64 id);
    // The script wants words from the reader (omabook.ui.ask); answerAsk
    // gives them, or says there are none.
    void askRequested(int token, const QString &title, const QString &placeholder, const QString &text);
    // The same for a form (omabook.ui.form), checked by ScriptForm::checked;
    // answerForm answers it.
    void formRequested(int token, const QJsonObject &form);
    // Something the script started has finished; see idle().
    void settled();

private:
    friend class ScriptAi;
    friend class ScriptHost;
    friend class ScriptSharing;
    friend class ScriptGraph;
    friend class ScriptAudio;
    friend class ScriptFiles;
    friend class ScriptPdf;
    friend class ScriptReading;
    friend class ScriptWindow;

    QJSValue fromJson(const QJsonValue &value);
    QString describe(const QJSValue &error) const;
    // Calls into the script, timed. An error comes back as `problem`.
    QJSValue call(const QJSValue &function, const QJSValueList &arguments, QString *problem);
    // Calls, then waits for what was answered if it is a promise.
    void invoke(const QJSValue &function, const QJsonValue &argument, const Done &done);
    void enter();
    void leave();
    void interrupted();
    void busy(int change);
    void report(const QString &problem);
    // A path of the script's as a real one inside the plugin's folder (its
    // data folder, to write), or empty when it leads anywhere else.
    QString inside(const QString &path, bool writing) const;
    // Its settings.json; why, when that file can't be read.
    [[nodiscard]] std::expected<QJsonObject, Failure> kept() const;

    ScriptManifest m_manifest;
    ScriptServices m_services;
    std::chrono::milliseconds m_limit{5000};
    QJSEngine m_engine;
    std::unique_ptr<ScriptHost> m_host;
    std::unique_ptr<ScriptSharing> m_sharing;
    std::unique_ptr<ScriptGraph> m_graph; // omabook.graph
    std::unique_ptr<ScriptAi> m_ai;
    std::unique_ptr<ScriptWindow> m_window;
    std::unique_ptr<ScriptFiles> m_files;
    std::unique_ptr<ScriptReading> m_beside; // made when the prelude asks for it
    // When the person last called into the script: a command, a launcher, a view.
    std::chrono::steady_clock::time_point m_acted;
    QJSValue m_settle, m_parse;
    int m_depth = 0;
    // The library write the code running now makes, as one transaction.
    std::optional<Library::Batch> m_batch;
    int m_busy = 0;
    int m_holds = 0;
    int m_nextToken = 1;
    QHash<int, Done> m_waiting;
    QHash<int, QJSValue> m_asks;
    QList<Source> m_sources;
    QList<Catalog> m_catalogs;
    QList<Importer> m_importers;
    QList<Command> m_commands;
    QList<Panel> m_panels;
    QList<Format> m_formats;
    QList<Launcher> m_launchers;
    // The books being opened or looked at right now, by the number the
    // script's handle on each carries; a handle kept is good for nothing.
    QHash<int, const BookSource *> m_books;
    QJSValue m_sourceHandle, m_bookJson;
    std::shared_ptr<ScriptGate> m_gate;
    QHash<QString, QList<QJSValue>> m_handlers;
    QJsonObject m_data;
    QStringList m_log;
    // Last, so it stops watching before the engine it interrupts is gone.
    ScriptWatchdog m_watchdog;
};
