#include "libraryhold.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSysInfo>
#include <algorithm>
#include <cerrno>
#include <csignal>
#include <mutex>
#include <set>
#include <sys/file.h>
#include <sys/stat.h>
#include <tuple>
#include <utility>

#include "bookfolder.h"
#include "library.h"
#include "librarybatch.h"
#include "librarymigrations.h"
#include "librarypresence.h"
#include "log.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QString holdFile(const QString &root) { return QDir(root).filePath(QString::fromLatin1(LibraryHold::fileName)); }

// A file whatever path it is reached by: its device and inode.
using FileId = std::pair<dev_t, ino_t>;

[[nodiscard]] std::optional<FileId> idOf(const QString &file) {
    struct stat found{};
    if (::stat(QFile::encodeName(file).constData(), &found) != 0)
        return std::nullopt;
    return FileId{found.st_dev, found.st_ino};
}

[[nodiscard]] std::optional<FileId> idOf(const QFile &open) {
    struct stat found{};
    if (::fstat(open.handle(), &found) != 0)
        return std::nullopt;
    return FileId{found.st_dev, found.st_ino};
}

// The holds this program has itself. A process number can't say so: a program
// in another container may have the same one.
struct Ours {
    std::mutex lock;
    std::set<FileId> files;

    [[nodiscard]] bool has(const QString &file) {
        const auto id = idOf(file);
        const std::scoped_lock holding(lock);
        return id && files.contains(*id);
    }
};

[[nodiscard]] Ours &ours() {
    static Ours held;
    return held;
}

// What a hold's file says of the program that made it, a line each as
// QLockFile writes them.
struct Holder {
    qint64 pid = 0; // 0 when it can't be read
    QString host;
    QByteArray machine, boot;

    [[nodiscard]] static Holder readFrom(QFile &file) {
        const auto line = [&file] { return file.readLine(256).trimmed(); };
        Holder holder;
        holder.pid = line().toLongLong();
        line(); // the program's name
        holder.host = QString::fromUtf8(line());
        holder.machine = line();
        holder.boot = line();
        return holder;
    }

    [[nodiscard]] bool namedAsHere() const { return host.isEmpty() || host == QSysInfo::machineHostName(); }

    // Whether a lock its program holds on the file would be seen here: it ran
    // on this running system, in a container or not, or on this computer.
    // Another computer's lock may not reach through a shared filesystem.
    [[nodiscard]] bool lockSeenHere() const {
        return namedAsHere() || (!boot.isEmpty() && boot == QSysInfo::bootUniqueId())
               || (!machine.isEmpty() && machine == QSysInfo::machineUniqueId());
    }
};

enum class NativeLock { Held, Free, Unknown };

// The kernel's lock on a hold's file, which its program has for as long as it
// runs (QLockFile takes it) and the kernel lets go of however it ends: seen
// across containers, where process numbers say nothing (#307). Unknown where
// the filesystem has no locks. A lock taken here goes as `file` closes.
[[nodiscard]] NativeLock tryNativeLock(const QFile &file, int kind) {
    const auto operation = static_cast<unsigned>(kind) | static_cast<unsigned>(LOCK_NB);
    if (::flock(file.handle(), static_cast<int>(operation)) == 0)
        return NativeLock::Free;
    return errno == EWOULDBLOCK ? NativeLock::Held : NativeLock::Unknown;
}

// Whether a process of this computer is running still; one of another user's is.
[[nodiscard]] bool running(qint64 pid) { return ::kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM; }

// Removes a hold no program has any more. QLockFile goes by the process number
// it names, which after a container is made anew is another program's, this
// one's own among them (#307). The file is removed only while locked here, and
// only if it is still the one at that path: no one's new hold is taken away.
void discardAbandoned(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite | QIODevice::ExistingOnly))
        return;
    // Read before the lock is tried: one with nothing in it is being made, and
    // its maker, about to lock it, would find it taken. Written, it is locked.
    const Holder holder = Holder::readFrom(file);
    if (holder.pid <= 0 || !holder.lockSeenHere() || tryNativeLock(file, LOCK_EX) != NativeLock::Free)
        return;
    if (idOf(file) == idOf(path) && !QFile::remove(path))
        qCWarning(lcLibrary).noquote() << "A hold no program has any more can't be removed:" << path;
}

// Whether the database is an empty file, as a copy cut short leaves, where
// there was a library: books beside it, or changes still in its log, which
// SQLite would throw away on reading the empty file (#281).
[[nodiscard]] bool emptied(const QString &database, const QString &root) {
    const QFileInfo file(database);
    return file.exists() && file.size() == 0 && (QFileInfo(database + u"-wal"_s).size() > 0 || BookFolder::anyIn(root));
}

} // namespace

std::expected<std::unique_ptr<LibraryHold>, Failure> LibraryHold::take(const QString &root, std::chrono::milliseconds wait) {
    if (!QDir().mkpath(root))
        return std::unexpected(Failure(Failure::Code::LibraryUnwritable, {root}));
    const QString file = holdFile(root);
    auto hold = std::make_unique<LibraryHold>(Taking{}, file);
    // Held only while its program runs: never given up on for its age, and
    // taken over at once from a program that is gone (a daemon killed).
    hold->m_lock.setStaleLockTime(std::chrono::milliseconds::zero());
    const QDeadlineTimer deadline(wait);
    while (true) {
        discardAbandoned(file);
        if (hold->m_lock.tryLock(std::min(wait, std::chrono::milliseconds(200)))) {
            const std::scoped_lock holding(ours().lock);
            if (const auto id = idOf(file))
                hold->m_id = *id;
            ours().files.insert(hold->m_id);
            return hold;
        }
        if (hold->m_lock.error() != QLockFile::LockFailedError || deadline.hasExpired())
            break;
    }
    if (hold->m_lock.error() == QLockFile::LockFailedError) {
        QFile held(file);
        const qint64 pid = held.open(QIODevice::ReadOnly) ? Holder::readFrom(held).pid : 0;
        return std::unexpected(Failure(Failure::Code::LibraryKeptByHub, {root, QString::number(pid)}));
    }
    return std::unexpected(Failure(Failure::Code::LibraryUnwritable, {file}));
}

LibraryHold::~LibraryHold() {
    if (!m_lock.isLocked())
        return;
    // Forgotten before the file goes (m_lock, after this), so that a new file
    // given its inode isn't taken for ours.
    const std::scoped_lock holding(ours().lock);
    ours().files.erase(m_id);
}

std::optional<qint64> LibraryHold::heldElsewhere(const QString &root) {
    const QString path = holdFile(root);
    if (ours().has(path))
        return std::nullopt;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    // Read first, as discardAbandoned does.
    const Holder holder = Holder::readFrom(file);
    if (holder.pid <= 0)
        return std::nullopt;
    // Shared: two that ask at once don't take each other for a holder.
    const NativeLock lock = tryNativeLock(file, LOCK_SH);
    if (lock == NativeLock::Free && holder.lockSeenHere())
        return std::nullopt;
    // Without locks, the number is all there is to go by.
    if (lock == NativeLock::Unknown && holder.namedAsHere() && !running(holder.pid))
        return std::nullopt;
    return holder.pid;
}

Library &Library::createIfMissing(bool make) noexcept {
    m_mayCreate = make;
    return *this;
}

// Opening is here, beside the hold, as it is what keeps a hub's libraries
// to the one program that holds them. Its signature is library.h's, as it
// was before it moved; the callers move to std::expected when touched.
bool Library::open(QString *error) { // ast-grep-ignore: prefer-expected-over-error-out-param
    const auto fail = [this, error](const QString &why) {
        qCWarning(lcLibrary).noquote() << m_root << "can't be opened:" << why;
        if (error != nullptr)
            *error = why;
        return false;
    };
    // No folder (a script's unset variable) is not the one it runs in (#234).
    if (m_root.isEmpty())
        return fail(Failure(Failure::Code::LibraryUnnamed).text());
    if (const auto holder = LibraryHold::heldElsewhere(m_root))
        return fail(Failure(Failure::Code::LibraryKeptByHub, {m_root, QString::number(*holder)}).text());
    // One expected here and gone (a drive unplugged) is not made anew (#221),
    // nor one where --library only named a folder (#248).
    if (const auto why = m_mayCreate ? std::nullopt : LibraryPresence::refusal(m_root))
        return fail(why->text());
    // Not even asked for: a library started over it would hide the books.
    if (emptied(databasePath(), m_root))
        return fail(Failure(Failure::Code::LibraryEmpty, {databasePath(), backupFolder(), m_root}).text());
    if (!QDir().mkpath(m_root))
        return fail("The library folder can't be created: " + m_root);
    QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", m_connection);
    database.setDatabaseName(databasePath());
    // The window and a command can write at once; the later one waits, as
    // long as a batch can take (librarybatch.h), and then says so.
    database.setConnectOptions(QString("QSQLITE_BUSY_TIMEOUT=%1").arg(WriteTurn::longest.count()));
    if (!database.open())
        return fail("The library can't be opened: " + database.lastError().text());
    const auto setUp = LibraryMigrations::setUp(*this);
    if (!setUp)
        return fail(setUp.error());
    LibraryPresence::opened(m_root);
    return true;
}
