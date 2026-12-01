#include "pluginprivacy.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <optional>

#include "formats.h"
#include "log.h"

using namespace Qt::StringLiterals;

namespace {

// What the plugins in a folder keep private, as far as it can be read, and the first thing that couldn't be.
struct Listed {
    QList<PrivateBooks::Kind> kinds;
    std::optional<Failure> unread;
};

[[nodiscard]] bool canLookInto(const QFileInfo &folder) { return folder.isDir() && folder.isReadable() && folder.isExecutable(); }

// The kinds one plugin's manifest names; none for a folder without one.
[[nodiscard]] std::expected<QList<PrivateBooks::Kind>, Failure> ofPlugin(const QFileInfo &folder) {
    const QString id = folder.fileName();
    const auto unsaid = [&id](const QString &where) { return std::unexpected(Failure(Failure::Code::PrivateKindUnsaid, {id, where})); };
    if (!canLookInto(folder))
        return unsaid(folder.filePath());
    QFile manifest(QDir(folder.filePath()).filePath(u"plugin.json"_s));
    if (!manifest.exists())
        return QList<PrivateBooks::Kind>();
    if (!manifest.open(QIODevice::ReadOnly))
        return unsaid(manifest.fileName() + u" (" + manifest.errorString() + u')');
    const QJsonDocument document = QJsonDocument::fromJson(manifest.readAll());
    const QJsonObject said = document.object();
    const QJsonValue kept = said.value("private"_L1);
    if (!document.isObject() || !(kept.isUndefined() || kept.isArray()))
        return unsaid(manifest.fileName());
    QList<PrivateBooks::Kind> kinds;
    for (const QJsonValue format : kept.toArray()) {
        if (!format.isString())
            return unsaid(manifest.fileName());
        kinds << PrivateBooks::Kind{
            .format = format.toString().trimmed().toLower(), .plugin = id, .title = said.value("name"_L1).toString(id)};
    }
    return kinds;
}

[[nodiscard]] Listed listed(const QString &folder) {
    Listed found;
    const QFileInfo plugins(folder);
    if (!plugins.exists())
        return found;
    if (!canLookInto(plugins))
        return {.kinds = {}, .unread = Failure(Failure::Code::PluginsUnlisted, {folder})};
    for (const QFileInfo &each : QDir(folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const auto kinds = ofPlugin(each);
        if (kinds)
            found.kinds << *kinds;
        else if (!found.unread)
            found.unread = kinds.error();
    }
    return found;
}

// A name a book's file could end in, of a format that isn't Omabook's own: one
// the library has to know, once a plugin says it keeps it private.
[[nodiscard]] bool mustBeKnown(const QString &format) { return !format.isEmpty() && !format.contains(u'/') && !Formats::ownFormat(format); }

} // namespace

std::expected<qsizetype, Failure> PluginPrivacy::record(const Library &library, const QString &folder) {
    Listed found = listed(folder);
    qsizetype news = 0;
    for (const PrivateBooks::Kind &kind : std::as_const(found.kinds)) {
        const auto said = PrivateBooks::declare(library, kind);
        if (!said && !found.unread)
            found.unread = said.error();
        news += said.value_or(false) ? 1 : 0;
    }
    // Looked at again: a write that failed may say nothing of it, and a name no kind is kept by is passed over.
    const QList<PrivateBooks::Kind> known = PrivateBooks::kinds(library);
    const auto missing = std::ranges::find_if(found.kinds, [&known](const PrivateBooks::Kind &kind) {
        return mustBeKnown(kind.format) && !std::ranges::contains(known, kind.format, &PrivateBooks::Kind::format);
    });
    if (missing != found.kinds.end() && !found.unread)
        found.unread =
            Failure(Failure::Code::PrivateKindUnsaid, {missing->plugin, QDir(folder).filePath(missing->plugin + u"/plugin.json"_s)});
    if (!found.unread)
        return news;
    qCWarning(lcPlugins).noquote() << found.unread->english();
    return std::unexpected(*found.unread);
}
