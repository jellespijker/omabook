#include "referencechoicedesk.h"

#include <QCoreApplication>
#include <QEventLoopLocker>
#include <QJsonArray>
#include <QThreadPool>
#include <algorithm>

#include "backend.h"
#include "graphmodel.h"
#include "referenceops.h"
#include "referenceworks.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] Library *libraryOf(QObject *source) {
    auto *backend = qobject_cast<Backend *>(source);
    return backend ? backend->library() : nullptr;
}

// A work that waits on a thing, with its title and each page's link, for the window.
[[nodiscard]] QVariantMap shown(const QJsonObject &one, const ReferenceLookup::Works &works) {
    const QString work = one.value("work"_L1).toString();
    const auto here = std::ranges::find(works, work, [](const auto &each) { return each->declaration().id; });
    const Reference::Declaration *declared = here == works.end() ? nullptr : &(*here)->declaration();
    QVariantList candidates;
    for (const auto &value : one.value("candidates"_L1).toArray()) {
        const QString id = value.toObject().value("id"_L1).toString();
        candidates << QVariantMap{
            {"id", id}, {"title", value.toObject().value("title"_L1).toString()}, {"link", declared ? declared->linkTo(id) : QString()}};
    }
    return {{"work", work}, {"title", declared && !declared->title.isEmpty() ? declared->title : work}, {"candidates", candidates}};
}

} // namespace

ReferenceChoice::ReferenceChoice(QObject *parent) : QObject(parent) {
    // A lookup beside the window may have asked about the thing meanwhile.
    connect(GraphFeed::instance(), &GraphFeed::changed, this, &ReferenceChoice::read);
}

void ReferenceChoice::setSource(QObject *source) {
    if (source == m_source)
        return;
    m_source = source;
    emit sourceChanged();
    read();
}

void ReferenceChoice::setThing(qint64 thing) {
    if (thing == m_thing)
        return;
    m_thing = thing;
    emit thingChanged();
    if (!m_problem.isEmpty()) {
        m_problem.clear();
        emit problemChanged();
    }
    read();
}

void ReferenceChoice::read() {
    QVariantList waiting;
    const Library *books = libraryOf(m_source);
    if (books && m_thing > 0) {
        const ReferenceLookup::Works works = ReferenceWorks::all();
        for (const auto &value : ReferenceOps::waiting(*books, works).value("waiting"_L1).toArray())
            if (value.toObject().value("thing"_L1).toInteger() == m_thing)
                waiting << shown(value.toObject(), works);
    }
    if (waiting == m_waiting)
        return;
    m_waiting = waiting;
    emit waitingChanged();
}

void ReferenceChoice::pick(const QString &work, const QString &id) {
    const Library *books = libraryOf(m_source);
    if (!books || m_busy || m_thing <= 0)
        return;
    m_busy = true;
    emit busyChanged();
    const QString root = books->root();
    const qint64 thing = m_thing;
    const QPointer<ReferenceChoice> self(this);
    // The page is read again from its work, whose plugin answers on a thread of its own.
    QThreadPool::globalInstance()->start([self, root, thing, work, id] {
        // Closing the window meanwhile leaves the app running until the choice is kept.
        const QEventLoopLocker locker;
        QString problem;
        Library own(root);
        if (own.open())
            if (const auto answer = ReferenceOps::pick(own, thing, work, id, ReferenceWorks::all()); !answer)
                problem = answer.error();
        QMetaObject::invokeMethod(qApp, [self, problem] {
            if (!self)
                return;
            self->m_busy = false;
            emit self->busyChanged();
            self->done(problem);
        });
    });
}

bool ReferenceChoice::refuse(const QString &work) {
    const Library *books = libraryOf(m_source);
    if (!books || m_busy)
        return false;
    const auto answer = ReferenceOps::refuse(*books, m_thing, work, ReferenceWorks::all());
    return done(answer ? QString() : answer.error());
}

bool ReferenceChoice::done(const QString &problem) {
    if (problem != m_problem) {
        m_problem = problem;
        emit problemChanged();
    }
    read();
    GraphFeed::announce();
    return problem.isEmpty();
}
