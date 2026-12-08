#pragma once

// A hub set up from a linked computer (#329, ADR 0023), in this process and in
// temporary folders, for hubsetup_tests: the hub of hubworking.h with its AI,
// libraries, what its work covers and its backups answered (HubSetup), and the
// laptop asking through its session.

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTime>
#include <expected>
#include <memory>

#include "hubclient.h"
#include "hubplace.h"
#include "hubschedule.h"
#include "hubsecrets.h"
#include "hubsession.h"
#include "hubsetup.h"
#include "hubworking.h"
#include "log.h"
#include "secretstore.h"
#include "snapshotdestinations.h"
#include "snapshots.h"

namespace HubSetting {

using HubWorking::compact;
using HubWorking::Hub;
using namespace Qt::StringLiterals;

struct SetUpHub {
    Hub hub;
    SessionSecrets keyring;
    std::unique_ptr<HubSecrets> secrets;
    std::unique_ptr<HubSchedule> schedule;
    std::unique_ptr<Snapshots> snapshots;
    std::unique_ptr<SnapshotDestinations> destinations;
    std::unique_ptr<HubSetup> setup;

    SetUpHub() = default;
    SetUpHub(const SetUpHub &) = delete;
    SetUpHub &operator=(const SetUpHub &) = delete;
    SetUpHub(SetUpHub &&) = delete;
    SetUpHub &operator=(SetUpHub &&) = delete;
    ~SetUpHub() { Secrets::useInstead(nullptr); }

    [[nodiscard]] QString state() const { return hub.dir.filePath(u"state"_s); }
    [[nodiscard]] QString config() const { return hub.dir.filePath(u"state/config.json"_s); }
    [[nodiscard]] HubPlace place() const { return HubPlace({.state = state(), .runtime = state(), .credentials = {}}); }

    [[nodiscard]] QString start(const QString &title = u"The Lighthouse"_s) {
        if (const QString started = hub.start(title); !started.isEmpty())
            return started;
        Log::install(u"hub"_s, state());
        secrets = std::make_unique<HubSecrets>(place(), keyring);
        Secrets::useInstead(secrets.get());
        schedule = std::make_unique<HubSchedule>(hub.keeper, state());
        schedule->daily(u"snapshot"_s, QTime(3, 0), [](HubKeeper &) -> std::expected<void, Failure> { return {}; });
        schedule->daily(u"destinations"_s, QTime(4, 0), [](HubKeeper &) -> std::expected<void, Failure> { return {}; });
        const SnapshotContents contents{.settingsFile = config(), .pluginsFolder = hub.dir.filePath(u"plugins"_s)};
        snapshots = std::make_unique<Snapshots>(SnapshotPlace::ofHub(place()), contents);
        destinations = std::make_unique<SnapshotDestinations>(SnapshotPlace::ofHub(place()));
        setup = std::make_unique<HubSetup>(HubSetup::Parts{.settings = config(),
                                                           .state = state(),
                                                           .keeper = hub.keeper,
                                                           .work = *hub.work,
                                                           .schedule = *schedule,
                                                           .snapshots = *snapshots,
                                                           .destinations = *destinations,
                                                           .secrets = *secrets});
        setup->addTo(hub.requests);
        return {};
    }

    // What the laptop is answered over its session.
    [[nodiscard]] QJsonObject fromLaptop(const QJsonObject &request) {
        HubSession session(hub.computers, hub.laptop,
                           [this](const QByteArray &line) { return hub.requests.answerLine(line, hub.keeper).trimmed(); });
        std::ignore = session.answer(compact(HubSession::hello()));
        return QJsonDocument::fromJson(session.answer(compact(request))).object();
    }

    [[nodiscard]] HubClient::Ask asking() {
        return [this](const QJsonObject &request) -> std::expected<QJsonObject, Failure> {
            const QJsonObject answer = fromLaptop(request);
            if (!answer.value("ok"_L1).toBool())
                return std::unexpected(Failure::said(answer.value("error"_L1).toString()));
            return answer;
        };
    }
};

} // namespace HubSetting
