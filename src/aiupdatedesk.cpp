#include "aiupdatedesk.h"

#include <QCoreApplication>
#include <QEventLoopLocker>
#include <QPointer>
#include <QtConcurrent>
#include <algorithm>

#include "backend.h"
#include "settings.h"
#include "styledescribe.h"

using namespace Qt::StringLiterals;

namespace {

// The window's model asked on the thread that does the work, waiting for it.
[[nodiscard]] GraphBuild::Asker askerOf(StyleDescribe::Asker waiting) {
    return [waiting = std::move(waiting)](const AiRequest &request, QString *answer, QString *why) {
        const auto got = waiting(request);
        if (got)
            *answer = *got;
        else
            *why = got.error().text();
        return got.has_value();
    };
}

[[nodiscard]] QVariantMap shown(const AiUpdate::Plan &plan) {
    QVariantList skipped;
    QStringList gains;
    for (const AiUpdate::Plan::Item &item : plan.items) {
        if (!item.skipped.isEmpty())
            skipped << QVariantMap{{u"title"_s, item.title}, {u"why"_s, item.skipped}};
        gains += item.gains;
    }
    gains.removeDuplicates();
    return {{u"books"_s, plan.books},
            {u"requests"_s, plan.requests},
            {u"tokens"_s, plan.tokens()},
            {u"gains"_s, gains},
            {u"skipped"_s, skipped}};
}

[[nodiscard]] QVariantMap shown(const AiUpdate::Behind &behind) {
    return {{u"bookId"_s, behind.book}, {u"title"_s, behind.title}, {u"gains"_s, behind.gains}};
}

} // namespace

AiUpdateDesk::AiUpdateDesk(Backend *backend, Settings *settings) : QObject(backend), m_backend(backend), m_settings(settings) {
    connect(backend, &Backend::revisionChanged, this, &AiUpdateDesk::forget);
}

AiUpdateDesk::~AiUpdateDesk() {
    // The workers hold libraries of their own; they are asked to stop and waited for.
    m_stop->store(true);
    for (QFuture<void> &reading : m_reading)
        reading.waitForFinished();
    m_work.waitForFinished();
}

void AiUpdateDesk::forget() {
    m_asked.clear();
    ++m_revision;
    emit behindChanged();
}

bool AiUpdateDesk::processed() const {
    const Library *library = m_backend->library();
    return library && AiVersions::anything(*library);
}

void AiUpdateDesk::look() {
    const int asked = ++m_looked;
    if (!processed()) {
        m_behind.clear();
        emit behindChanged();
        return;
    }
    const QString root = m_backend->library()->root();
    const QPointer<AiUpdateDesk> self(this);
    m_reading.removeIf([](const QFuture<void> &one) { return one.isFinished(); });
    m_reading << QtConcurrent::run([self, root, asked] {
        Library own(root);
        QVariantList behind;
        if (own.open())
            for (const AiUpdate::Behind &one : AiUpdate::behind(own))
                behind << shown(one);
        QMetaObject::invokeMethod(qApp, [self, behind, asked] {
            if (!self || asked != self->m_looked)
                return;
            self->m_behind = behind;
            ++self->m_revision;
            emit self->behindChanged();
            const QString versions = AiVersions::signature();
            if (!behind.isEmpty() && self->m_settings->aiUpdatesOffered() != versions) {
                self->m_settings->setAiUpdatesOffered(versions);
                self->m_offered = true;
                emit self->offeredChanged();
            }
        });
    });
}

QStringList AiUpdateDesk::gains(qint64 bookId) {
    if (bookId <= 0 || m_asked.contains(bookId) || !processed())
        return m_gains.value(bookId);
    m_asked << bookId;
    const QString root = m_backend->library()->root();
    const QPointer<AiUpdateDesk> self(this);
    m_reading.removeIf([](const QFuture<void> &one) { return one.isFinished(); });
    m_reading << QtConcurrent::run([self, root, bookId] {
        Library own(root);
        QStringList gains;
        if (own.open())
            for (const AiUpdate::Behind &one : AiUpdate::behind(own, QList<qint64>{bookId}))
                gains = one.gains;
        QMetaObject::invokeMethod(qApp, [self, bookId, gains] {
            if (!self || self->m_gains.value(bookId) == gains)
                return;
            self->m_gains.insert(bookId, gains);
            ++self->m_revision;
            emit self->behindChanged();
        });
    });
    return m_gains.value(bookId);
}

void AiUpdateDesk::consider(const QString &which, qint64 selectedId) {
    const Library *library = m_backend->library();
    if (!library || m_busy)
        return;
    std::optional<QList<qint64>> books;
    if (which == "selected"_L1) {
        books = QList<qint64>{selectedId};
    } else if (which == "shown"_L1) {
        books.emplace();
        for (int row = 0; row < m_backend->books()->count(); ++row)
            *books << m_backend->books()->idAt(row);
    }
    m_planning = true;
    m_plan = {};
    m_shown.clear();
    m_summary.clear();
    emit planChanged();
    emit busyChanged();
    const int asked = ++m_considered;
    const QString root = library->root();
    const QPointer<AiUpdateDesk> self(this);
    m_reading.removeIf([](const QFuture<void> &one) { return one.isFinished(); });
    m_reading << QtConcurrent::run([self, root, books, which, asked] {
        Library own(root);
        AiUpdate::Plan plan;
        if (own.open()) {
            // Of the books shown, those behind; the others have nothing to say.
            QList<qint64> chosen = books.value_or(QList<qint64>());
            if (which != "selected"_L1) {
                chosen.clear();
                for (const AiUpdate::Behind &one : AiUpdate::behind(own, books))
                    chosen << one.book;
            }
            plan = AiUpdate::plan(own, chosen);
        }
        QMetaObject::invokeMethod(qApp, [self, plan, asked] {
            if (!self || asked != self->m_considered)
                return;
            self->m_plan = plan;
            self->m_shown = shown(plan);
            self->m_planning = false;
            emit self->planChanged();
        });
    });
}

void AiUpdateDesk::start() {
    const Library *library = m_backend->library();
    if (!library || m_busy || m_planning || m_plan.books == 0)
        return;
    m_busy = true;
    m_stop->store(false);
    m_progress = {{u"index"_s, 0}, {u"total"_s, m_plan.books}, {u"title"_s, QString()}, {u"requests"_s, 0}};
    emit busyChanged();
    emit progressChanged();
    const QString root = library->root();
    const AiUpdate::Plan plan = m_plan;
    const std::shared_ptr<std::atomic_bool> stop = m_stop;
    const GraphBuild::Asker ask = askerOf(StyleDescribe::waiting(m_backend->aiFactory()));
    const QPointer<AiUpdateDesk> self(this);
    m_work = QtConcurrent::run([self, root, plan, stop, ask] {
        // Closing the window meanwhile leaves the app running until the
        // request under way is answered and laid in.
        const QEventLoopLocker locker;
        Library own(root);
        AiUpdate::Done done;
        if (own.open())
            done = AiUpdate::run(
                own, plan, ask, [stop] { return stop->load(); },
                [self](int index, int total, const QString &title, const AiUpdate::Done &soFar) {
                    const QVariantMap progress{
                        {u"index"_s, index + 1}, {u"total"_s, total}, {u"title"_s, title}, {u"requests"_s, soFar.requests}};
                    QMetaObject::invokeMethod(qApp, [self, progress] {
                        if (!self)
                            return;
                        self->m_progress = progress;
                        emit self->progressChanged();
                        emit self->m_backend->graphJobs()->grown();
                    });
                });
        const QVariantMap summary = done.toJson().toVariantMap();
        QMetaObject::invokeMethod(qApp, [self, summary] {
            if (!self)
                return;
            self->m_summary = summary;
            self->m_busy = false;
            self->m_plan = {};
            self->m_shown.clear();
            emit self->planChanged();
            emit self->busyChanged();
            emit self->m_backend->graphJobs()->grown();
            self->forget();
            self->look();
        });
    });
}

void AiUpdateDesk::stop() { m_stop->store(true); }

void AiUpdateDesk::answerOffer() {
    if (!m_offered)
        return;
    m_offered = false;
    emit offeredChanged();
}
