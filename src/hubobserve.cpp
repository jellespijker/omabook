#include "hubobserve.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QRegularExpression>
#include <array>
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <unistd.h>

#include "hubreport.h"

using namespace Qt::StringLiterals;

namespace {

constexpr qsizetype coverId = 64;
// The longest input that can be right: the id and its newline.
constexpr qsizetype longestInput = coverId + 1;
constexpr auto connecting = std::chrono::seconds(2);

[[nodiscard]] HubObserve::Answer down(const QString &daemon) {
    return {.line = HubReport::envelope(daemon, QDateTime::currentDateTime()), .code = 0};
}

// A file of the observer `fingerprint` in the hub's state, `what` its name ends
// with. A fingerprint's Base64 has slashes: named by its hash.
[[nodiscard]] QByteArray fileOf(const QString &state, const QString &fingerprint, const QString &what) {
    QDir().mkpath(state);
    const QString name = QString::fromLatin1(QCryptographicHash::hash(fingerprint.toUtf8(), QCryptographicHash::Sha256).toHex().left(16));
    return QFile::encodeName(QDir(state).filePath(u"observe-%1%2"_s.arg(name, what)));
}

[[nodiscard]] HubObserve::Answer refused(const QString &code, std::chrono::seconds retryAfter = {}) {
    return {.line = HubObserve::refusal(code, retryAfter), .code = 1};
}

} // namespace

bool HubObserve::asksForReport(QStringView command) {
    static const QRegularExpression report(u"\\A\\s*((\\S*/)?omabook\\s+hub\\s+observe)?\\s*\\z"_s);
    return report.matchView(command).hasMatch();
}

std::optional<QString> HubObserve::coverIn(const QByteArray &said) {
    const QByteArray line = said.endsWith('\n') ? said.chopped(1) : said;
    if (line.isEmpty())
        return QString();
    const bool hex = std::ranges::all_of(line, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
    if (line.size() != coverId || !hex)
        return std::nullopt;
    return QString::fromLatin1(line);
}

std::optional<QByteArray> HubObserve::readInput(int input, std::chrono::milliseconds wait) {
    const auto deadline = std::chrono::steady_clock::now() + wait;
    QByteArray said;
    while (said.size() <= longestInput && !said.contains('\n')) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
        if (left.count() <= 0)
            return std::nullopt;
        pollfd ready{.fd = input, .events = POLLIN, .revents = 0};
        const int polled = ::poll(&ready, 1, static_cast<int>(left.count()));
        if (polled < 0 && errno != EINTR)
            return std::nullopt;
        if (polled <= 0)
            continue;
        std::array<char, longestInput + 1> piece{};
        const ssize_t got = ::read(input, piece.data(), static_cast<std::size_t>(longestInput + 1 - said.size()));
        if (got < 0 && errno != EINTR && errno != EAGAIN)
            return std::nullopt;
        if (got == 0)
            break; // its end
        if (got > 0)
            said.append(piece.data(), got);
    }
    return said;
}

std::optional<HubObserve::Place> HubObserve::Place::take(const QString &state, const QString &fingerprint) {
    for (int place = 0; place < atOnce; ++place) {
        const QByteArray file = fileOf(state, fingerprint, u"-%1.lock"_s.arg(place));
        const int opened = ::open(file.constData(), O_RDWR | O_CREAT | O_CLOEXEC, S_IRUSR | S_IWUSR);
        if (opened < 0)
            continue;
        if (::flock(opened, LOCK_EX | LOCK_NB) == 0)
            return Place(opened);
        ::close(opened);
    }
    return std::nullopt;
}

HubObserve::Place::~Place() {
    if (m_file >= 0)
        ::close(m_file);
}

std::optional<int> HubObserve::toLog(const QString &state, const QString &fingerprint, const QDateTime &now) {
    // When the last line was written and how many weren't since: "<seconds> <count>".
    QFile kept(QFile::decodeName(fileOf(state, fingerprint, u".refused"_s)));
    // Locked while it is read and written, as several may be refused at once. One that can't be kept hides nothing.
    if (!kept.open(QIODevice::ReadWrite) || ::flock(kept.handle(), LOCK_EX) != 0)
        return 0;
    const QList<QByteArray> words = kept.read(64).split(' ');
    const qint64 last = words.value(0).toLongLong();
    const int unwritten = words.value(1).toInt();
    const qint64 since = now.toSecsSinceEpoch() - last;
    // A clock set back writes again rather than holding the lines off.
    const bool held = last > 0 && since >= 0 && since < std::chrono::seconds(logged).count();
    const QByteArray next = QByteArray::number(held ? last : now.toSecsSinceEpoch()) + ' ' + QByteArray::number(held ? unwritten + 1 : 0);
    if (!kept.seek(0) || kept.write(next) != next.size() || !kept.resize(next.size()))
        return 0;
    return held ? std::nullopt : std::optional(unwritten);
}

QJsonObject HubObserve::refusal(const QString &code, std::chrono::seconds retryAfter) {
    QJsonObject error{{"code", code}};
    if (retryAfter > std::chrono::seconds::zero())
        error.insert("retry_after"_L1, static_cast<qint64>(retryAfter.count()));
    return {{"report", HubReport::version}, {"error", error}};
}

HubObserve::Answer HubObserve::ask(const QString &socket, const QString &fingerprint, const QString &cover,
                                   std::chrono::milliseconds wait) {
    QLocalSocket daemon;
    daemon.connectToServer(socket);
    if (!daemon.waitForConnected(static_cast<int>(std::chrono::milliseconds(connecting).count())))
        return down(u"down"_s);
    const QJsonObject asked{{"request", "report"}, {"observer", fingerprint}, {"cover", cover}};
    daemon.write(QJsonDocument(asked).toJson(QJsonDocument::Compact) + '\n');
    const auto deadline = std::chrono::steady_clock::now() + wait;
    while (!daemon.canReadLine()) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
        if (left.count() <= 0)
            return down(u"not-answering"_s);
        if (!daemon.waitForReadyRead(static_cast<int>(left.count())) && daemon.state() != QLocalSocket::ConnectedState
            && !daemon.canReadLine())
            return down(u"down"_s);
    }
    const QJsonObject answer = QJsonDocument::fromJson(daemon.readLine()).object();
    // The daemon's refusals are sentences, which may name a folder: never passed on.
    if (!answer.value("ok"_L1).toBool())
        return refused(u"unavailable"_s);
    const QString why = answer.value("refused"_L1).toString();
    if (why == u"too-often"_s)
        return refused(why, std::chrono::seconds(answer.value("retry_after"_L1).toInteger()));
    if (why == u"not-an-observer"_s)
        return refused(why);
    const QJsonObject report = answer.value("report"_L1).toObject();
    if (report.isEmpty())
        return refused(u"unavailable"_s);
    return {.line = report, .code = 0};
}
