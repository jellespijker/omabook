#pragma once

#include <QJsonObject>
#include <QString>
#include <chrono>
#include <expected>
#include <functional>

#include "failure.h"

// A computer's side of its hub's AI (#329), for the window and the command
// line alike: the requests "ai", "ai-set" and "ai-test" (HubAi), with a hub
// from before them told as such.
namespace HubAiClient {

// One request of the hub, answered.
using Ask = std::function<std::expected<QJsonObject, Failure>(const QJsonObject &request)>;

// The answer to `request` of the hub called `host`; HubAiTooOld for one that takes no such request.
[[nodiscard]] std::expected<QJsonObject, Failure> asked(const QString &host, const Ask &ask, const QJsonObject &request);

// A Test run on the hub and waited for, looked at every `every`: its outcome
// ({"state": "passed" or "failed", "said", "why", "message", "ms"}). One that
// hasn't ended within `longest` is still "running".
[[nodiscard]] std::expected<QJsonObject, Failure> test(const QString &host, const Ask &ask, bool hostedOnce,
                                                       std::chrono::milliseconds every = std::chrono::seconds(1),
                                                       std::chrono::milliseconds longest = std::chrono::seconds(90));

} // namespace HubAiClient
