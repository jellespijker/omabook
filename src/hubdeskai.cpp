// The window's setting of a hub's AI (#329): HubDesk's part for the Hubs
// panel's AI page. What the form holds, the key among it, goes straight into
// the request over the hub's session and is kept nowhere here.

#include <QJsonObject>

#include "hubclient.h"
#include "hubdesk.h"
#include "hubstanding.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] HubClient::Ask asking(const HubDesk::Hubs &hubs, const QString &host) {
    return [&hubs, host](const QJsonObject &request) { return hubs.ask(host, request); };
}

} // namespace

void HubDesk::setAi(const QString &host, const QVariantMap &choice) {
    QJsonObject request = QJsonObject::fromVariantMap(choice);
    request.insert("request"_L1, u"ai-set"_s);
    if (request.value("capability"_L1).toString() != "pictures"_L1)
        request.insert("capability"_L1, u"quick"_s);
    work(u"ai"_s, host, [this, hubs = m_hubs.get(), host, request] {
        const HubClient::Ask ask = asking(*hubs, host);
        // "ai" first: a hub from before is told as such, and is never sent a key.
        auto set = HubClient::asked(host, ask, {{"request", "ai"}});
        if (set && request.value("capability"_L1) == "pictures"_L1 && !set->contains("pictures"_L1))
            set = std::unexpected(Failure(Failure::Code::HubTooOld, {host}));
        if (set)
            set = HubClient::asked(host, ask, request);
        const bool applied = set && set->value("applied"_L1).toBool();
        Outcome outcome{.said = set ? QString() : set.error().text(),
                        .failed = !set,
                        .states = {},
                        .synced = {},
                        .unpaired = {},
                        .automatic = {},
                        .byHand = {}};
        if (applied) {
            outcome.said = tr("The hub at %1 uses these AI settings now.").arg(host);
            QMetaObject::invokeMethod(this, [this, host] { emit aiApplied(host); });
        }
        QVariantMap state = HubStanding::of(*hubs, host);
        // What waits for a yes: nothing was changed yet.
        if (set && !applied)
            state.insert(u"aiConfirm"_s, set->value("confirm"_L1).toObject().toVariantMap());
        outcome.states.insert(host, state);
        return outcome;
    });
}

void HubDesk::testAi(const QString &host, bool hostedOnce, bool pictures) {
    work(u"aitest"_s, host, [hubs = m_hubs.get(), host, hostedOnce, pictures] {
        const auto tested =
            HubClient::testAi(host, asking(*hubs, host), {.hostedOnce = hostedOnce, .pictures = pictures}, std::chrono::milliseconds(300));
        Outcome outcome{.said = tested ? QString() : tested.error().text(),
                        .failed = !tested,
                        .states = {},
                        .synced = {},
                        .unpaired = {},
                        .automatic = {},
                        .byHand = {}};
        outcome.states.insert(host, HubStanding::of(*hubs, host));
        return outcome;
    });
}

void HubDesk::leaveAiConfirm(const QString &host) {
    if (m_states[host].remove(u"aiConfirm"_s))
        emit changed();
}
