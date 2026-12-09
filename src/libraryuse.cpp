#include "libraryuse.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonValue>

#include "library.h"
#include "spaces.h"

using namespace Qt::StringLiterals;

std::optional<Failure> LibraryUse::whyKept(const QString &folder, const QStringList &hubs, const Status &status) {
    if (hubs.isEmpty() || !QFileInfo::exists(Library::databaseIn(folder)))
        return std::nullopt;
    QString device;
    {
        Library library(folder);
        if (!library.open())
            return std::nullopt;
        device = Spaces::deviceId(library);
    }
    for (const QString &hub : hubs) {
        const auto answer = status(hub);
        if (!answer)
            return Failure(Failure::Code::SnapshotLibraryHubUnasked, {hub, answer.error().text()});
        for (const QJsonValue kept : answer->value("libraries"_L1).toArray()) {
            // Whose its libraries are, said since #436: a hub older than that might keep it.
            if (!kept["computers"_L1].isArray())
                return Failure(Failure::Code::SnapshotLibraryHubOlder, {hub});
            if (kept["computers"_L1].toArray().contains(device))
                return Failure(Failure::Code::SnapshotLibraryOnHub, {folder, hub});
        }
    }
    return std::nullopt;
}
