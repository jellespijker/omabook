#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QtTypes>

#include "reportconfig.h"
#include "reportrun.h"
#include "reportscrub.h"

// Everything a report can hold (#17), and a count of a run (#326): a field for
// each thing that may be sent, and no field for anything else. What is made here is all that leaves, and
// every word of it is judged on its way into the JSON that is sent.
namespace Reports {

// What was happening before: a line of the log, as it may be said.
struct Crumb {
    QDateTime when;
    QString level;
    QString category;
    QString plugin;
    QString message;
};

// A part of the program that was loaded where a crash's stack goes through.
struct Image {
    quint64 start = 0;
    quint64 end = 0;
    QString buildId; // in hex, as the linker wrote it
    QString name;    // its file's name, for the system's own parts and omabook
};

// A place on the stack: an address in a crash, with its function where it is
// Omabook's own (crashnames.h), or a line of the source in a logged error.
struct Frame {
    quint64 address = 0;
    QString file;
    int line = 0;
    QString function;
};

// What runs, and on what.
struct System {
    QString release;     // omabook@<version>
    QString environment; // release or dev
    QString program;     // window, cli or mcp
    QString os;
    QString osVersion;
    QString kernel;
    QString arch;
    QString qt;
};
[[nodiscard]] System thisSystem(const Build &build, const QString &program);

struct Event {
    QString id; // 32 hex digits
    QDateTime when;
    QString level; // fatal, error or warning
    QString category;
    QString message;
    QString plugin;
    QString signal;      // the signal of a crash: SIGSEGV, ...
    bool sent = false;   // the signal came from another process, not a fault of this one
    QString exception;   // the type of an exception nothing caught
    QList<Frame> frames; // the innermost first
    QList<Image> images;
    QList<Crumb> crumbs; // the oldest first
    System system;
};
[[nodiscard]] QString newEventId();

// The parts of Omabook a report names (the log's categories); empty for any other.
[[nodiscard]] QString reportCategory(const QString &category);

// The event as Sentry takes it, every text judged against `place`. It names no
// user and no computer; who sends it is added by envelope().
[[nodiscard]] QJsonObject toJson(const Event &event, const ReportScrub::Place &place);

// The request's body for that event: Sentry's envelope, with the install's own
// random id, and Sentry told to keep no address of the sender.
[[nodiscard]] QByteArray envelope(QJsonObject event, const QString &installId, const QDateTime &sentAt);

// The request's body for a run as it stands: Sentry's envelope with one session
// update, which names no user but by the install's id and carries no address.
[[nodiscard]] QByteArray sessionEnvelope(const Run &run, const QDateTime &sentAt);

// Sentry's name for the debug file of a part with this build id.
[[nodiscard]] QString debugId(const QString &buildId);

} // namespace Reports
