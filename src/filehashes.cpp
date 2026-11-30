#include "filehashes.h"

#include <QCryptographicHash>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

#include <sys/stat.h>

#include <tuple>
#include <utility>

#include "library.h"

using namespace Qt::StringLiterals;

namespace {

constexpr quint32 format = 0x0F11'E001; // changes when what is written does

[[nodiscard]] constexpr qint64 nanoseconds(const timespec &time) noexcept { return qint64{time.tv_sec} * 1'000'000'000 + time.tv_nsec; }

} // namespace

FileHashes::FileHashes(QString file, std::chrono::milliseconds settled) : m_file(std::move(file)), m_settled(settled) {
    QFile kept(m_file);
    if (!kept.open(QIODevice::ReadOnly))
        return;
    QDataStream in(&kept);
    quint32 written = 0;
    qint64 count = 0;
    in >> written >> count;
    if (written != format || count < 0)
        return;
    for (qint64 at = 0; at < count && in.status() == QDataStream::Ok; ++at) {
        QString path;
        Known known;
        in >> path >> known.state.size >> known.state.modified >> known.state.changed >> known.state.inode >> known.state.device
            >> known.hash;
        if (in.status() == QDataStream::Ok)
            m_known.insert(path, std::move(known));
    }
}

FileHashes FileHashes::ofLibrary(const QString &root) {
    const QByteArray name = QCryptographicHash::hash(QDir::cleanPath(root).toUtf8(), QCryptographicHash::Sha1).toHex();
    return FileHashes(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/omabook/file-hashes/"_s
                      + QString::fromLatin1(name));
}

QString FileHashes::of(const QString &path) {
    struct stat found{};
    if (::stat(QFile::encodeName(path).constData(), &found) != 0)
        return {};
    const State state{.size = found.st_size,
                      .modified = nanoseconds(found.st_mtim),
                      .changed = nanoseconds(found.st_ctim),
                      .inode = found.st_ino,
                      .device = found.st_dev};
    if (const auto known = m_known.constFind(path); known != m_known.cend() && known->state == state) {
        m_asked.insert(path, *known);
        return QString::fromLatin1(known->hash);
    }
    const QString hash = Library::hashFile(path);
    const std::chrono::nanoseconds age{QDateTime::currentMSecsSinceEpoch() * 1'000'000 - state.changed};
    if (!hash.isEmpty() && age > m_settled) {
        m_asked.insert(path, {.state = state, .hash = hash.toLatin1()});
        m_read = true;
    }
    return hash;
}

void FileHashes::save() const {
    if (!m_read && m_asked.size() == m_known.size())
        return;
    if (!QDir().mkpath(QFileInfo(m_file).absolutePath()))
        return;
    QSaveFile kept(m_file);
    if (!kept.open(QIODevice::WriteOnly))
        return;
    QDataStream out(&kept);
    out << format << qint64{m_asked.size()};
    for (const auto &[path, known] : m_asked.asKeyValueRange())
        out << path << known.state.size << known.state.modified << known.state.changed << known.state.inode << known.state.device
            << known.hash;
    if (out.status() == QDataStream::Ok)
        std::ignore = kept.commit(); // a cache: the next run reads the files again
    else
        kept.cancelWriting();
}
