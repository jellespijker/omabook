#include "reportrun.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QUuid>
#include <array>
#include <mutex>

using namespace Qt::StringLiterals;

namespace {

constexpr std::array statuses{"ok"_L1, "exited"_L1, "crashed"_L1};

// A run is read, changed and written by the thread that logs and the one that sends.
std::mutex &changing() {
    static std::mutex lock;
    return lock;
}

[[nodiscard]] QJsonObject contentsOf(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

[[nodiscard]] QByteArray kept(const Reports::Run &run) {
    const QJsonObject json{{"sid"_L1, run.id},
                           {"did"_L1, run.installId},
                           {"started"_L1, run.started.toUTC().toString(Qt::ISODateWithMs)},
                           {"release"_L1, run.release},
                           {"environment"_L1, run.environment},
                           {"status"_L1, QString(statuses.at(static_cast<std::size_t>(run.status)))},
                           {"errors"_L1, run.errors},
                           {"milliseconds"_L1, run.milliseconds},
                           {"announced"_L1, run.announced},
                           {"due"_L1, run.due},
                           {"over"_L1, run.over},
                           {"revision"_L1, run.revision}};
    return QJsonDocument(json).toJson(QJsonDocument::Compact);
}

} // namespace

Reports::Run Reports::newRun(const QString &installId, const QString &release, const QString &environment, const QDateTime &now) {
    return {.id = QUuid::createUuid().toString(QUuid::WithoutBraces),
            .installId = installId,
            .started = now,
            .release = release,
            .environment = environment};
}

bool Reports::writeWhole(const QString &path, const QByteArray &contents) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size())
        return false;
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    return file.commit();
}

Reports::Runs::Runs(QString folder) : m_folder(std::move(folder)) {}

bool Reports::Runs::claimDay(const QString &release, const QString &installId, const QDate &today) const {
    // Commands of a script start together: one of them counts.
    QLockFile lock(m_folder + u"/counted.lock"_s);
    if (!lock.tryLock(500))
        return false;
    const QString path = m_folder + u"/counted.json"_s;
    const QString day = today.toString(Qt::ISODate);
    const QString who = release + u'|' + installId;
    QJsonObject counted = contentsOf(path);
    if (counted.value(who).toString() == day)
        return false;
    for (const QString &other : counted.keys())
        if (counted.value(other).toString() != day)
            counted.remove(other);
    counted.insert(who, day);
    // Where it can't be noted, nothing is counted: it could be over and over.
    return writeWhole(path, QJsonDocument(counted).toJson(QJsonDocument::Compact));
}

QString Reports::Runs::keep(const Run &run, qint64 process) const {
    const QString runs = m_folder + u"/runs"_s;
    QString file = u"%1/%2-%3.%4.json"_s.arg(runs)
                       .arg(run.started.toMSecsSinceEpoch(), 15, 10, QLatin1Char('0'))
                       .arg(QString(run.id).remove(u'-'))
                       .arg(process);
    if (!QDir().mkpath(runs) || !writeWhole(file, kept(run)))
        return {};
    const QStringList all = files();
    for (qsizetype i = 0; i < all.size() - mostWaiting; ++i)
        drop(all.at(i));
    return file;
}

QStringList Reports::Runs::files() const {
    const QString runs = m_folder + u"/runs"_s;
    QStringList files;
    for (const QString &name : QDir(runs).entryList({u"*.json"_s}, QDir::Files, QDir::Name))
        files << runs + u'/' + name;
    return files;
}

std::optional<Reports::Run> Reports::Runs::read(const QString &file) {
    const QJsonObject json = contentsOf(file);
    const auto *const status = std::ranges::find(statuses, json.value("status"_L1).toString());
    const QDateTime started = QDateTime::fromString(json.value("started"_L1).toString(), Qt::ISODateWithMs);
    if (status == statuses.end() || !started.isValid())
        return std::nullopt;
    return Run{.id = json.value("sid"_L1).toString(),
               .installId = json.value("did"_L1).toString(),
               .started = started,
               .release = json.value("release"_L1).toString(),
               .environment = json.value("environment"_L1).toString(),
               .status = static_cast<Run::Status>(status - statuses.begin()),
               .errors = json.value("errors"_L1).toInt(),
               .milliseconds = json.value("milliseconds"_L1).toInteger(),
               .announced = json.value("announced"_L1).toBool(),
               .due = json.value("due"_L1).toBool(),
               .over = json.value("over"_L1).toBool(),
               .revision = json.value("revision"_L1).toInt()};
}

qint64 Reports::Runs::ownerOf(const QString &file) { return QFileInfo(file).completeBaseName().section(u'.', -1).toLongLong(); }

bool Reports::Runs::change(const QString &file, const std::function<void(Run &)> &edit) const {
    const std::scoped_lock locked(changing());
    auto run = read(file);
    if (!run)
        return false;
    edit(*run);
    run->due = true;
    ++run->revision;
    return writeWhole(file, kept(*run));
}

QString Reports::Runs::take(const QString &file, qint64 process) const {
    const QString mine = file.section(u'.', 0, -3) + u'.' + QString::number(process) + u".json"_s;
    // A rename succeeds for one of those that try.
    return QFile::rename(file, mine) ? mine : QString();
}

std::optional<Reports::Runs::Waiting> Reports::Runs::due(qint64 process, const QString &installId, const QDateTime &now) const {
    for (const QString &file : files()) {
        const auto run = read(file);
        if (!run || run->installId != installId || run->started.secsTo(now) >= qint64{daysKept} * 24 * 60 * 60) {
            drop(file);
            continue;
        }
        if (run->due && ownerOf(file) == process)
            return Waiting{.file = file, .run = *run};
    }
    return std::nullopt;
}

bool Reports::Runs::sent(const QString &file, int revision) const {
    const std::scoped_lock locked(changing());
    auto run = read(file);
    if (!run)
        return true;
    // Written again meanwhile: what is new is still to be said.
    const bool all = run->revision == revision;
    if (all && run->over)
        return QFile::remove(file);
    run->announced = true;
    run->due = !all;
    return writeWhole(file, kept(*run));
}

void Reports::Runs::drop(const QString &file) { QFile::remove(file); }

void Reports::Runs::forget() const {
    for (const QString &file : files())
        drop(file);
}
