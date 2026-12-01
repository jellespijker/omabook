#include "stopsignals.h"

#include <QCoreApplication>
#include <QSocketNotifier>
#include <array>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <tuple>
#include <unistd.h>
#include <utility>

namespace {

// The pipe's end the handler writes to: a signal handler may do little else,
// and has no other way to be told where. Made as the program is loaded, so
// the handler may ask for it.
[[nodiscard]] std::atomic<int> &toldEnd() {
    static std::atomic<int> end{-1};
    return end;
}

void tell([[maybe_unused]] int signal) {
    const int before = errno;
    const char byte = 0;
    // A full pipe has been told already.
    std::ignore = ::write(toldEnd().load(), &byte, 1);
    errno = before;
}

// From now on a byte told through the pipe quits the application; what
// watches for it is the application's.
[[nodiscard]] std::expected<QSocketNotifier *, Failure> quitWhenTold() {
    std::array<int, 2> ends{};
    if (::pipe2(ends.data(), O_CLOEXEC | O_NONBLOCK) != 0)
        return std::unexpected(Failure::said(qt_error_string(errno)));
    toldEnd() = ends[1];
    auto *app = QCoreApplication::instance();
    auto *notifier = new QSocketNotifier(ends[0], QSocketNotifier::Read, app);
    QObject::connect(notifier, &QSocketNotifier::activated, app, [] { QCoreApplication::quit(); });
    return notifier;
}

[[nodiscard]] std::expected<void, Failure> tellOf(int signal, int flags) {
    struct sigaction action{};
    action.sa_handler = tell;
    action.sa_flags = flags;
    ::sigemptyset(&action.sa_mask);
    if (::sigaction(signal, &action, nullptr) != 0)
        return std::unexpected(Failure::said(qt_error_string(errno)));
    return {};
}

[[nodiscard]] bool ignored(int signal) {
    struct sigaction now{};
    return ::sigaction(signal, nullptr, &now) == 0 && now.sa_handler == SIG_IGN;
}

constexpr int caughtAlways = SA_RESTART;
constexpr int caughtOnce = SA_RESTART | static_cast<int>(SA_RESETHAND);

} // namespace

std::expected<void, Failure> StopSignals::quitOnStop() {
    if (const auto watching = quitWhenTold(); !watching)
        return std::unexpected(watching.error());
    // SIGTERM stays caught however often it comes (#308); SIGINT once.
    for (const auto &[signal, flags] : {std::pair{SIGTERM, caughtAlways}, std::pair{SIGINT, caughtOnce}})
        if (const auto caught = tellOf(signal, flags); !caught)
            return caught;
    return {};
}

std::expected<void, Failure> StopSignals::quitWindowOnStop() {
    const auto watching = quitWhenTold();
    if (!watching)
        return std::unexpected(watching.error());
    // After exec() the plugins are waited for in a loop of their own (#334),
    // which quitting again would end too soon.
    QSocketNotifier *notifier = *watching;
    QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, notifier, [notifier] { notifier->setEnabled(false); });
    for (const int signal : {SIGTERM, SIGINT, SIGHUP})
        if (!ignored(signal))
            if (const auto caught = tellOf(signal, caughtOnce); !caught)
                return caught;
    return {};
}
