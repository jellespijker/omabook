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

#include "log.h"

using namespace Qt::StringLiterals;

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
                                                .at = QDateTime::fromString(kept.value("at"_L1).toString(), Qt::ISODateWithMs)});
    }
}

bool HubWorkLog::due(const QString &key, const QDateTime &now) const {
    const auto kept = m_kept.find(key);
    if (kept == m_kept.end())
        return true;
    // Done or skipped, never again; failed or cancelled, after a while.
    std::chrono::hours wait{0};
    if (kept->second.outcome == "failed"_L1)
        wait = retry;
    else if (kept->second.outcome == "cancelled"_L1)
        wait = rest;
    return wait.count() > 0 && kept->second.at.addSecs(std::chrono::duration_cast<std::chrono::seconds>(wait).count()) <= now;
}

void HubWorkLog::note(const QString &key, Kept kept) {
    m_kept.insert_or_assign(key, std::move(kept));
    write();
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
        jobs.insert(key, job);
    }
    QSaveFile file(m_file);
    if (!QDir().mkpath(QFileInfo(m_file).absolutePath()) || !file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(jobs).toJson()) < 0
        || !file.commit())
        qCWarning(lcHub).noquote() << "What the hub's work has done can't be kept in" << m_file << "; it looks again at its next start.";
}
