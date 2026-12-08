#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <expected>
#include <optional>

#include "failure.h"

// What a computer may change of its hub's AI (#329, ADR 0023), and the checks
// it is held to before anything is touched. The request is typed: only these
// fields, each of its type, and nothing that names a program, a command or a
// path on the hub.
//
//   {"request": "ai-set", "capability": "quick",
//    "provider": "off" | "ollama" | "openai" | "custom" | "gemini",
//    "hosted": whether work may go to someone else's computer,
//    "address": a server's, for "ollama" (optional) and "custom" (needed) alone,
//    "model": the model's name (optional),
//    "key": a key to keep for that provider (optional), or "forget_key": true,
//    "confirm": {"books": how many the person was told of}}
//
// A refusal names the field, never what was in it, which may be a key.
struct HubAiChoice {
    QString provider;
    QString address; // as AiEndpoints::apiUrl writes it; empty for the provider's own
    QString model;
    bool hosted = false;
    std::optional<QString> key;
    bool forgetKey = false;
    std::optional<qint64> confirmed; // the books confirmed
};

namespace HubAiRequest {

// The providers a computer may choose: never a program or a command of the hub's.
[[nodiscard]] const QStringList &providers();
[[nodiscard]] std::expected<HubAiChoice, Failure> read(const QJsonObject &asked);
// An AI server's address as the hub takes it: http or https, a host that is no
// link-local one, and no user name, password, query or fragment.
[[nodiscard]] std::expected<QString, Failure> address(const QString &typed);

} // namespace HubAiRequest
