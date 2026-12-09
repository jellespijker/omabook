#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <expected>
#include <functional>
#include <optional>

#include "failure.h"

// Whether the person's other computers still use a library this computer had
// (#436, ADR 0023), as the hubs it is linked to know them: a hub keeps the
// library for them when one of its libraries is paired with it (Spaces), the
// one they sync with there. All of a library's snapshots may be forgotten
// only once none does; a hub that can't be asked might, so it refuses too.
class LibraryUse {
public:
    // The hub's answer to `status` (HubRequests), asked of the hub at `host`.
    using Status = std::function<std::expected<QJsonObject, Failure>(const QString &host)>;

    // Why the library in `folder` is in use on one of `hubs` (each as ssh
    // reaches it), or why that couldn't be known; nothing when none keeps it,
    // or `folder` holds no library any more to know it by.
    [[nodiscard]] static std::optional<Failure> whyKept(const QString &folder, const QStringList &hubs, const Status &status);
};
