#include "hubstanding.h"

#include <QJsonArray>
#include <QStringList>

#include "failure.h"
#include "hubstreak.h"

using namespace Qt::StringLiterals;

namespace {

// The texts of the snapshots' warnings, as the hub says them (#184).
[[nodiscard]] QStringList warningsOf(const QJsonObject &snapshots) {
    QStringList said;
    for (const auto &warning : snapshots.value("warnings"_L1).toArray())
        said << warning["text"_L1].toString();
    return said;
}

// The hub's phones and e-readers as the panel shows them, why it can't serve them said here, in the window's language.
[[nodiscard]] QVariantMap devicesShown(const QJsonObject &devices) {
    QVariantMap shown = devices.toVariantMap();
    const QString problem = devices.value("problem"_L1).toString();
    const QString port = QString::number(devices.value("options"_L1).toObject().value("port"_L1).toInt());
    if (problem == u"no-tailnet"_s)
        shown.insert(u"said"_s, HubDesk::tr("The hub isn't on a tailnet yet. Start Tailscale there, or choose another reach."));
    else if (problem == u"port-taken"_s)
        shown.insert(u"said"_s, HubDesk::tr("Another program on the hub is using port %1. Choose another port.").arg(port));
    return shown;
}

} // namespace

QVariantMap HubStanding::work(const QJsonObject &answer) {
    QVariantMap shown = answer.toVariantMap();
    if (const QJsonObject stopped = answer.value("stopped"_L1).toObject(); !stopped.isEmpty()) {
        const HubStreak::Told told = HubStreak::told(stopped);
        shown.insert(u"stoppedWhy"_s, told.why);
        shown.insert(u"stoppedTodo"_s, told.todo);
    }
    return shown;
}

QVariantMap HubStanding::of(const HubDesk::Hubs &hubs, const QString &host) {
    const auto status = hubs.ask(host, {{"request", "status"}});
    if (!status) {
        const bool unlinked = status.error().code() == Failure::Code::HubNotLinked;
        return {{u"state"_s, unlinked ? u"unlinked"_s : u"unreachable"_s}, {u"why"_s, status.error().text()}};
    }
    QVariantMap shown{{u"state"_s, u"reachable"_s},
                      {u"version"_s, status->value("version"_L1).toString()},
                      {u"libraries"_s, status->value("libraries"_L1).toArray().toVariantList()}};
    if (const auto computers = hubs.ask(host, {{"request", "computers"}}); computers)
        shown.insert(u"computers"_s, computers->value("computers"_L1).toArray().toVariantList());
    // The snapshots it keeps for the person's computers (#439), which a hub of before it doesn't list.
    if (const auto stores = hubs.ask(host, {{"request", "stores"}}); stores)
        shown.insert(u"stores"_s, stores->value("stores"_L1).toArray().toVariantList());
    // Its background work (#192), which a hub of before it doesn't do.
    if (const auto asked = hubs.ask(host, {{"request", "work"}}); asked)
        shown.insert(u"work"_s, work(*asked));
    // Its phones and e-readers (#193), which a hub of before it doesn't serve.
    if (const auto devices = hubs.ask(host, {{"request", "devices"}}); devices)
        shown.insert(u"devices"_s, devicesShown(*devices));
    // Its AI (#329), which a hub of before it can't have set from here.
    if (const auto ai = hubs.ask(host, {{"request", "ai"}}); ai)
        shown.insert(u"ai"_s, ai->toVariantMap());
    // Its libraries and backups as its owner sets them (#329), which a hub of before can't have set from here.
    if (const auto libraries = hubs.ask(host, {{"request", "libraries"}}); libraries)
        shown.insert(u"libraryList"_s, libraries->toVariantMap());
    if (const auto backups = hubs.ask(host, {{"request", "backups"}}); backups)
        shown.insert(u"backups"_s, backups->toVariantMap());
    // A hub of before #184 has no word of its snapshots: nothing is shown of them.
    if (const auto snapshots = hubs.ask(host, {{"request", "snapshots"}}); snapshots) {
        shown.insert(u"snapshots"_s, snapshots->value("set_up"_L1).toBool());
        shown.insert(u"warnings"_s, warningsOf(*snapshots));
    }
    return shown;
}
