#pragma once

#include <QByteArray>
#include <QDate>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>

// A run of Omabook as Sentry's release health counts it (#326, ADR 0017): when
// it started, how long it ran, how it ended and whether it logged an error, by
// the install's random id, and nothing more. What is sent of it is made with
// the reports' events (reportevent.h); here it waits until it could be sent.
namespace Reports {

struct Run {
    // Sentry's "errored" is not one of these: it is a run with errors.
    enum class Status { Ok, Exited, Crashed };

    QString id;        // a UUID, random for each run
    QString installId; // the install's, when the run started
    QDateTime started;
    QString release;
    QString environment;
    Status status = Status::Ok;
    int errors = 0;
    qint64 milliseconds = 0; // how long it ran, once it ended
    // Of what waits here, none of it sent: whether Sentry has had the run's
    // start, whether there is more to say, whether no more will come, and
    // which writing of it this is.
    bool announced = false;
    bool due = true;
    bool over = false;
    int revision = 0;
};
[[nodiscard]] Run newRun(const QString &installId, const QString &release, const QString &environment, const QDateTime &now);

// Whole or not at all, and for this person alone.
bool writeWhole(const QString &path, const QByteArray &contents);

// The runs waiting in the reports' folder, each a file of the process that owns
// it: only that one sends it, so no start is counted twice.
class Runs {
public:
    explicit Runs(QString folder);

    // True the first time on `today` for this release and install: a command's
    // runs are counted no oftener, however many a script makes.
    [[nodiscard]] bool claimDay(const QString &release, const QString &installId, const QDate &today) const;

    // Keeps a new run of `process`; its file, or nothing where it couldn't be written.
    [[nodiscard]] QString keep(const Run &run, qint64 process) const;
    // The files of the runs waiting, the oldest first.
    [[nodiscard]] QStringList files() const;
    [[nodiscard]] static std::optional<Run> read(const QString &file);
    [[nodiscard]] static qint64 ownerOf(const QString &file);
    // Writes more of a run, which is then to be sent. Never one that is gone:
    // what was thrown away stays so.
    bool change(const QString &file, const std::function<void(Run &)> &edit) const;
    // Makes another process's run `process`'s; nothing where someone else took it first.
    [[nodiscard]] QString take(const QString &file, qint64 process) const;

    struct Waiting {
        QString file;
        Run run;
    };
    // The next run of `process` with something to send. Drops, of any process,
    // those too old to be taken and those of an id the install no longer has.
    [[nodiscard]] std::optional<Waiting> due(qint64 process, const QString &installId, const QDateTime &now) const;
    // Sentry took the run as it was written the `revision`th time. False where
    // that couldn't be noted.
    [[nodiscard]] bool sent(const QString &file, int revision) const;
    static void drop(const QString &file);
    void forget() const;

    // More than these waiting, and the oldest go.
    static constexpr int mostWaiting = 30;
    // Sentry takes no run that started longer ago than this.
    static constexpr int daysKept = 5;

private:
    QString m_folder;
};

} // namespace Reports
