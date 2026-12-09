#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <expected>
#include <functional>
#include <span>

#include "failure.h"
#include "snapshotforgetting.h"

class Library;

// Which libraries are in use, so the newest snapshot of each stays and none
// is forgotten whole (#436, ADR 0025): the one rule the command line, the
// window and a hub go by. A library is in use when this computer's
// libraries hold it, or any of the person's linked computers', as the hubs
// this computer is linked to know them: a hub keeps a library for them when
// one of its libraries is paired with it (Spaces), by its device id, which
// its snapshots carry. A hub that can't be asked might keep any, and is said so.
namespace LibraryUse {

// The hub's answer to `status` (HubRequests), asked of the hub at `host`.
using Status = std::function<std::expected<QJsonObject, Failure>(const QString &host)>;

// The libraries in `folders` (this computer's), and those the hubs (each as
// ssh reaches it) keep for the person's computers, asked with `status`.
[[nodiscard]] SnapshotForgetting::InUse of(const QStringList &folders, const QStringList &hubs, const Status &status);
// The same, of the hubs this computer is linked to (HubLinks), asked over its sessions with them.
[[nodiscard]] SnapshotForgetting::InUse here(const QStringList &folders);
// On a hub: its own libraries, and those of the person's computers each is paired with.
[[nodiscard]] SnapshotForgetting::InUse ofHub(std::span<Library *const> libraries);

} // namespace LibraryUse
