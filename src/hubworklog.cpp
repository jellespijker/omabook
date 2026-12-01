#include "hubworklog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <algorithm>
#include <ranges>
#include <utility>

#include "hubstreak.h"
#include "log.h"

using namespace Qt::StringLiterals;

namespace {

// A book that failed the same way often enough, for a reason that may be its own (#329).
[[nodiscard]] bool leftAlone(const HubWorkLog::Kept &kept) {
    if (kept.outcome != "failed"_L1 || kept.attempts < HubStreak::attempts)
        return false;
    const auto why = Failure::named(kept.code, {});
    return !why || HubStreak::mayBeTheBooks(why->code());
}

} // namespace

HubWorkLog::HubWorkLog(QString file) : m_file(std::move(file)) {
    QFile read(m_file);
    if (!read.open(QIODevice::ReadOnly))
        return;
    const QJsonObject jobs = QJsonDocument::fromJson(read.readAll()).object();
    for (auto job = jobs.begin(); job != jobs.end(); ++job) {
        const QJsonObject kept = job.value().toObject();
        m_kept.insert_or_assign(job.key(), Kept{.library = kept.value("library"_L1).toString(),
                                                .id = kept.value("book"_L1).toString(),
                                                .title = kept.value("title"_L1).toString(),
                                                .outcome = kept.value("outcome"_L1).toString(),
                                                .said = kept.value("said"_L1).toString(),
                                                .code = kept.value("code"_L1).toString(),
                                                .at = QDateTime::fromString(kept.value("at"_L1).toString(), Qt::ISODateWithMs),
                                                .attempts = kept.value("attempts"_L1).toInt()});
    }
}

bool HubWorkLog::due(const QString &key, const QDateTime &now) const {
    const auto kept = m_kept.find(key);
    if (kept == m_kept.end())
        return true;
    // Done or skipped, never again; failed or cancelled, after a while.
    if (leftAlone(kept->second))
        return false;
    std::chrono::hours wait{0};
    if (kept->second.outcome == "failed"_L1)
        wait = retry;
    else if (kept->second.outcome == "cancelled"_L1)
        wait = rest;
    return wait.count() > 0 && kept->second.at.addSecs(std::chrono::duration_cast<std::chrono::seconds>(wait).count()) <= now;
}

void HubWorkLog::note(const QString &key, Kept kept) {
    if (kept.outcome == "failed"_L1) {
        const auto before = m_kept.find(key);
        const bool again = before != m_kept.end() && before->second.outcome == "failed"_L1 && before->second.code == kept.code;
        kept.attempts = again ? before->second.attempts + 1 : 1;
    }
    m_kept.insert_or_assign(key, std::move(kept));
    write();
}

bool HubWorkLog::settled(const QString &prefix) const {
    return std::ranges::any_of(m_kept, [&prefix](const auto &job) {
        return job.first.startsWith(prefix) && (job.second.outcome == "done"_L1 || job.second.outcome == "skipped"_L1);
    });
}

int HubWorkLog::forgive(const QString &code) {
    const auto forgiven = std::erase_if(
        m_kept, [&code](const auto &job) { return job.second.outcome == "failed"_L1 && (code.isEmpty() || job.second.code == code); });
    if (forgiven > 0)
        write();
    return static_cast<int>(forgiven);
}

QList<HubWorkLog::Kept> HubWorkLog::givenUp() const {
    QList<Kept> given;
    for (const auto &[key, kept] : m_kept)
        if (leftAlone(kept))
            given << kept;
    return given;
}

QJsonArray HubWorkLog::latest(qsizetype most) const {
    QList<const Kept *> latest;
    for (const auto &[key, kept] : m_kept)
        latest << &kept;
    std::ranges::sort(latest, [](const Kept *one, const Kept *other) { return one->at > other->at; });
    QJsonArray told;
    for (const Kept *kept : latest | std::views::take(most))
        told.append(QJsonObject{{"library", kept->library},
                                {"book", kept->id},
                                {"title", kept->title},
                                {"outcome", kept->outcome},
                                {"at", kept->at.toString(Qt::ISODate)},
                                {"said", kept->said}});
    return told;
}

QList<HubWorkLog::Kept> HubWorkLog::failed() const {
    QList<Kept> failed;
    for (const auto &[key, kept] : m_kept)
        if (kept.outcome == "failed"_L1)
            failed << kept;
    return failed;
}

void HubWorkLog::write() const {
    QJsonObject jobs;
    for (const auto &[key, kept] : m_kept) {
        QJsonObject job{{"library", kept.library}, {"book", kept.id},   {"title", kept.title},
                        {"outcome", kept.outcome}, {"said", kept.said}, {"at", kept.at.toString(Qt::ISODateWithMs)}};
        if (!kept.code.isEmpty())
            job.insert("code"_L1, kept.code);
        if (kept.attempts > 0)
            job.insert("attempts"_L1, kept.attempts);
        jobs.insert(key, job);
    }
    QSaveFile file(m_file);
    if (!QDir().mkpath(QFileInfo(m_file).absolutePath()) || !file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(jobs).toJson()) < 0
        || !file.commit())
        qCWarning(lcHub).noquote() << "What the hub's work has done can't be kept in" << m_file << "; it looks again at its next start.";
}
