#include "chronologyhistorydesk.h"

#include <QCoreApplication>
#include <QEventLoopLocker>
#include <QThreadPool>

#include "backend.h"
#include "chronologymodel.h"
#include "historyops.h"
#include "styledescribe.h"

namespace {

// The window's model asked on the thread that does the work, waiting for it.
[[nodiscard]] HistoryOps::Model modelOf(StyleDescribe::Asker waiting) {
    return [waiting = std::move(waiting)](const AiRequest &request, QString *answer, QString *why) {
        const auto got = waiting(request);
        if (got)
            *answer = *got;
        else
            *why = got.error().text();
        return got.has_value();
    };
}

} // namespace

QObject *ChronologyHistory::browser() const { return m_browser; }

void ChronologyHistory::setBrowser(QObject *browser) {
    auto *given = qobject_cast<ChronologyBrowser *>(browser);
    if (given == m_browser)
        return;
    m_browser = given;
    emit browserChanged();
}

Library *ChronologyHistory::library() const {
    Library *window = m_browser ? m_browser->changing() : nullptr;
    return window ? window : m_library;
}

void ChronologyHistory::lookUp(qint64 event) {
    const Library *books = library();
    if (!books || m_busy || event <= 0)
        return;
    m_busy = true;
    emit busyChanged();
    const QString root = books->root();
    const auto *backend = m_browser ? qobject_cast<Backend *>(m_browser->backend()) : nullptr;
    const HistoryOps::Model model = backend ? modelOf(StyleDescribe::waiting(backend->aiFactory())) : HistoryOps::Model{};
    const QPointer<ChronologyHistory> self(this);
    QThreadPool::globalInstance()->start([self, root, event, model] {
        // Closing the window meanwhile leaves the app running until the answer is kept.
        const QEventLoopLocker locker;
        QString problem;
        Library own(root);
        if (own.open())
            if (const auto answer = HistoryOps::lookUp(own, event, model); !answer)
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

bool ChronologyHistory::pick(qint64 event, const QString &id) {
    const Library *books = library();
    if (!books)
        return false;
    const auto answer = HistoryOps::pick(*books, event, id);
    return done(answer ? QString() : answer.error());
}

bool ChronologyHistory::refuse(qint64 event) {
    const Library *books = library();
    if (!books)
        return false;
    const auto answer = HistoryOps::refuse(*books, event);
    return done(answer ? QString() : answer.error());
}

bool ChronologyHistory::done(const QString &problem) {
    if (problem != m_problem) {
        m_problem = problem;
        emit problemChanged();
    }
    if (m_browser)
        m_browser->refresh();
    return problem.isEmpty();
}
