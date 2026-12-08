#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QThread>
#include <atomic>
#include <chrono>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>

#include "failure.h"
#include "graph.h"
#include "graphbuilt.h"
#include "hubai.h"
#include "hublinks.h"
#include "hubschedule.h"
#include "hubstreak.h"
#include "hubworkchoice.h"
#include "hubworklog.h"

class HubKeeper;
class HubRequests;
class Library;

// The hub's long work for its libraries (#192, ADR 0011, 0013): the
// knowledge graph of each new book built whole, by the quick model the hub's
// own settings give (HubPlace::settings, through the registry, ADR 0008), so
// nothing goes to someone else's computer unless they allow hosted for quick
// work. Its results are graph facts in the library's change log, and reach
// the person's computers by the normal sync with the hub; a book's graph is
// placed where it was learned, so a reader still sees none of it past their
// own place. Beside them goes who built it and when (GraphBuilt, #219): the
// hub begins a job saying it is building the book's graph, so a computer
// doesn't begin it too, and ends it saying it built it, or stopped.
//
// One job at a time, a book each, keyed by the book, its file, the
// capability and the model: a job done is never done again, one that failed
// is tried again an hour on. Its model is asked over a copy of the library
// (HubKeeper::copy), on a thread of its own, while the daemon goes on
// answering; then, in the keeper's lock, after a moment snapshot (ADR 0014),
// its answers are laid into the library the way they were into the copy, all
// in one turn. So a job cancelled, failed or overtaken by a change to the
// same book leaves nothing of itself behind.
//
// Jobs that keep failing for a reason that is the hub's, not the book's, stop
// the work (HubStreak, #329), and a book that keeps failing for one of its own
// is left alone; both until a person says to try again or the settings change.
//
// Asked over the daemon's socket, and through a computer's session:
//   {"request": "work"}: what it is doing and has done (status());
//   {"request": "work-retry"}: the failures forgotten and the work taken up again ({"retried": how many failed});
//   {"request": "work-cancel"}: the job under way stopped ({"cancelled": whether there was one}).
class HubWork {
public:
    // One book's graph to build.
    struct Job {
        QString library; // the keeper's name for it
        qint64 book = 0; // its number there
        QString id;      // its global id, the same on every computer
        QString title;
        QString hash;  // of the file it is read from
        QString model; // what builds it: the provider, and its model when one is named
        // What makes two jobs the same: the book, its file, the capability and the model.
        [[nodiscard]] QString key() const;
    };

    // A book of one of the keeper's libraries.
    struct Subject {
        QString library;
        qint64 book = 0;
        QString title;
    };
    // The job under way, and how far it got.
    struct Under {
        Subject job;
        int done = 0;
        int total = 0;
    };
    // How the work stands, book by book, for what may be told of it to be
    // chosen from (HubReport, #335).
    struct Standing {
        std::optional<Under> running;
        QList<Subject> waiting;
        bool unavailable = false; // the hub has no model for it
        QList<HubWorkLog::Kept> failed;
    };

    static constexpr std::chrono::hours retry = HubWorkLog::retry;
    // A job cancelled waits this long before it is taken up again.
    static constexpr std::chrono::hours rest = HubWorkLog::rest;

    // Keeps when each job was done in `stateFolder`, works in a folder there,
    // and reads the hub's AI from `settingsFile`. Each book's graph is said to
    // be built by `name` (GraphBuilt), the hub as it calls itself.
    HubWork(HubKeeper &keeper, QString stateFolder, QString settingsFile, QString name = HubLinks::thisComputer());
    ~HubWork();
    HubWork(const HubWork &) = delete;
    HubWork &operator=(const HubWork &) = delete;
    HubWork(HubWork &&) = delete;
    HubWork &operator=(HubWork &&) = delete;

    // Looks through the libraries for what is due and starts the first job,
    // unless one is under way: back at once, the job beside the daemon.
    [[nodiscard]] std::expected<void, Failure> look();
    // The schedule's job: look().
    [[nodiscard]] HubSchedule::Job job();
    // Stops the job under way, keeping nothing of it; false when none was.
    bool cancel();
    // Forgets what failed and goes on at once (#329): how many failures were forgotten.
    int retryNow();
    // The hub's AI is about to change (#329): the job under way is let go of, unrecorded, so nothing more goes the old way.
    void stopForChange();
    // What waits for its graph, and about how much that sends, for a yes to hosted work: every book with a file
    // no model has done or skipped, its requests and characters reckoned from a few of them; of the libraries
    // `choice` covers, else of those the work covers now.
    [[nodiscard]] std::expected<HubAi::Waiting, Failure> waiting();
    [[nodiscard]] std::expected<HubAi::Waiting, Failure> waiting(const HubWorkChoice &choice);
    // Works as `choice` says from now on (#329): on or off, which libraries, a pause. Every library, without.
    void follow(std::function<HubWorkChoice()> choice) { m_choice = std::move(choice); }
    // The choice changed: a job under way that it no longer covers is let go of, and the work looks again.
    void reconsider();
    [[nodiscard]] bool busy() const;

    // {"running": {library, book, title, kind: "graph", capability: "quick",
    //  model, done, total, started} while a job is under way, "waiting": how
    //  many more are due, "unavailable": the quick capability's status when
    //  the hub has no model for it, "last": [{library, book, title, outcome
    //  ("done", "skipped", "failed", "cancelled"), at, said}], the latest first,
    //  "stopped" while the work is stopped (HubStreak::toJson, with "waiting"), "choice" (HubWorkChoice::toJson),
    //  "given_up": {count, title and said of the latest} for books left alone}.
    [[nodiscard]] QJsonObject status() const;
    [[nodiscard]] Standing standing() const;
    // "work", "work-retry" and "work-cancel".
    void addTo(HubRequests &requests);

private:
    struct Started {
        Job job;
        QString path;                     // the file it is read from
        std::optional<GraphPlace> before; // how far its graph was built when the job began
        int total = 0;                    // the requests it is expected to take
    };
    struct Result {
        QStringList answers; // the model's, in the order asked
        std::optional<Failure> failure;
        bool cancelled = false;
    };

    [[nodiscard]] std::expected<QList<Job>, Failure> due(const QString &model, const HubWorkChoice &choice);
    // looked() at once, after the request that asked is answered.
    void lookSoon();
    // The job made ready in its library; nothing when there is nothing to do for it.
    [[nodiscard]] std::optional<Started> prepare(const Job &job);
    [[nodiscard]] std::expected<void, Failure> start(const Started &started);
    // On the worker: the model asked over the copy.
    [[nodiscard]] Result run(const Started &started);
    // Back on the daemon's thread.
    void finish(const Started &started, const Result &result);
    [[nodiscard]] std::expected<QJsonObject, Failure> lay(const Started &started, const QStringList &answers);
    void note(const Job &job, const QString &outcome, const QString &said = {}, const QString &code = {});
    void failed(const Job &job, const Failure &why);
    // The stop and the failures forgotten.
    int forgetFailures();
    // What the library says of the book's graph now: that this hub is building it, built it or stopped.
    [[nodiscard]] GraphBuilt::Mark says(GraphBuilt::State state) const;

    HubKeeper &m_keeper;
    HubWorkLog m_log; // what it has done
    HubStreak m_streak;
    QString m_scratch, m_settings, m_name;
    std::function<HubWorkChoice()> m_choice = [] { return HubWorkChoice(); };
    std::unique_ptr<Library> m_copy; // the worker's while it runs
    std::atomic_bool m_stop{false};
    bool m_dropped = false;    // the job under way was let go of for a change to the AI
    mutable std::mutex m_lock; // guards what the worker tells of its progress, and what status() reads
    std::optional<Started> m_running;
    QDateTime m_since;
    int m_done = 0;
    QList<Job> m_waiting; // the others due, as it last looked
    QJsonObject m_unavailable;
    QObject m_context; // the daemon's thread, which the worker hands its result back to
    std::unique_ptr<QThread> m_thread;
};
