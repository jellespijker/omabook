#include "libraryuse.h"

#include <QJsonArray>
#include <QJsonValue>
#include <ranges>

#include "hublinks.h"
#include "library.h"
#include "snapshots.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

SnapshotForgetting::InUse LibraryUse::of(const QStringList &folders, const QStringList &hubs, const Status &status) {
    SnapshotForgetting::InUse inUse{.tags = {}, .devices = {}, .hubs = hubs, .unasked = {}};
    for (const QString &folder : folders)
        inUse.tags << Snapshots::libraryTagOf(folder);
    inUse.tags.removeDuplicates();
    for (const QString &hub : hubs) {
        const auto answer = status(hub);
        if (!answer) {
            inUse.unasked << SnapshotForgetting::InUse::Unasked{.hub = hub, .why = answer.error()};
            continue;
        }
        for (const QJsonValue kept : answer->value("libraries"_L1).toArray()) {
            // Whose its libraries are, said since #436: a hub older than that might keep any.
            if (!kept["computers"_L1].isArray()) {
                inUse.unasked << SnapshotForgetting::InUse::Unasked{.hub = hub,
                                                                    .why = Failure(Failure::Code::SnapshotLibraryHubOlder, {hub})};
                break;
            }
            for (const QJsonValue device : kept["computers"_L1].toArray())
                inUse.devices.insert(device.toString(), hub);
        }
    }
    return inUse;
}

SnapshotForgetting::InUse LibraryUse::here(const QStringList &folders) {
    const HubLinks links;
    const QStringList hubs = links.hubs() | std::views::transform(&HubLinks::Hub::host) | std::ranges::to<QStringList>();
    return of(folders, hubs, [&links](const QString &host) { return links.ask(host, QJsonObject{{u"request"_s, u"status"_s}}); });
}

SnapshotForgetting::InUse LibraryUse::ofHub(std::span<Library *const> libraries) {
    SnapshotForgetting::InUse inUse{.tags = {}, .devices = {}, .hubs = {}, .unasked = {}};
    for (const Library *library : libraries) {
        inUse.tags << Snapshots::libraryTag(*library);
        // Kept by this hub, which names no other, for the computers it is paired with.
        for (const Spaces::Computer &computer : Spaces::computers(*library))
            inUse.devices.insert(computer.device, QString());
    }
    return inUse;
}
