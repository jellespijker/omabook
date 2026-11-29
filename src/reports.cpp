#include "reports.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cxxabi.h>
#include <deque>
#include <exception>
#include <mutex>
#include <typeinfo>
#include <unistd.h>

#include "crashfile.h"
#include "crashhandler.h"
#include "crashnames.h"
#include "log.h"
#include "reportevent.h"
#include "reportrun.h"

using namespace Qt::StringLiterals;

namespace {

constexpr std::size_t crumbsKept = 30;

struct Session {
    Reports::Setup setup;
    Reports::Address address;
    Reports::System system;
    std::deque<Reports::Crumb> crumbs;
    QSet<QString> said; // the faults reported
    std::unique_ptr<Reports::Courier> courier;
    std::terminate_handler before = nullptr;
    // This run as it is counted; no file where it isn't.
    QString run;
    QElapsedTimer ran;
    int errors = 0;
};

// One for the process, as the signal handlers and Qt's message handler are:
// there while reports are on, and nothing at all otherwise.
struct Held {
    // Recursive: Qt may say something while the session is being set up or reached.
    std::recursive_mutex lock;
    std::unique_ptr<Session> session;
};
Held &held() {
    static Held held;
    return held;
}

// What makes two reports one fault: where it happened and what was said, or
// the stack by each part and how far into it, which is the same in every run.
[[nodiscard]] QString fingerprint(const Reports::Event &event, const ReportScrub::Place &place) {
    QStringList parts{event.category, event.signal, event.exception, ReportScrub::text(event.message, place)};
    for (const Reports::Frame &frame : event.frames.mid(0, 6)) {
        const auto in = std::ranges::find_if(
            event.images, [&frame](const Reports::Image &image) { return frame.address >= image.start && frame.address < image.end; });
        parts << (in == event.images.end() ? frame.file + u':' + QString::number(frame.line)
                                           : in->name + u'+' + QString::number(frame.address - in->start, 16));
    }
    return parts.join(u'|');
}

// From whatever thread has something to send, to the courier's own.
void wake(const Session &session) {
    if (session.courier)
        QMetaObject::invokeMethod(session.courier.get(), &Reports::Courier::send, Qt::QueuedConnection);
}

void keep(const Session &session, const Reports::Event &event) {
    const Reports::Store store(session.setup.folder);
    if (!store.keep(Reports::toJson(event, session.setup.place), fingerprint(event, session.setup.place), QDateTime::currentDateTimeUtc()))
        return;
    wake(session);
}

// An error the run logged: the first is said at once, how many when it ends.
void countError(Session &session) {
    if (session.run.isEmpty() || ++session.errors > 1)
        return;
    if (Reports::Runs(session.setup.folder).change(session.run, [](Reports::Run &run) { run.errors = 1; }))
        wake(session);
}

// One of this session's own reports, if it may have more and hasn't had this one.
void report(Session &session, const Reports::Event &event) {
    // A warning of the views is a report, but no error of the run.
    if (event.level != "warning"_L1)
        countError(session);
    const QString fault = fingerprint(event, session.setup.place);
    if (session.said.size() >= Reports::aSession || session.said.contains(fault))
        return;
    session.said.insert(fault);
    keep(session, event);
}

[[nodiscard]] QString levelOf(QtMsgType type) {
    switch (type) {
    case QtDebugMsg:
        return u"debug"_s;
    case QtInfoMsg:
        return u"info"_s;
    case QtWarningMsg:
        return u"warning"_s;
    case QtCriticalMsg:
        return u"error"_s;
    case QtFatalMsg:
        return u"fatal"_s;
    }
    return u"info"_s;
}

// An error of Omabook's own views, which is a mistake of the program's.
[[nodiscard]] bool viewError(QtMsgType type, const QString &message) {
    return type == QtWarningMsg && message.startsWith("qrc:/"_L1)
           && (message.contains("TypeError:"_L1) || message.contains("ReferenceError:"_L1));
}

// Which plugin a line of the plugins' is about: it begins with its name.
[[nodiscard]] QString pluginIn(const QString &category, const QString &message, const ReportScrub::Place &place) {
    if (category != "plugins"_L1)
        return {};
    static const QRegularExpression name(u"\\A([a-z0-9][a-z0-9-]*)[: ]"_s);
    const QRegularExpressionMatch match = name.match(message);
    return ReportScrub::plugin(match.hasMatch() ? match.captured(1) : u"other"_s, place);
}

void heard(Session &session, QtMsgType type, const QMessageLogContext &context, const QString &message) {
    const bool view = viewError(type, message);
    const QString category = Reports::reportCategory(view ? u"qml"_s : Log::partOf(context.category));
    // Qt's own parts say what Omabook doesn't, in words of their own.
    if (category.isEmpty() && type != QtFatalMsg)
        return;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QString plugin = pluginIn(category, message, session.setup.place);
    const QString words = category == "plugins"_L1 ? QString() : ReportScrub::text(message, session.setup.place);
    if (type == QtFatalMsg && CrashHandler::installed()) {
        // The abort that follows is the report, and says this.
        CrashHandler::note(CrashHandler::Note::Fatal, CrashFile::fatal(words));
        return;
    }
    if (type == QtCriticalMsg || type == QtFatalMsg || view) {
        report(session, {.id = Reports::newEventId(),
                         .when = now,
                         .level = view ? u"warning"_s : levelOf(type),
                         .category = category.isEmpty() ? u"app"_s : category,
                         .message = words,
                         .plugin = plugin,
                         .signal = {},
                         .exception = {},
                         .frames = {{.address = 0,
                                     .file = QString::fromUtf8(context.file),
                                     .line = context.line,
                                     .function = QString::fromUtf8(context.function)}},
                         .images = {},
                         .crumbs = {session.crumbs.begin(), session.crumbs.end()},
                         .system = session.system});
    }
    session.crumbs.push_back({now, levelOf(type), category, plugin, words});
    if (session.crumbs.size() > crumbsKept)
        session.crumbs.pop_front();
    CrashHandler::addCrumb(CrashFile::crumb(session.crumbs.back()));
}

void onMessage(QtMsgType type, const QMessageLogContext &context, const QString &message) {
    // What reporting itself says is not reported, which would go round.
    static thread_local bool inside = false;
    if (type == QtDebugMsg || inside)
        return;
    inside = true;
    {
        const std::scoped_lock locked(held().lock);
        if (Session *session = held().session.get())
            heard(*session, type, context, message);
    }
    inside = false;
}

// An exception nothing caught: its type is part of the program, its words may
// be anyone's and are never read. The abort that follows writes the stack.
[[noreturn]] void onTerminate() {
    if (const std::type_info *type = abi::__cxa_current_exception_type()) {
        int failed = 0;
        const std::unique_ptr<char, void (*)(void *)> name(abi::__cxa_demangle(type->name(), nullptr, nullptr, &failed), std::free);
        CrashHandler::note(CrashHandler::Note::Exception, CrashFile::exception(QString::fromUtf8(failed == 0 ? name.get() : type->name())));
    }
    std::terminate_handler before = nullptr;
    {
        const std::unique_lock locked(held().lock, std::try_to_lock);
        if (locked && held().session)
            before = held().session->before;
    }
    if (before)
        before();
    std::abort();
}

[[nodiscard]] bool runs(qint64 process) { return ::kill(static_cast<pid_t>(process), 0) == 0 || errno == EPERM; }

// The run of a process that crashed at `when` ended so.
void crashed(const Reports::Runs &runs, qint64 process, const QDateTime &when) {
    for (const QString &file : runs.files()) {
        if (Reports::Runs::ownerOf(file) != process)
            continue;
        if (const QString mine = runs.take(file, ::getpid()); !mine.isEmpty())
            runs.change(mine, [&when](Reports::Run &run) {
                run.status = Reports::Run::Status::Crashed;
                ++run.errors;
                run.milliseconds = std::max<qint64>(run.started.msecsTo(when), 0);
                run.over = true;
            });
    }
}

// What processes that are gone, and left no crash, never sent: theirs to send
// from here on, as much as was known of them.
void takeUpRuns(const Session &session) {
    const Reports::Store store(session.setup.folder);
    const Reports::Runs left(session.setup.folder);
    QSet<qint64> unread;
    for (const QString &path : store.crashFiles())
        unread.insert(Reports::Store::processOf(path));
    for (const QString &file : left.files()) {
        const qint64 process = Reports::Runs::ownerOf(file);
        if (process == ::getpid() || unread.contains(process) || runs(process))
            continue;
        const QString mine = left.take(file, ::getpid());
        const auto run = Reports::Runs::read(mine);
        if (!run)
            continue;
        if (run->announced && !run->due)
            Reports::Runs::drop(mine);
        else
            left.change(mine, [](Reports::Run &gone) { gone.over = true; });
    }
}

// This run, counted from here on where it may be.
void count(Session &session) {
    if (!session.setup.counted || !session.setup.allowed())
        return;
    const Reports::Store store(session.setup.folder);
    const Reports::Runs counted(session.setup.folder);
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QString id = store.installId();
    if (session.setup.program == "cli"_L1 && !counted.claimDay(session.setup.build.release, id, now.date()))
        return;
    session.run = counted.keep(Reports::newRun(id, session.setup.build.release, session.setup.build.environment, now), ::getpid());
    session.ran.start();
}

// What crashes before this start left, each made a report and its file removed.
void takeUpCrashes(const Session &session) {
    const Reports::Store store(session.setup.folder);
    for (const QString &path : store.crashFiles()) {
        const qint64 process = Reports::Store::processOf(path);
        if (process == ::getpid())
            continue;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        auto read = CrashFile::read(file.read(qint64{256} * 1024));
        // One still being written is left for the next time.
        if ((!read || !read->whole) && runs(process))
            continue;
        if (read) {
            CrashNames::add(read->event);
            keep(session, read->event);
            crashed(Reports::Runs(session.setup.folder), process, read->event.when);
        }
        Reports::Store::drop(path);
    }
}

} // namespace

bool Reports::start(Setup setup) {
    const auto address = parseDsn(setup.build.dsn);
    if (!address)
        return false;
    {
        const std::scoped_lock locked(held().lock);
        if (held().session)
            return true;
        const Store store(setup.folder);
        if (!store.make())
            return false;
        auto session = std::make_unique<Session>();
        session->setup = std::move(setup);
        session->address = *address;
        session->system = thisSystem(session->setup.build, session->setup.program);
        takeUpCrashes(*session);
        takeUpRuns(*session);
        count(*session);
        if (CrashHandler::install(QFile::encodeName(store.crashFile(::getpid())), CrashFile::header(session->system)))
            session->before = std::set_terminate(onTerminate);
        held().session = std::move(session);
    }
    Log::observe(onMessage);
    return true;
}

bool Reports::running() {
    const std::scoped_lock locked(held().lock);
    return held().session != nullptr;
}

void Reports::deliver() {
    Courier *courier = nullptr;
    {
        const std::scoped_lock locked(held().lock);
        Session *session = held().session.get();
        if (!session || QCoreApplication::startingUp() || QCoreApplication::closingDown())
            return;
        if (!session->courier)
            session->courier = std::make_unique<Courier>(Store(session->setup.folder), session->address,
                                                         session->setup.transport ? session->setup.transport() : networkTransport(),
                                                         session->setup.allowed);
        courier = session->courier.get();
    }
    // Outside the lock: what it reads may say something, which is heard here.
    courier->send();
}

void Reports::flush(std::chrono::milliseconds longest) {
    deliver();
    const Courier *courier = nullptr;
    {
        const std::scoped_lock locked(held().lock);
        courier = held().session ? held().session->courier.get() : nullptr;
    }
    if (!courier || !courier->busy())
        return;
    QEventLoop waiting;
    QObject::connect(courier, &Courier::idle, &waiting, &QEventLoop::quit);
    QTimer::singleShot(longest, &waiting, &QEventLoop::quit);
    waiting.exec(QEventLoop::ExcludeUserInputEvents);
}

void Reports::finish() {
    const std::scoped_lock locked(held().lock);
    Session *session = held().session.get();
    if (!session || session->run.isEmpty())
        return;
    // Turned off elsewhere meanwhile: nothing of it stays to be sent.
    if (!session->setup.allowed()) {
        Store(session->setup.folder).forget();
        return;
    }
    Runs(session->setup.folder).change(session->run, [session](Run &run) {
        run.status = Run::Status::Exited;
        run.errors = session->errors;
        run.milliseconds = session->ran.elapsed();
        run.over = true;
    });
    session->run.clear();
}

void Reports::end() {
    std::unique_ptr<Courier> courier;
    const std::scoped_lock locked(held().lock);
    if (held().session)
        courier = std::move(held().session->courier);
}

void Reports::stop() {
    Log::observe({});
    std::unique_ptr<Session> session;
    {
        const std::scoped_lock locked(held().lock);
        session = std::move(held().session);
    }
    if (!session)
        return;
    if (CrashHandler::installed()) {
        std::set_terminate(session->before);
        CrashHandler::uninstall();
    }
    Store(session->setup.folder).forget();
}
