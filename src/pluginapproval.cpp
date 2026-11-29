#include "pluginapproval.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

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

// Kept in a folder's list once its plugins' interfaces were looked at (#331);
// no plugin has a name with a slash in it.
constexpr QLatin1StringView interfacesSeen{"/interface"};

// Whether there is such a file under `folder`; data/, which may hold much,
// is not walked.
[[nodiscard]] bool hasInterface(const QString &plugin, const QString &folder) {
    QDirIterator files(folder, {u"*.qml"_s}, QDir::Files);
    while (files.hasNext())
        if (PluginApproval::isInterfaceFile(plugin, files.next()))
            return true;
    const QStringList within = QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    return std::ranges::any_of(within, [&](const QString &name) {
        return !(folder == plugin && name == "data"_L1) && hasInterface(plugin, folder + u'/' + name);
    });
}

} // namespace

bool PluginApproval::isInterfaceFile(const QString &plugin, const QString &file) {
    const QString root = QFileInfo(plugin).canonicalFilePath();
    const QString real = QFileInfo(file).canonicalFilePath();
    if (root.isEmpty() || !real.startsWith(root + u'/') || !real.endsWith(".qml"_L1, Qt::CaseInsensitive))
        return false;
    // data/ is the plugin's to write, and what is hidden is not looked through.
    const QString within = real.mid(root.size() + 1);
    return !within.startsWith("data/"_L1) && !within.startsWith(u'.') && !within.contains("/."_L1);
}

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
    return asked(plugin, permissions);
}

QStringList PluginApproval::asked(const QString &plugin, QStringList listed) {
    if (hasInterface(plugin, plugin) && !listed.contains(ownInterface))
        listed << ownInterface;
    return listed;
}

void PluginApproval::takeStock(Settings &settings, const QString &folder) {
    if (!settings.problem().isEmpty())
        return;
    const bool looked = settings.pluginApprovals().contains(keyOf(folder));
    QJsonObject allowed = allowedIn(settings, folder);
    if (allowed.contains(interfacesSeen))
        return;
    for (const QString &name : QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QStringList permissions = asked(folder + u'/' + name);
        QJsonArray own = allowed.value(name).toArray();
        // Looked at before: only the interface is new, to one that waited for nothing.
        if (looked) {
            if (!permissions.removeOne(ownInterface)
                || !std::ranges::all_of(permissions, [&own](const QString &permission) { return own.contains(permission); }))
                continue;
            permissions = {ownInterface};
        }
        for (const QString &permission : std::as_const(permissions))
            if (!own.contains(permission))
                own << permission;
        if (!own.isEmpty())
            allowed.insert(name, own);
    }
    allowed.insert(interfacesSeen, true);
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

QStringList PluginApproval::scriptWaits(Settings &settings, const QString &folder, const QString &name, const QStringList &listed) {
    return waiting(settings, folder, name, asked(folder + u'/' + name, listed));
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

void PluginApproval::withdrawInterface(Settings &settings, const QString &folder, const QString &name) {
    takeStock(settings, folder);
    QJsonObject allowed = allowedIn(settings, folder);
    QJsonArray own = allowed.value(name).toArray();
    const qsizetype had = own.size();
    for (qsizetype at = own.size() - 1; at >= 0; --at)
        if (own.at(at).toString() == ownInterface)
            own.removeAt(at);
    if (own.size() == had)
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
