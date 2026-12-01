#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QJsonObject>
#include <QString>
#include <QStringView>
#include <chrono>
#include <optional>
#include <utility>

// What an observer's key runs on its hub (#335, ADR 0019): `omabook hub
// observe --key <fingerprint>`, the key's forced command. It takes one thing
// from the observer, on its input: nothing, or the id of the cover it has
// already, 64 lower-case hex digits and no more, a newline after it or not.
// What the client asked ssh to run is never read for anything but refusing it.
// It opens no library: it asks the daemon (HubReport), and answers one line,
// the report, or {"report": 1, "error": {"code": ...}} when it refuses:
//
//   "only-report"      something else was asked for, or a terminal or agent came along
//   "not-an-observer"  the key is no observer's (removed, perhaps)
//   "busy"             as many of this observer's are being answered as may be
//   "bad-input"        the input wasn't as above, or didn't come in time
//   "too-often"        asked more than the hub answers, with "retry_after" seconds
//   "unavailable"      the daemon couldn't make the report
//
// A daemon that is down, or too busy to answer in time, is a report that says
// so. Of one observer's refusals the hub's log takes one line an hour.
namespace HubObserve {

// How long the input is waited for, the daemon, and the whole command may take.
constexpr std::chrono::seconds inputWait{5};
constexpr std::chrono::seconds daemonWait{20};
constexpr std::chrono::seconds longest{60};
// How many of one observer's may be answered at once.
constexpr int atOnce = 2;
// How often at most one observer's refusals are written in the hub's log.
constexpr std::chrono::hours logged{1};

// Whether a refusal of the observer `fingerprint` at `now` is to be written in
// the hub's log, kept in its state: the first, then one every `logged`. How many
// weren't written since the last that was; nothing when this one isn't to be.
[[nodiscard]] std::optional<int> toLog(const QString &state, const QString &fingerprint, const QDateTime &now);

// Whether `command`, what the client asked ssh to run there
// (SSH_ORIGINAL_COMMAND), asks for the report: nothing, or the report itself.
[[nodiscard]] bool asksForReport(QStringView command);

// The cover's id the input `said` names, empty for none; nothing when the
// input isn't as the report takes it.
[[nodiscard]] std::optional<QString> coverIn(const QByteArray &said);

// What the file descriptor `input` says, up to its first newline or its end,
// and no more of it than tells that it is too long; nothing when neither came
// within `wait`.
[[nodiscard]] std::optional<QByteArray> readInput(int input, std::chrono::milliseconds wait = inputWait);

// One of an observer's `atOnce` places, a file in the hub's state locked for
// as long as this lives, and let go by the kernel however its program ends.
class Place {
public:
    // A free place of the observer `fingerprint`; nothing when all are taken.
    [[nodiscard]] static std::optional<Place> take(const QString &state, const QString &fingerprint);

    ~Place();
    Place(const Place &) = delete;
    Place &operator=(const Place &) = delete;
    Place(Place &&other) noexcept : m_file(std::exchange(other.m_file, -1)) {}
    Place &operator=(Place &&other) noexcept {
        std::swap(m_file, other.m_file);
        return *this;
    }

private:
    explicit Place(int file) : m_file(file) {}

    int m_file;
};

// The line a command refuses with.
[[nodiscard]] QJsonObject refusal(const QString &code, std::chrono::seconds retryAfter = {});

// What is printed, and the exit code it ends with.
struct Answer {
    QJsonObject line;
    int code = 0;
};

// The report asked of the daemon at `socket` for the observer `fingerprint`,
// which has the cover `cover`: nothing of the daemon's own words goes on.
[[nodiscard]] Answer ask(const QString &socket, const QString &fingerprint, const QString &cover,
                         std::chrono::milliseconds wait = daemonWait);

} // namespace HubObserve
