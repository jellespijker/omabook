#include "styledesk.h"

#include <QCoreApplication>
#include <QEventLoopLocker>
#include <QPointer>
#include <QtConcurrent>
#include <algorithm>

#include "graphcontext.h"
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

// How long after it was told of a book described already the key describes it
// again: while the line saying so is still being read.
constexpr auto offered = std::chrono::seconds(20);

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
    const bool askable = state == u"ready"_s && AiRegistry::status(*m_settings, Capability::Quick).available;
    map.insert(u"describable"_s, askable && undescribed(profile));
    map.insert(u"redescribable"_s, askable && !undescribed(profile) && !profile.chapters.isEmpty());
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

QString StyleDesk::whyNot(qint64 bookId, const QString &key) const {
    if (m_describing != 0)
        return tr("The AI is describing “%1”. Select or open that book and press %2 to stop it.").arg(m_title, key);
    const Library *library = m_library ? m_library() : nullptr;
    if (!library || bookId == 0)
        return tr("Select a book, then press %1 to have the AI describe how it is written.").arg(key);
    if (!library->book(bookId))
        return tr("This is not a book of the library, so there is nothing to describe.");
    if (!StyleProfile::readable(*library, bookId))
        return tr("Omabook can't read the words of this book's files, so there is nothing to describe.");
    if (!GraphContext::reachOf(*library, bookId).any)
        return tr("You haven't begun this book. Read a chapter, then press %1.").arg(key);
    const CapabilityStatus quick = AiRegistry::status(*m_settings, Capability::Quick);
    if (!quick.available)
        return tr("There is no model for quick work to describe it: %1 Choose one on the AI page of Settings.").arg(quick.failure.text());
    return {};
}

void StyleDesk::toggle(qint64 bookId, const QString &key) {
    if (m_describing != 0 && m_describing == bookId) {
        stop();
        emit said(tr("Describing stops once the request under way is answered."), false);
        return;
    }
    if (const QString why = whyNot(bookId, key); !why.isEmpty()) {
        emit said(why, false);
        return;
    }
    const bool again = m_again == bookId && !m_offer.hasExpired();
    describe(bookId, again);
    m_key = key;
    emit said(again ? tr("The AI is describing again the chapters you have read of “%1”. %2 stops it.").arg(m_title, key)
                    : tr("The AI is describing the chapters you have read of “%1”. %2 stops it.").arg(m_title, key),
              false);
}

void StyleDesk::describe(qint64 bookId, bool again) {
    const Library *library = m_library ? m_library() : nullptr;
    const auto book = library ? library->book(bookId) : std::nullopt;
    if (!book || m_describing != 0)
        return;
    m_describing = bookId;
    m_title = book->meta.title;
    m_problem.clear();
    m_key.clear();
    m_again = 0;
    m_stop->store(false);
    bump();
    const QString root = library->root();
    const StyleDescribe::Asker ask = StyleDescribe::waiting(m_ai);
    const std::shared_ptr<std::atomic_bool> stop = m_stop;
    const QPointer<StyleDesk> self(this);
    m_describe = QtConcurrent::run([self, root, bookId, again, ask, stop] {
        // Closing the window meanwhile leaves the app running until the
        // request under way is answered and kept.
        const QEventLoopLocker locker;
        Library own(root);
        QString problem;
        std::expected<StyleDescribe::Done, Failure> done = StyleDescribe::Done{};
        if (own.open(&problem))
            done = StyleDescribe::describe(own, bookId, false, again, ask, [stop] { return stop->load(); });
        else
            done = std::unexpected(Failure::said(problem));
        QMetaObject::invokeMethod(qApp, [self, bookId, again, done] {
            if (self)
                self->tell(bookId, again, done);
        });
    });
}

void StyleDesk::tell(qint64 bookId, bool again, const std::expected<StyleDescribe::Done, Failure> &done) {
    m_describing = 0;
    m_problem = done ? done->problems.join(u' ') : done.error().text();
    bump();
    if (!done || !m_problem.isEmpty()) {
        emit said(m_problem, true);
    } else if (m_stop->load()) {
        emit said(tr("Describing stopped; what was described is kept."), false);
    } else if (done->read == 0) {
        emit said(tr("You haven't finished a chapter of this book yet. Read on, then have it described."), false);
    } else if (done->requests == 0 && !again) {
        m_again = bookId;
        m_offer.setRemainingTime(offered);
        emit said(m_key.isEmpty() ? tr("Already described as far as you have read.")
                                  : tr("Already described as far as you have read. Press %1 again to describe it anew.").arg(m_key),
                  false);
    } else {
        emit said(tr("Described %Ln chapters of “%1”.", "", done->chapters).arg(m_title), false);
    }
}

void StyleDesk::stop() { m_stop->store(true); }
