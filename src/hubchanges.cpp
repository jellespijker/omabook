#include "hubchanges.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

using namespace Qt::StringLiterals;

std::expected<void, Failure> HubChanges::record(const QString &computer, QJsonObject change) const {
    const Failure unrecorded(Failure::Code::HubChangeUnrecorded, {m_file});
    QJsonArray recorded;
    // A record that is there and can't be read is not written over: what it held would be lost.
    if (QFile file(m_file); file.exists()) {
        const QJsonDocument held = file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()) : QJsonDocument();
        if (!held.isArray())
            return std::unexpected(unrecorded);
        recorded = held.array();
    }
    change.insert("at"_L1, QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    change.insert("computer"_L1, computer);
    recorded.prepend(change);
    while (recorded.size() > kept)
        recorded.removeLast();
    QSaveFile file(m_file);
    if (!QDir().mkpath(QFileInfo(m_file).path()) || !file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(recorded).toJson()) < 0
        || !file.commit())
        return std::unexpected(unrecorded);
    return {};
}

QJsonArray HubChanges::latest(qsizetype count) const {
    QFile file(m_file);
    QJsonArray all = file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).array() : QJsonArray();
    while (all.size() > count)
        all.removeLast();
    return all;
}
