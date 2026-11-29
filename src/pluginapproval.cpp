#include "pluginapproval.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "settings.h"

using namespace Qt::StringLiterals;

namespace {

// By the folder's path as given, links not followed: one that doesn't exist
// yet is looked at under the same name once it does.
[[nodiscard]] QString keyOf(const QString &folder) { return QDir(folder).absolutePath(); }

[[nodiscard]] QJsonObject allowedIn(const Settings &settings, const QString &folder) {
    return settings.pluginApprovals().value(keyOf(folder)).toObject();
}

void keep(Settings &settings, const QString &folder, const QJsonObject &allowed) {
    QJsonObject all = settings.pluginApprovals();
    all.insert(keyOf(folder), allowed);
    settings.setPluginApprovals(all);
}

} // namespace

QStringList PluginApproval::asked(const QString &plugin) {
    QFile file(plugin + u"/plugin.json"_s);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QJsonObject manifest = QJsonDocument::fromJson(file.readAll()).object();
    if (manifest.value("script"_L1).toString().isEmpty())
        return manifest.value("command"_L1).toArray().isEmpty() ? QStringList() : QStringList{u"program"_s};
    QStringList permissions;
    for (const auto &value : manifest.value("permissions"_L1).toArray())
        permissions << value.toString();
    return permissions;
}

void PluginApproval::takeStock(Settings &settings, const QString &folder) {
    if (!settings.problem().isEmpty() || settings.pluginApprovals().contains(keyOf(folder)))
        return;
    QJsonObject allowed;
    for (const QString &name : QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (const QStringList permissions = asked(folder + u'/' + name); !permissions.isEmpty())
            allowed.insert(name, QJsonArray::fromStringList(permissions));
    keep(settings, folder, allowed);
}

QStringList PluginApproval::waiting(Settings &settings, const QString &folder, const QString &name, const QStringList &permissions) {
    takeStock(settings, folder);
    const QJsonArray allowed = allowedIn(settings, folder).value(name).toArray();
    QStringList waits;
    for (const QString &permission : permissions)
        if (!allowed.contains(permission))
            waits << permission;
    return waits;
}

void PluginApproval::approve(Settings &settings, const QString &folder, const QString &name, const QStringList &permissions) {
    takeStock(settings, folder);
    QJsonObject allowed = allowedIn(settings, folder);
    QJsonArray own = allowed.value(name).toArray();
    for (const QString &permission : permissions)
        if (!own.contains(permission))
            own << permission;
    if (own.isEmpty())
        return;
    allowed.insert(name, own);
    keep(settings, folder, allowed);
}

void PluginApproval::forget(Settings &settings, const QString &folder, const QString &name) {
    takeStock(settings, folder);
    QJsonObject allowed = allowedIn(settings, folder);
    if (!allowed.contains(name))
        return;
    allowed.remove(name);
    keep(settings, folder, allowed);
}

QStringList PluginApproval::installed(Settings &settings, const QString &folder, const Package &package) {
    if (!package.update) {
        forget(settings, folder, package.name);
        if (!package.formerly.isEmpty())
            forget(settings, folder, package.formerly);
    }
    if (package.approved) {
        QStringList seen = package.asked;
        seen.removeIf([&package](const QString &permission) { return !package.approved->contains(permission); });
        approve(settings, folder, package.name, seen);
    }
    return waiting(settings, folder, package.name, package.asked);
}
