#include "styledesk.h"

#include <QCoreApplication>
#include <QEventLoopLocker>
#include <QPointer>
#include <QtConcurrent>
#include <algorithm>

#include "library.h"
#include "log.h"
#include "settings.h"
#include "styledescribe.h"
#include "styleprofile.h"
#include "tenancy.h"

using namespace Qt::StringLiterals;

namespace {

// A book of a library as its files are now.
[[nodiscard]] QString keyOf(const Library &library, qint64 bookId) {
    QString key = library.root() + u'\n' + QString::number(bookId);
    for (const FormatFile &file : library.formatFiles(bookId))
        key += u'\n' + file.hash;
    return key;
}

// Whether chapters the reader has finished parts of are still to be described.
[[nodiscard]] bool undescribed(const StyleProfile::Profile &profile) {
    return profile.counts.words > 0 && (profile.chapters.isEmpty() || profile.chapters.last().end.section + 1 < profile.sectionsRead);
}

} // namespace

StyleDesk::StyleDesk(Settings *settings, LibraryOf library, AiRegistry::Answerer ai, QObject *parent)
    : QObject(parent), m_settings(settings), m_library(std::move(library)), m_ai(std::move(ai)) {
    connect(m_settings, &Settings::changed, this, &StyleDesk::bump);
}

StyleDesk::~StyleDesk() {
    // The workers hold libraries of their own; they are asked to stop and waited for.
    m_stop->store(true);
    m_measuring.waitForFinished();
    m_describe.waitForFinished();
}

void StyleDesk::bump() {
    ++m_revision;
    emit changed();
}

QVariantMap StyleDesk::book(qint64 bookId) {
    const Library *library = m_library ? m_library() : nullptr;
    if (!library || bookId <= 0 || !library->book(bookId))
        return {{u"state"_s, u"none"_s}};
    const auto [profile, waiting] = shown(*library, Graph::ofReader(*library, bookId), bookId);
    QVariantMap map = StyleProfile::toJson(profile).toVariantMap();
    QString state = u"ready"_s;
    if (!profile.begun)
        state = StyleProfile::readable(*library, bookId) ? u"unread"_s : u"none"_s;
    else if (!profile.measured)
        state = waiting ? u"measuring"_s : u"none"_s;
    map.insert(u"state"_s, state);
    map.insert(u"describable"_s,
               state == u"ready"_s && undescribed(profile) && AiRegistry::status(*m_settings, Capability::Quick).available);
    return map;
}

QVariantMap StyleDesk::author(const QString &name, const QString &tenant) {
    const Library *library = m_library ? m_library() : nullptr;
    if (!library || name.isEmpty())
        return {};
    const auto chosen = tenant.isEmpty() ? std::nullopt : std::optional(Tenancy::chosen(*library, tenant));
    const Graph graph = chosen && *chosen ? Graph::forTenant(*library, **chosen) : Graph::ofLibrary(*library);
    bool waiting = false;
    QList<StyleProfile::Profile> profiles;
    for (const qint64 bookId : StyleProfile::booksOf(graph, name)) {
        const Shown one = shown(*library, graph, bookId);
        profiles << one.profile;
        waiting = one.waiting || waiting;
    }
    QVariantMap map = StyleProfile::together(profiles).toVariantMap();
    const bool begun = std::ranges::any_of(profiles, &StyleProfile::Profile::begun);
    QString state = u"ready"_s;
    if (map.value(u"books"_s).toList().isEmpty()) {
        state = begun ? u"none"_s : u"unread"_s;
        if (waiting)
            state = u"measuring"_s;
    }
    map.insert(u"state"_s, state);
    return map;
}

StyleDesk::Shown StyleDesk::shown(const Library &library, const Graph &graph, qint64 bookId) {
    Shown one{.profile = StyleProfile::of(graph, bookId, false), .waiting = false};
    if (!one.profile.begun)
        return one;
    one.waiting = queue(library, bookId);
    if (!one.profile.measured)
        if (const auto unkept = m_unkept.constFind(keyOf(library, bookId)); unkept != m_unkept.cend())
            one.profile = StyleProfile::ofUnkept(graph, bookId, *unkept);
    return one;
}

bool StyleDesk::queue(const Library &library, qint64 bookId) {
    const QString key = keyOf(library, bookId);
    if (m_failed.contains(key) || !StyleProfile::readable(library, bookId) || StyleProfile::kept(library, bookId))
        return false;
    // Measured already, and the graph still has no book to keep it with.
    if (m_unkept.contains(key) && !Graph(library).hasBookNode(bookId))
        return false;
    if (!m_queued.contains(bookId)) {
        m_queued << bookId;
        // Once whoever asked has its answer.
        QMetaObject::invokeMethod(this, &StyleDesk::measureNext, Qt::QueuedConnection);
    }
    return true;
}

void StyleDesk::measureNext() {
    const Library *library = m_library ? m_library() : nullptr;
    if (m_busy || m_queued.isEmpty() || !library)
        return;
    m_busy = true;
    const qint64 bookId = m_queued.first();
    const QString root = library->root();
    const QString key = keyOf(*library, bookId);
    const QPointer<StyleDesk> self(this);
    m_measuring = QtConcurrent::run([self, root, key, bookId] {
        Library own(root);
        QString problem = u"the library could not be opened"_s;
        std::optional<StyleProfile::Measured> unkept;
        if (own.open(&problem)) {
            problem.clear();
            if (Graph(own).hasBookNode(bookId)) {
                if (const auto kept = StyleProfile::keep(own, bookId); !kept)
                    problem = kept.error().text();
            } else if (const auto found = StyleProfile::measured(own, bookId)) {
                unkept = *found;
            } else {
                problem = found.error().text();
            }
        }
        QMetaObject::invokeMethod(qApp, [self, key, bookId, problem, unkept] {
            if (!self)
                return;
            if (!problem.isEmpty()) {
                self->m_failed.insert(key);
                qCWarning(lcApp).noquote() << "The style of book" << bookId << "couldn't be measured:" << problem;
            }
            if (unkept)
                self->m_unkept.insert(key, *unkept);
            self->m_queued.removeAll(bookId);
            self->m_busy = false;
            self->bump();
            self->measureNext();
        });
    });
}

void StyleDesk::describe(qint64 bookId) {
    const Library *library = m_library ? m_library() : nullptr;
    if (!library || m_describing != 0)
        return;
    m_describing = bookId;
    m_problem.clear();
    m_stop->store(false);
    bump();
    const QString root = library->root();
    const StyleDescribe::Asker ask = StyleDescribe::waiting(m_ai);
    const std::shared_ptr<std::atomic_bool> stop = m_stop;
    const QPointer<StyleDesk> self(this);
    m_describe = QtConcurrent::run([self, root, bookId, ask, stop] {
        // Closing the window meanwhile leaves the app running until the
        // request under way is answered and kept.
        const QEventLoopLocker locker;
        Library own(root);
        QString problem;
        if (own.open(&problem)) {
            const auto done = StyleDescribe::describe(own, bookId, false, false, ask, [stop] { return stop->load(); });
            problem = done ? done->problems.join(u' ') : done.error().text();
        }
        QMetaObject::invokeMethod(qApp, [self, problem] {
            if (!self)
                return;
            self->m_describing = 0;
            self->m_problem = problem;
            self->bump();
        });
    });
}

void StyleDesk::stop() { m_stop->store(true); }
