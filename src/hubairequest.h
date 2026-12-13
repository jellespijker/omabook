#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <expected>
#include <optional>

#include "aicapability.h"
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
// Or, with "capability": "pictures", the model that sees a phone's photos for
// their spines (#457), each field as above but for these:
//    "provider": "ai-server" (the hub's AI server, as the quick model's is set)
//                | "custom" (a server by its address, needed) | "gemini",
//    "key" and "forget_key" for "custom" and "gemini" alone, and no "confirm":
//    no book is sent to it, only the photos a phone sent to be read.
//
// A refusal names the field, never what was in it, which may be a key.
struct HubAiChoice {
    Capability capability = Capability::Quick; // or Pictures
    QString provider;
    QString address; // as AiEndpoints::apiUrl writes it; empty for the provider's own
    QString model;
    bool hosted = false;
    std::optional<QString> key;
    bool forgetKey = false;
    std::optional<qint64> confirmed; // the books confirmed
};

namespace HubAiRequest {

// The providers a computer may choose for a capability, Quick or Pictures:
// never a program or a command of the hub's.
[[nodiscard]] const QStringList &providers(Capability capability = Capability::Quick);
[[nodiscard]] std::expected<HubAiChoice, Failure> read(const QJsonObject &asked);
// An AI server's address as the hub takes it: http or https, a host that is no
// link-local one, and no user name, password, query or fragment.
[[nodiscard]] std::expected<QString, Failure> address(const QString &typed);

} // namespace HubAiRequest
