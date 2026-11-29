#pragma once

#include <QFuture>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <atomic>
#include <memory>

#include "aiupdate.h"

class Backend;
class Settings;

// Bringing books up to date with newer AI features, from the window
// (aiupdate.h): which books are behind, what it would send, and the work
// itself beside the window until it is done or stopped. Nothing is sent until
// start() is called on a plan that was shown, and after an update that raised
// a version it is offered once.
class AiUpdateDesk : public QObject {
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(AiUpdateDesk)
    // The books behind, as of the last look(): [{bookId, title, gains: [..]}].
    Q_PROPERTY(QVariantList behind READ behind NOTIFY behindChanged)
    // Goes up whenever gains() may answer otherwise.
    Q_PROPERTY(int revision READ revision NOTIFY behindChanged)
    // Whether to offer it now: after an update, once.
    Q_PROPERTY(bool offered READ offered NOTIFY offeredChanged)
    // What the choice made would send: {books, requests, tokens, skipped: [{title, why}]}.
    Q_PROPERTY(QVariantMap plan READ plan NOTIFY planChanged)
    Q_PROPERTY(bool planning READ planning NOTIFY planChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    // While at work: {index, total, title, requests}.
    Q_PROPERTY(QVariantMap progress READ progress NOTIFY progressChanged)
    // When it is over: {books, requests, times, connections, chapters, stopped, problems}.
    Q_PROPERTY(QVariantMap summary READ summary NOTIFY busyChanged)

public:
    AiUpdateDesk(Backend *backend, Settings *settings);
    ~AiUpdateDesk() override;

    [[nodiscard]] QVariantList behind() const { return m_behind; }
    [[nodiscard]] int revision() const noexcept { return m_revision; }
    [[nodiscard]] bool offered() const noexcept { return m_offered; }
    [[nodiscard]] QVariantMap plan() const { return m_shown; }
    [[nodiscard]] bool planning() const noexcept { return m_planning; }
    [[nodiscard]] bool busy() const noexcept { return m_busy; }
    [[nodiscard]] QVariantMap progress() const { return m_progress; }
    [[nodiscard]] QVariantMap summary() const { return m_summary; }

    // Looks which books are behind, beside the window.
    Q_INVOKABLE void look();
    // What one book would gain, empty when it is up to date or not yet looked
    // at: it is then looked at, and revision goes up when there is something.
    Q_INVOKABLE QStringList gains(qint64 bookId);
    // Works out what it would send to bring these up to date: "selected" (the
    // book with this id), "shown" (what the shelf shows now) or "behind".
    Q_INVOKABLE void consider(const QString &which, qint64 selectedId);
    // Does what the plan shown says.
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    // The offer was taken or turned down.
    Q_INVOKABLE void answerOffer();

signals:
    void behindChanged();
    void offeredChanged();
    void planChanged();
    void busyChanged();
    void progressChanged();

private:
    // Whether there is anything to look at, seen without opening a book.
    [[nodiscard]] bool processed() const;
    void forget();

    Backend *m_backend;
    Settings *m_settings;
    QVariantList m_behind;
    QHash<qint64, QStringList> m_gains;
    QSet<qint64> m_asked; // the books looked at since the library last changed
    AiUpdate::Plan m_plan;
    QVariantMap m_shown, m_progress, m_summary;
    bool m_offered = false, m_planning = false, m_busy = false;
    int m_revision = 0;
    int m_considered = 0, m_looked = 0; // the latest of each, so an older answer is dropped
    std::shared_ptr<std::atomic_bool> m_stop = std::make_shared<std::atomic_bool>(false);
    QList<QFuture<void>> m_reading;
    QFuture<void> m_work;
};
