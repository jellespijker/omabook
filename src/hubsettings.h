#pragma once

#include <QString>
#include <expected>
#include <functional>

#include "failure.h"
#include "hubairequest.h"

class Settings;

// The hub's config.json (HubPlace::settings) as its AI is read from it and
// written into it (#329): the fields a computer's change touches, and no other.
namespace HubSettings {

// A hub's settings are local from the start (ADR 0008): one without `capabilities` is given those.
void startLocal(const QString &file);

// The provider as a computer names it (HubAiRequest::providers), or "other"
// for one set on the hub itself that a computer can't choose.
[[nodiscard]] QString provider(const Settings &settings);
// The AI server's address, without any user name, password or query; empty for none.
[[nodiscard]] QString address(const Settings &settings);
[[nodiscard]] QString model(const Settings &settings);
// What the provider's key is kept under: its address, or Gemini; empty where it takes none.
[[nodiscard]] QString keyName(const Settings &settings);

// The same of the model that sees pictures (#457), as a computer names its
// provider (HubAiRequest::providers(Capability::Pictures)): "gemini", "custom"
// for a server of its own, else "ai-server". Its address is a custom one's alone,
// its model the one named for it (empty: the AI server's main one, or Gemini's own),
// and its key kept under that address, or Gemini.
[[nodiscard]] QString seeingProvider(const Settings &settings);
[[nodiscard]] QString seeingAddress(const Settings &settings);
[[nodiscard]] QString seeingModel(const Settings &settings);
[[nodiscard]] QString seeingKeyName(const Settings &settings);

// `choice` set in these settings: for both kinds of work the hub's AI does, or
// for seeing pictures alone, as its capability says.
void choose(Settings &settings, const HubAiChoice &choice);

// The file with `choice` set in it, made whole beside it (`candidate`) and
// then put in its place by `place`: refused over a file that can't be read.
// `ready` sees the settings as they would be, and may stop it (false): then
// nothing is written.
[[nodiscard]] std::expected<bool, Failure> rewrite(const QString &file, const HubAiChoice &choice,
                                                   const std::function<std::expected<bool, Failure>(const Settings &)> &ready);

} // namespace HubSettings
