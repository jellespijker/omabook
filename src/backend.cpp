#include "backend.h"

#include "freedmemory.h"
#include "graph.h"

#include "libraries.h"
#include "log.h"

#include <QDir>
#include <QElapsedTimer>
#include <QEventLoopLocker>
#include <QFileInfo>
#include <QImageReader>
#include <QPointer>
#include <QThreadPool>
#include <QtConcurrent>
#include <algorithm>
#include <chrono>

#include "airegistry.h"
#include "bookremoval.h"
#include "graphmodel.h"
#include "importer.h"
#include "sync.h"

Backend::Backend(Settings *settings, FilePicker *picker, QObject *parent, AiFactory ai, Catalogs catalogs, const QString &pluginFolder,
                 const QString &calibreDebug)
    : QObject(parent), m_settings(settings), m_picker(picker), m_aiFactory(ai ? std::move(ai) : AiRegistry::answerer(*settings)),
      m_catalogs(std::move(catalogs)), m_plugins(settings, pluginFolder, calibreDebug) {
    connect(&m_styles, &StyleDesk::said, this, &Backend::sayOutcome);
    // A loan changes no row: the shelf looks again when one is written, and what is lent out is read again when the books are.
    connect(&m_lending, &LendingDesk::lent, this, &Backend::reload);
    connect(this, &Backend::revisionChanged, &m_lending, &LendingDesk::forget);
    connect(this, &Backend::libraryChanged, &m_lending, &LendingDesk::forget);
    m_model.setLentOut([this] { return m_library ? BookHeld::lent(*m_library) : BookHeld::LentOut(); });
    m_model.setSpotsIn([this] { return m_library ? SpotSearch::within(*m_library) : SpotSearch::Within(); });
    connect(&m_copies, &CopyDesk::wrote, this, &Backend::reload);
    connect(&m_scans, &ScanDesk::wrote, this, &Backend::reload);
    // The graph views are QML types of the app's own, known before any window loads.
    registerGraphTypes();
    if (!m_catalogs)
        m_catalogs = [this](QObject *parent) {
            return m_plugins.sources(m_plugins.known(), &m_network, parent)
                   + (m_scripts ? m_scripts->metadataSources(parent) : QList<MetadataSource *>());
        };
    // Asking Calibre which plugins it has takes a moment, so it happens
    // beside the window; the list fills in when it answers.
    loadPlugins(false);
    // So does looking for Calibre's libraries; one that was never offered
    // is offered once the window is up.
    lookForCalibre(false);
    m_model.setSort(m_settings->sort());
    m_model.setReversed(m_settings->sortReversed());
    connect(&m_model, &BookListModel::sortChanged, this, [this] {
        if (m_shelfMoving)
            return;
        // A collection keeps its own order; the library's is in the settings.
        if (m_collection) {
            keepCollectionShelf();
            return;
        }
        m_shelfMoving = true;
        m_settings->setSort(m_model.sort());
        m_settings->setSortReversed(m_model.reversed());
        m_shelfMoving = false;
    });
    connect(&m_model, &BookListModel::filtersChanged, this, &Backend::keepShelf);
    connect(&m_model, &BookListModel::knowledgeWanted, this, &Backend::buildKnowledge);
    m_knowSoon.setSingleShot(true);
    connect(&m_knowSoon, &QTimer::timeout, this, &Backend::readKnowledge);
    // config.json is followed while the app runs, the shelf's part of it too.
    connect(m_settings, &Settings::changed, this, [this] {
        if (m_shelfMoving)
            return;
        takeShelf();
    });

    // A book added from the command line, or by an agent, shows up without a
    // restart: the database's files change, and the shelf follows.
    m_reloadSoon.setSingleShot(true);
    m_reloadSoon.setInterval(250);
    connect(&m_reloadSoon, &QTimer::timeout, this, &Backend::reloadIfChanged);
    // A library that goes away (its drive pulled) may say nothing, so it is also looked for (#221).
    connect(&m_presence, &QTimer::timeout, this, &Backend::lookForLibrary);
    m_presence.start(std::chrono::seconds(1));
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_reloadSoon.start(); });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_reloadSoon.start(); });

    connect(m_picker, &FilePicker::picked, this, &Backend::picked);
    connect(m_picker, &FilePicker::failed, this, &Backend::say);
    openLibrary(m_settings->libraryPath());

    startScripts(pluginFolder);
    m_graphJobs = new GraphJobs(this);
    m_aiUpdates = new AiUpdateDesk(this, m_settings);
}

Backend::~Backend() {
    m_pluginsLoading.waitForFinished();
    m_calibreLooking.waitForFinished();
}

void Backend::loadPlugins(bool refresh) {
    m_pluginsLoading.waitForFinished();
    m_pluginsLoading = QtConcurrent::run([this, refresh] {
        // Only Calibre is asked here, which is what is slow; the plugin keeps
        // what it answers for known(). The rest of the list notes in the
        // settings what a plugin asks for, and the settings change only on
        // the window's thread (#466).
        m_plugins.calibre().addOns(refresh);
        QMetaObject::invokeMethod(this, &Backend::pluginsChanged, Qt::QueuedConnection);
    });
}

void Backend::refreshPlugins() { loadPlugins(true); }

// Calibre's libraries are found beside the window: each one's database is
// opened to count its books. Nothing is looked for while the plugin is off.
void Backend::lookForCalibre(bool asked) {
    m_calibreLooking.waitForFinished();
    m_calibreLooking = QtConcurrent::run([this, asked] {
        const CalibrePlugin &calibre = m_plugins.calibre();
        const bool switchedOff = calibre.switchedOff();
        QVariantList libraries, offers;
        for (const CalibreLibrary &library : calibre.libraries())
            libraries << library.toJson().toVariantMap();
        for (const CalibreLibrary &library : calibre.librariesToOffer(asked))
            offers << library.toJson().toVariantMap();
        QMetaObject::invokeMethod(
            this,
            [this, asked, switchedOff, libraries, offers] {
                m_calibreSwitchedOff = switchedOff;
                m_calibreLibraries = libraries;
                m_calibreOffers = offers;
                emit calibreChanged();
                if (asked && switchedOff)
                    say(tr("The Calibre plugin is switched off, so Calibre libraries aren't looked for. Switch it on under Plugins."));
                else if (asked && offers.isEmpty())
                    say(libraries.isEmpty() ? tr("No Calibre library was found on this computer.")
                                            : tr("Every Calibre library found here was already imported or set aside."));
            },
            Qt::QueuedConnection);
    });
}

void Backend::findCalibreLibraries() { lookForCalibre(true); }

void Backend::answerCalibreOffer(const QString &answer) {
    if (m_calibreOffers.isEmpty())
        return;
    const QString path = m_calibreOffers.takeFirst().toMap().value("path").toString();
    emit calibreChanged();
    if (answer == "import") {
        importCalibreLibrary(path);
    } else if (answer == "later" || answer == "never") {
        m_plugins.calibre().answer(path, answer);
        lookForCalibre(false);
    }
}

void Backend::importCalibreLibrary(const QString &path) { addUrls({QUrl::fromLocalFile(path)}); }

QString Backend::libraryName() const { return QFileInfo(libraryPath()).fileName(); }

void Backend::takeShelf() {
    if (m_shelfMoving)
        return;
    const QJsonObject shelf = m_settings->shelf(m_settings->libraryPath());
    m_libraryView = views().contains(shelf.value("view").toString()) ? shelf.value("view").toString() : "covers";
    m_libraryGroup = groupings().contains(shelf.value("group").toString()) ? shelf.value("group").toString() : "series";
    m_shelfMoving = true;
    m_model.setFilters(shelf.value("filters").toObject().toVariantMap());
    m_shelfMoving = false;
    // The collection that was in view, while it is still there.
    const qint64 collection = shelf.value("collection").toInteger();
    const qint64 before = std::exchange(m_collection, m_library && collection > 0 && m_library->collection(collection) ? collection : 0);
    if (m_collection != before) {
        if (m_library)
            readCollections(m_library->books());
        emit collectionsChanged();
    }
    showCollectionShelf();
}

void Backend::keepShelf() {
    if (m_shelfMoving)
        return;
    m_shelfMoving = true;
    m_settings->setShelf(m_settings->libraryPath(), {{"view", m_libraryView}, {"group", m_libraryGroup},
                                                     {"filters", QJsonObject::fromVariantMap(m_model.filters())},
                                                     {"collection", m_collection}});
    m_shelfMoving = false;
}

void Backend::setView(const QString &view) {
    if (view == m_view || !views().contains(view))
        return;
    m_view = view;
    emit shelfChanged();
    if (m_collection) {
        keepCollectionShelf();
        return;
    }
    m_libraryView = view;
    keepShelf();
}

void Backend::setGroup(const QString &group) {
    if (group == m_group || !groupings().contains(group))
        return;
    m_group = group;
    emit shelfChanged();
    if (m_collection) {
        keepCollectionShelf();
        return;
    }
    m_libraryGroup = group;
    keepShelf();
}

// The library's files changed on disk: by this window, a command, an agent
// or a plugin. The database counts what changed, so a write to the knowledge
// graph (constant while a book is read or a story written) costs a look at
// two numbers, not a reading of every book.
void Backend::reloadIfChanged() {
    lookForLibrary();
    if (!m_library) {
        reload();
        return;
    }
    const Library::Changes now = m_library->changes();
    const Library::Changes before = std::exchange(m_changes, now);
    if (now.format != before.format)
        emit bookFormatsChanged();
    if (now.books != before.books) {
        reload();
        return;
    }
    watchLibrary();
    if (now.graph != before.graph) {
        GraphFeed::announce();
        if (m_model.searching())
            buildKnowledge();
    }
}

void Backend::buildKnowledge() {
    if (!m_library || m_settings->graph() == "off") {
        if (m_model.knowledge())
            m_model.setKnowledge({});
        return;
    }
    if (m_knowing) {
        m_knowAgain = true;
        return;
    }
    const auto &known = m_model.knowledge();
    if (!known) {
        readKnowledge();
        return;
    }
    if (known->changes == m_library->changes() || m_knowSoon.isActive())
        return;
    m_knowSoon.start(int(std::clamp<qint64>(1000 + 4 * m_knowingTook, 1000, 30000)));
}

void Backend::readKnowledge() {
    if (!m_library || m_knowing)
        return;
    m_knowing = true;
    const QString root = m_library->root();
    const QPointer<Backend> self(this);
    QThreadPool::globalInstance()->start([self, root, before = m_model.knowledge()] {
        const FreedMemory::AfterJob after; // read again after every sync (#349)
        QElapsedTimer took;
        took.start();
        Library own(root);
        const auto index = std::make_shared<const KnowledgeIndex>(own.open() ? KnowledgeIndex::since(own, before.get()) : KnowledgeIndex());
        QMetaObject::invokeMethod(qApp, [self, root, index, took = took.elapsed()] {
            if (!self)
                return;
            self->m_knowing = false;
            self->m_knowingTook = took;
            // Read for a library that is no longer the one in use.
            if (self->m_library && self->m_library->root() == root)
                self->m_model.setKnowledge(index);
            if (std::exchange(self->m_knowAgain, false))
                self->buildKnowledge();
        });
    });
}

void Backend::reload() {
    if (m_library)
        m_changes = m_library->changes();
    const QList<Book> books = m_library ? m_library->books() : QList<Book>();
    readCollections(books);
    m_model.setBooks(books, libraryPath());
    watchLibrary();
    m_fileManager.libraryChanged();
    ++m_revision;
    emit revisionChanged();
    // The scripts hear of every book that came, went or changed, whoever did it.
    if (m_scripts && m_library)
        m_scripts->libraryChanged(books, libraryPath());
}

QVariantMap Backend::book(qint64 id) const {
    // A plugin's launcher, which is on the shelf and in no library.
    if (id < 0) {
        const QVariantMap launcher = m_scripts ? m_scripts->launcher(id) : QVariantMap();
        return launcher.isEmpty() ? QVariantMap() : launcherToMap(launcher);
    }
    const auto book = m_library ? m_library->book(id) : std::nullopt;
    return book ? bookToMap(*book, m_library->root()) : QVariantMap();
}

void Backend::say(const QString &message) { sayOutcome(message, false); }

void Backend::sayOutcome(const QString &message, bool wentWrong) {
    if (!message.isEmpty())
        qCInfo(lcApp).noquote() << "said:" << message;
    m_message = message;
    m_messageStays = wentWrong;
    emit messageChanged();
}

// Time to notice the line and to read it, and for a notice with a button the
// time to reach that too.
int Backend::messageLasts() const {
    using std::chrono::milliseconds;
    using namespace std::chrono_literals;
    if (m_message.isEmpty() || m_messageStays)
        return 0;
    const milliseconds least = messageAction().isEmpty() ? milliseconds(4s) : milliseconds(15s);
    const milliseconds toRead(4s + m_message.size() * 50ms);
    return static_cast<int>(std::clamp(toRead, least, milliseconds(20s)).count());
}

void Backend::dismissMessage() { say({}); }

void Backend::addUrls(const QList<QUrl> &urls) {
    lookForLibrary();
    if (!m_library || urls.isEmpty())
        return;
    QStringList paths;
    for (const QUrl &url : urls)
        paths << (url.isLocalFile() ? url.toLocalFile() : url.toString());
    ++m_jobs;
    setStatus(tr("Adding books…"));

    // Hashing and copying a shelf of books takes a while, so it happens on a
    // worker with its own connection to the library. Closing the window
    // meanwhile leaves the app running until the last book is in.
    const QString root = m_library->root();
    // Whether a Calibre library is read as one is the Calibre plugin's to
    // say; off, it is a folder of books, and the summary says so.
    const CalibrePlugin &calibre = m_plugins.calibre();
    const ImportOptions options = calibre.importOptions();
    const bool calibreLeftOut = !options.calibre && std::ranges::any_of(paths, [](const QString &path) {
        return QFileInfo(path + "/metadata.db").isFile();
    });
    QPointer<Backend> self(this);
    QThreadPool::globalInstance()->start([self, root, paths, options, calibreLeftOut] {
        QEventLoopLocker locker;
        const FreedMemory::AfterJob after; // (#349)
        ImportSummary summary;
        Library library(root);
        QString error;
        if (!library.open(&error)) {
            summary.problems << error;
        } else {
            summary = importBooks(library, paths, [self](int done, int total) {
                QMetaObject::invokeMethod(
                    qApp, [self, done, total] { if (self) self->setStatus(Backend::tr("Adding %1 of %2…").arg(done).arg(total)); },
                    Qt::QueuedConnection);
            }, options);
        }
        QMetaObject::invokeMethod(
            qApp, [self, summary, calibreLeftOut] { if (self) self->importFinished(summary, calibreLeftOut); }, Qt::QueuedConnection);
    });
}

void Backend::setStatus(const QString &status) {
    m_status = status;
    emit busyChanged();
}

void Backend::importFinished(const ImportSummary &summary, bool calibreLeftOut) {
    --m_jobs;
    setStatus({});
    QList<qint64> came;
    for (const ImportSummary::Item &item : summary.items)
        if (item.id > 0 && !item.duplicate)
            came << item.id;
    putInShownCollection(came);
    reload();
    sayOutcome(importLines(summary, calibreLeftOut).join("\n"), summary.needsReading());
    if (summary.lastId && summary.added + summary.joined + summary.duplicates == 1)
        emit bookAdded(summary.lastId);
    // A Calibre library that came in needs no offering any more.
    if (!summary.calibreLibraries.isEmpty()) {
        for (const QString &library : summary.calibreLibraries)
            m_plugins.calibre().answer(library, "imported");
        lookForCalibre(false);
    }
}

void Backend::remove(qint64 id, bool lent) {
    if (m_library)
        if (const auto removed = BookRemoval::remove(*m_library, id, lent ? Loans::Lent::RemoveAnyway : Loans::Lent::Refuse); !removed)
            say(removed.error().text());
    reload();
}

QString Backend::lentOut(qint64 id) const {
    const auto refused = m_library ? BookRemoval::refusal(*m_library, id) : std::nullopt;
    return refused ? refused->text() : QString();
}

QVariantMap Backend::reading(qint64 id) const {
    const auto book = m_library ? m_library->book(id) : std::nullopt;
    if (!book)
        return {};
    return {{"shelf", book->shelf}, {"rating", book->rating}, {"finished", book->finished}, {"paper", book->paper},
            {"hasFile", !book->formats.isEmpty()}};
}

qint64 Backend::newEntry(const QVariantMap &details) {
    BookMeta meta;
    meta.title = details.value("title").toString().simplified();
    lookForLibrary();
    if (!m_library || meta.title.isEmpty())
        return 0;
    const Library::Added added = m_library->addEntry(meta, details.value("paper").toBool());
    if (!added.error.isEmpty()) {
        say(added.error);
        return 0;
    }
    putInShownCollection({added.id});
    // The rest goes in the way an edit does.
    saveDetails(added.id, details);
    return added.id;
}

QVariantList Backend::plugins() const {
    QVariantList list;
    for (const PluginInfo &plugin : m_plugins.known())
        list << QVariantMap{{"id", plugin.id}, {"name", plugin.name}, {"kind", plugin.kind}, {"origin", plugin.origin},
                            {"version", plugin.version}, {"author", plugin.author}, {"description", plugin.description},
                            {"fields", plugin.fields}, {"enabled", plugin.enabled}, {"problem", plugin.problem},
                            {"switchable", plugin.switchable}, {"permissions", plugin.permissions}};
    return list;
}

void Backend::setPluginEnabled(const QString &id, bool enabled) {
    if (!m_plugins.setEnabled(id, enabled))
        return;
    emit pluginsChanged();
    // Switching Calibre changes what is found: its plugins and libraries
    // appear when it goes on, and are gone when it goes off.
    if (id == CalibrePlugin::id) {
        loadPlugins(false);
        lookForCalibre(false);
    }
}

void Backend::stopLookUp() {
    // The sources go first: one of them listens to the AI.
    for (MetadataSource *source : std::as_const(m_sources)) {
        source->disconnect(this);
        delete source;
    }
    m_sources.clear();
    m_sourceStates.clear();
    m_aiSource = nullptr;
    m_aiAsked = false;
    if (m_lookUpAi)
        m_lookUpAi->cancel();
    m_lookUpAi.reset();
    m_candidates.clear();
    m_pendingSources = 0;
    m_searchProblem.clear();
    emit candidatesChanged();
}
