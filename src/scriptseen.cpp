#include "scriptseen.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <tuple>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QString stateFile(const QString &folder) { return folder + u"/.state.json"_s; }

[[nodiscard]] QJsonObject state(const QString &folder) {
    QFile file(stateFile(folder));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

} // namespace

ScriptSeen::ScriptSeen(QString pluginsFolder) : m_folder(std::move(pluginsFolder)) {}

std::optional<qint64> ScriptSeen::upTo(const QString &library) const {
    const QJsonObject seen = state(m_folder).value("seen"_L1).toObject();
    return seen.contains(library) ? std::optional(seen.value(library).toInteger()) : std::nullopt;
}

void ScriptSeen::record(const QString &library, qint64 highest) const {
    if (!QFileInfo(m_folder).isDir())
        return;
    QJsonObject kept = state(m_folder);
    QJsonObject seen = kept.value("seen"_L1).toObject();
    seen.insert(library, highest);
    kept.insert(u"seen"_s, seen);
    QSaveFile file(stateFile(m_folder));
    file.setDirectWriteFallback(false);
    if (file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(kept).toJson(QJsonDocument::Compact)) > 0)
        std::ignore = file.commit(); // else told of again next time
}
