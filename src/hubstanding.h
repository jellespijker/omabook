#pragma once

#include <QJsonObject>
#include <QString>
#include <QVariantMap>

#include "hubdesk.h"

// How a hub stands, as the window shows it (HubDesk::hubs): asked of it a
// request at a time, a request an older hub doesn't take leaving its part out,
// and what it says in codes worded in the window's language.
namespace HubStanding {

// Asked on the desk's worker: every part of it.
[[nodiscard]] QVariantMap of(const HubDesk::Hubs &hubs, const QString &host);

// Its background work as the window shows it: the request "work"'s answer, and
// where the work stopped (#329), "stoppedWhy" and "stoppedTodo".
[[nodiscard]] QVariantMap work(const QJsonObject &answer);

} // namespace HubStanding
