#include "reportstore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>

#include "log.h"
#include "reportrun.h"

using namespace Qt::StringLiterals;

namespace {

// More than these waiting, and the oldest go: a computer long offline keeps little.
constexpr qsizetype mostWaiting = 20;
constexpr qint64 aDayInSeconds = qint64{24} * 60 * 60;

[[nodiscard]] QByteArray contentsOf(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

[[nodiscard]] QStringList filesIn(const QString &folder, const QString &pattern) {
    QStringList files;
    for (const QString &name : QDir(folder).entryList({pattern}, QDir::Files, QDir::Name))
        files << folder + u'/' + name;
    return files;
}

} // namespace

Reports::Store::Store(QString folder) : m_folder(std::move(folder)) {}

QString Reports::Store::usualFolder() { return QFileInfo(Log::path()).absolutePath() + u"/reports"_s; }

bool Reports::Store::make() const {
    const QString outbox = m_folder + u"/outbox"_s;
    if (!QDir().mkpath(outbox))
        return false;
    return QFile::setPermissions(m_folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
}

QString Reports::Store::installId() const {
    const QString held = QString::fromLatin1(contentsOf(m_folder + u"/install-id"_s)).trimmed();
    return held.size() == 32 ? held : resetId();
}

QString Reports::Store::resetId() const {
    const QString id = QUuid::createUuid().toString(QUuid::Id128);
    Runs(m_folder).forget();
    // Where it can't be written, this one is used once.
    if (make())
        writeWhole(m_folder + u"/install-id"_s, id.toLatin1() + '\n');
    return id;
}

bool Reports::Store::admit(const QString &fingerprint, const QDateTime &now) const {
    const QString path = m_folder + u"/lately.json"_s;
    const qint64 seconds = now.toSecsSinceEpoch();
    QJsonObject lately = QJsonDocument::fromJson(contentsOf(path)).object();
    for (const QString &said : lately.keys())
        if (seconds - lately.value(said).toInteger() >= aDayInSeconds)
            lately.remove(said);
    if (lately.contains(fingerprint) || lately.size() >= aDay)
        return false;
    lately.insert(fingerprint, seconds);
    // Where what was said can't be kept, nothing is: it could be said over and over.
    return writeWhole(path, QJsonDocument(lately).toJson(QJsonDocument::Compact));
}

bool Reports::Store::keep(const QJsonObject &event, const QString &fingerprint, const QDateTime &now) const {
    if (!make() || !admit(fingerprint, now))
        return false;
    // The files wait in the order of their names, which begin with when each was kept: never before or with the
    // newest waiting, so that two of the same millisecond, or a clock set back, keep that order (#344).
    const QStringList before = waiting();
    const qint64 newest = before.isEmpty() ? 0 : QFileInfo(before.last()).fileName().section(u'-', 0, 0).toLongLong();
    const QString name = u"%1/outbox/%2-%3.json"_s.arg(m_folder)
                             .arg(std::max(now.toMSecsSinceEpoch(), newest + 1), 15, 10, QLatin1Char('0'))
                             .arg(event.value("event_id"_L1).toString());
    if (!writeWhole(name, QJsonDocument(event).toJson(QJsonDocument::Compact)))
        return false;
    const QStringList all = waiting();
    for (qsizetype i = 0; i < all.size() - mostWaiting; ++i)
        drop(all.at(i));
    return true;
}

QStringList Reports::Store::waiting() const { return filesIn(m_folder + u"/outbox"_s, u"*.json"_s); }

std::optional<QJsonObject> Reports::Store::event(const QString &file) {
    const QJsonDocument document = QJsonDocument::fromJson(contentsOf(file));
    if (!document.isObject())
        return std::nullopt;
    return document.object();
}

void Reports::Store::sent(const QString &file, const QByteArray &body) const {
    writeWhole(m_folder + u"/last-report.txt"_s, body);
    drop(file);
}

void Reports::Store::drop(const QString &file) { QFile::remove(file); }

QByteArray Reports::Store::last() const { return contentsOf(m_folder + u"/last-report.txt"_s); }

QString Reports::Store::crashFile(qint64 process) const { return u"%1/crash-%2.txt"_s.arg(m_folder).arg(process); }

QStringList Reports::Store::crashFiles() const { return filesIn(m_folder, u"crash-*.txt"_s); }

qint64 Reports::Store::processOf(const QString &crashFile) { return QFileInfo(crashFile).completeBaseName().section(u'-', 1).toLongLong(); }

void Reports::Store::forget() const {
    for (const QString &file : waiting() + crashFiles())
        drop(file);
    Runs(m_folder).forget();
}
