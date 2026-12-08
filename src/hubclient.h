#pragma once

#include <QJsonObject>
#include <QString>
#include <chrono>
#include <expected>
#include <functional>

#include "failure.h"

// A computer's side of setting its hub up (#329, ADR 0023), for the window and
// the command line alike: a request of the hub, with a hub from before it told
// as such, and a Test of its AI ("ai", "ai-set" and "ai-test", HubAi) waited for.
namespace HubClient {

// One request of the hub, answered.
using Ask = std::function<std::expected<QJsonObject, Failure>(const QJsonObject &request)>;

// The answer to `request` of the hub called `host`; HubTooOld for one that takes no such request.
[[nodiscard]] std::expected<QJsonObject, Failure> asked(const QString &host, const Ask &ask, const QJsonObject &request);

// A Test run on the hub and waited for, looked at every `every`: its outcome
// ({"state": "passed" or "failed", "said", "why", "message", "ms"}). One that
// hasn't ended within `longest` is still "running".
[[nodiscard]] std::expected<QJsonObject, Failure> testAi(const QString &host, const Ask &ask, bool hostedOnce,
                                                         std::chrono::milliseconds every = std::chrono::seconds(1),
                                                         std::chrono::milliseconds longest = std::chrono::seconds(90));

} // namespace HubClient
